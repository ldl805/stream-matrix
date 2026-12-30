#include "qmlavplayer.h"

#include <QRandomGenerator>

QmlAVPlayer::QmlAVPlayer(QObject *parent)
    : QObject(parent)
    , m_complete(false)
    , m_demuxer(nullptr)
    , m_videoSurface(nullptr)
    , m_presentedFramesCount(0)
    , m_currentBackoffMs(1500)
    , m_audioOutput(nullptr)
{
    qRegisterMetaType<QList<QVideoFrame::PixelFormat>>();

    m_reconnectTimer.setSingleShot(true);
    connect(&m_reconnectTimer, &QTimer::timeout, this, &QmlAVPlayer::onReconnectTimer);

    m_metricsTimer.setInterval(1000);
    connect(&m_metricsTimer, &QTimer::timeout, this, &QmlAVPlayer::updateMetrics);

    m_framePaceTimer.setSingleShot(true);
    m_framePaceTimer.setTimerType(Qt::CoarseTimer);
    connect(&m_framePaceTimer, &QTimer::timeout, this, &QmlAVPlayer::presentPendingVideoFrame);

    m_fpsTimer.start();
    m_paceClock.start();
}

QmlAVPlayer::~QmlAVPlayer()
{
    m_reconnectTimer.stop();
    m_metricsTimer.stop();
    m_framePaceTimer.stop();
    cleanup();
}

void QmlAVPlayer::componentComplete()
{
    if (m_autoPlay) {
        play();
    } else if (m_autoLoad) {
        load();
    }

    m_complete = true;
}

void QmlAVPlayer::play()
{
    logDebug() << "play()";

    cancelReconnect();
    setErrorString(QString());
    m_timeSinceLastVideoFrame.restart();

    if (!m_demuxer) {
        load();
    }
    if (m_demuxer && m_playbackState != QMediaPlayer::PlayingState) {
        m_demuxer->start();
        m_metricsTimer.start();
    }
}

void QmlAVPlayer::retry()
{
    logDebug() << "retry()";
    if (!m_source.isValid() || m_source.isEmpty()) {
        cancelReconnect();
        return;
    }
    bool timerWasActive = m_reconnectTimer.isActive();
    m_reconnectTimer.stop();
    if (!m_autoPlay) {
        m_autoPlay = true;
        emit autoPlayChanged(true);
    }
    setReconnecting(true);
    setReconnectDelayMs(0);
    if (!timerWasActive || m_reconnectAttempt <= 0) {
        setReconnectAttempt(m_reconnectAttempt + 1);
    }
    setErrorString(QString());

    cleanup();
    m_timeSinceLastVideoFrame.restart();

    if (load()) {
        m_demuxer->start();
        m_metricsTimer.start();
    }
}

void QmlAVPlayer::stop()
{
    logDebug() << "stop()";
    cancelReconnect();
    cleanup();
}

void QmlAVPlayer::cleanup(bool preserveVideoFrame)
{
    logDebug() << "cleanup()";

    m_metricsTimer.stop();
    m_framePaceTimer.stop();
    m_timeSinceLastVideoFrame.invalidate();
    m_lastPresentedPtsUs = AV_NOPTS_VALUE;
    m_lastPresentedWallUs = 0;
    m_presentedFramesCount = 0;

    if (m_demuxer) {
        disconnect(m_demuxer, nullptr, this, nullptr);
        delete m_demuxer;
        m_demuxer = nullptr;
        m_lastPacketsDropped = 0;
    }

    {
        std::lock_guard<std::mutex> lock(m_pendingVideoFrameMutex);
        m_pendingVideoFrames.clear();
    }
    m_videoFrameQueued.store(false, std::memory_order_release);
    m_sawVideoFrameSinceMetrics.store(false, std::memory_order_relaxed);
    m_supersededVideoFrames.store(0, std::memory_order_relaxed);

    if (!preserveVideoFrame) {
        if (m_videoSurface && m_videoSurface->isActive()) {
            m_videoSurface->stop();
        }
    }

    if (m_audioOutput) {
        m_audioOutput->stop();
        delete m_audioOutput;
        m_audioOutput = nullptr;
    }

    m_audioIODevice.clear();

    setPlaybackState(QMediaPlayer::StoppedState);
    if (!preserveVideoFrame) {
        setHasVideo(false);
    }
    setHasAudio(false);
    setFps(0.0);
    setBitrate(0);
    setVideoCodec(QString());
    setVideoResolution(QString());
    setIsHWAccelerated(false);
    setFramesDecoded(0);
    setFramesDiscarded(0);
}

void QmlAVPlayer::setVideoSurface(QAbstractVideoSurface *surface)
{
    if (m_videoSurface != surface) {
        cleanup();
    }

    m_videoSurface = surface;
}

void QmlAVPlayer::onFrameDecoded(const std::shared_ptr<QmlAVFrame> frame)
{
    if (!frame) {
        return;
    }

    if (frame->type() == QmlAVFrame::TypeVideo) {
        m_sawVideoFrameSinceMetrics.store(true, std::memory_order_relaxed);
        if (!m_presentationEnabledAtom.load(std::memory_order_acquire)) {
            if (m_reconnectingAtom.load(std::memory_order_acquire)) {
                QMetaObject::invokeMethod(this, [this]() {
                    if (m_reconnecting && m_playbackState == QMediaPlayer::PlayingState && !m_presentationEnabled) {
                        cancelReconnect();
                    }
                }, Qt::QueuedConnection);
            }
            return;
        }
        bool schedule = false;
        {
            std::lock_guard<std::mutex> lock(m_pendingVideoFrameMutex);
            constexpr size_t MAX_PENDING_FRAMES = 3;
            while (m_pendingVideoFrames.size() >= MAX_PENDING_FRAMES) {
                m_pendingVideoFrames.pop_front();
                m_supersededVideoFrames.fetch_add(1, std::memory_order_relaxed);
            }
            m_pendingVideoFrames.push_back(std::static_pointer_cast<QmlAVVideoFrame>(frame));
            if (!m_videoFrameQueued.exchange(true, std::memory_order_acq_rel)) {
                schedule = true;
            }
        }
        if (schedule) {
            QMetaObject::invokeMethod(this, &QmlAVPlayer::presentPendingVideoFrame, Qt::QueuedConnection);
        }
    } else {
        if (!m_audioEnabledAtom.load(std::memory_order_acquire)) {
            return;
        }
        QMetaObject::invokeMethod(this, [this, frame]() {
            frameHandler(frame);
        }, Qt::QueuedConnection);
    }
}

void QmlAVPlayer::presentPendingVideoFrame()
{
    m_framePaceTimer.stop();

    std::shared_ptr<QmlAVVideoFrame> vf;
    bool hasMore = false;
    int waitMs = 0;
    const qint64 nowUs = m_paceClock.nsecsElapsed() / 1000;

    {
        std::lock_guard<std::mutex> lock(m_pendingVideoFrameMutex);
        if (m_playbackState != QMediaPlayer::PlayingState || !m_presentationEnabled) {
            m_pendingVideoFrames.clear();
            m_videoFrameQueued.store(false, std::memory_order_release);
            return;
        }
        if (m_pendingVideoFrames.empty()) {
            m_videoFrameQueued.store(false, std::memory_order_release);
            return;
        }

        const auto &front = m_pendingVideoFrames.front();
        const qint64 frontPts = front->pts();
        if (m_lastPresentedPtsUs != AV_NOPTS_VALUE && frontPts != AV_NOPTS_VALUE) {
            const qint64 ptsDeltaUs = frontPts - m_lastPresentedPtsUs;
            if (ptsDeltaUs > 1000 && ptsDeltaUs < 250000) {
                const size_t queued = m_pendingVideoFrames.size();
                // Gently accelerate pacing when 2+ frames are buffered to drain bursts without drift
                const double factor = (queued >= 3) ? 0.75 : (queued >= 2 ? 0.85 : 0.95);
                const qint64 pacedDeltaUs = static_cast<qint64>(ptsDeltaUs * factor);
                const qint64 waitUs = (m_lastPresentedWallUs + pacedDeltaUs) - nowUs;
                if (waitUs > 2000) {
                    waitMs = qBound(1, static_cast<int>((waitUs + 500) / 1000), 200);
                }
            }
        }

        if (waitMs == 0) {
            vf = std::move(m_pendingVideoFrames.front());
            m_pendingVideoFrames.pop_front();
            hasMore = !m_pendingVideoFrames.empty();
            if (!hasMore) {
                m_videoFrameQueued.store(false, std::memory_order_release);
            }
        }
    }

    if (waitMs > 0) {
        m_framePaceTimer.start(waitMs);
        return;
    }

    if (vf) {
        m_lastPresentedPtsUs = vf->pts();
        m_lastPresentedWallUs = nowUs;
        frameHandler(vf);
    }

    if (hasMore) {
        QMetaObject::invokeMethod(this, &QmlAVPlayer::presentPendingVideoFrame, Qt::QueuedConnection);
    }
}

void QmlAVPlayer::frameHandler(const std::shared_ptr<QmlAVFrame> frame)
{
    if (m_playbackState == QMediaPlayer::PlayingState) {
        if (frame->type() == QmlAVFrame::TypeVideo) {
            auto vf = std::static_pointer_cast<QmlAVVideoFrame>(frame);
            QVideoFrame qvf = *vf;

            if (m_videoSurface) {
                if (m_videoSurface->isActive()) {
                    const auto curFmt = m_videoSurface->surfaceFormat();
                    if (curFmt.frameSize() != qvf.size() || curFmt.pixelFormat() != qvf.pixelFormat() || curFmt.handleType() != qvf.handleType()) {
                        m_videoSurface->stop();
                    }
                }
                if (!m_videoSurface->isActive()) {
                    QVideoSurfaceFormat f(qvf.size(), qvf.pixelFormat(), qvf.handleType());

                    AVRational sar = {1, 1};
                    auto dar = QmlAVOptions(m_avOptions).aspectRatio();
                    if (!dar.has_value()) {
                        sar = vf->sampleAspectRatio();
                    } else {
                        // Just divide the DAR by the Frame size and reduce the fraction
                        av_reduce(&sar.num, &sar.den,
                                  dar->num * vf->size().height(),
                                  dar->den * vf->size().width(),
                                  1024 * 1024);
                        logDebug() << "Force Aspect Ratio "
                                  << vf->size().width() << "x" << vf->size().height()
                                  << " [SAR " << sar.num << ":" << sar.den << " DAR " << dar->num << ":" << dar->den << "]";
                    }
                    f.setPixelAspectRatio(sar.num, sar.den);

                    f.setYCbCrColorSpace(vf->colorSpace());
                    logDebug() << "Starting with: "
                               << "QVideoSurfaceFormat(" << f.pixelFormat() << ", " << f.frameSize()
                               << ", viewport=" << f.viewport() << ", pixelAspectRatio=" << f.pixelAspectRatio()
                               << ", handleType=" << f.handleType() <<  ", yCbCrColorSpace=" << f.yCbCrColorSpace()
                               << ')';
                    if (!m_videoSurface->start(f)) {
                        logCritical() << "Error starting the video surface presenting frames.";
                        return;
                    }

                    setHasVideo(true);
                }

                if (m_videoSurface->isActive()) {
                    if (!m_videoSurface->present(qvf)) {
                        logWarning() << "Failed to present video frame, stopping surface for format reset";
                        m_videoSurface->stop();
                    } else {
                        m_presentedFramesCount++;
                        m_timeSinceLastVideoFrame.restart();
                        if (m_reconnecting) {
                            cancelReconnect();
                        }
                        emit videoFramePresented();
                    }
                }
            }
        } else if (frame->type() == QmlAVFrame::TypeAudio) {
            if (m_muted || m_volume <= 0.0) {
                return;
            }

            auto af = std::static_pointer_cast<QmlAVAudioFrame>(frame);

            m_audioIODevice.enqueue(af);

            if (!m_audioOutput) {
                if (af->audioFormat().isValid()) {
                    auto f = af->audioFormat();
                    auto outputDevice = QAudioDeviceInfo::defaultOutputDevice();
                    if (!outputDevice.isNull()) {
                        if (!outputDevice.isFormatSupported(f)) {
                            logWarning() << "Requested audio format not supported, using nearest format:" << f;
                            f = outputDevice.nearestFormat(f);
                        }
                        logDebug() << "Starting with: " << f;
                        m_audioOutput = new QAudioOutput(outputDevice, f);
                        m_audioOutput->setVolume(QAudio::convertVolume(m_volume,
                                                                       QAudio::LogarithmicVolumeScale,
                                                                       QAudio::LinearVolumeScale));
                        m_audioOutput->start(&m_audioIODevice);
                        setHasAudio(true);
                    }
                }
            }
            if (m_reconnecting && !m_hasVideo && m_demuxer && !m_demuxer->hasVideoStream()) {
                cancelReconnect();
            }
        }
    }
}

void QmlAVPlayer::setAVOptions(QVariantMap avOptions)
{
    if (m_avOptions == avOptions) {
        return;
    }

    m_avOptions = avOptions;

    reset();

    emit avOptionsChanged(avOptions);
}

void QmlAVPlayer::setAutoLoad(QmlAVPropertyType<bool> autoLoad)
{
    if (m_autoLoad == autoLoad) {
        return;
    }

    m_autoLoad = autoLoad;

    if (m_complete && autoLoad) {
        load();
    }

    emit autoLoadChanged(autoLoad);
}

void QmlAVPlayer::setAutoPlay(QmlAVPropertyType<bool> autoPlay)
{
    if (m_autoPlay == autoPlay) {
        return;
    }

    m_autoPlay = autoPlay;

    if (m_complete) {
        if (autoPlay) {
            play();
        } else {
            stop();
        }
    }

    emit autoPlayChanged(autoPlay);
}

void QmlAVPlayer::setSource(QmlAVPropertyType<QUrl> source)
{
    if (m_source == source) {
        return;
    }

    logDebug() << QString("setSource(source=%1)").arg(source.toDisplayString());

    m_source = source;

    cancelReconnect();
    reset();

    emit sourceChanged(source);
}

void QmlAVPlayer::setMuted(QmlAVPropertyType<bool> muted)
{
    if (m_muted == muted) {
        return;
    }

    m_muted = muted;

    const bool audioEnabled = !m_muted && m_volume > 0.0;
    m_audioEnabledAtom.store(audioEnabled, std::memory_order_release);
    if (m_demuxer) {
        m_demuxer->setAudioEnabled(audioEnabled);
    }
    if (m_muted) {
        m_audioIODevice.clear();
    }

    emit mutedChanged(muted);
}

void QmlAVPlayer::setVolume(QmlAVPropertyType<double> volume)
{
    if (qFuzzyCompare(m_volume, volume)) {
        return;
    }

    m_volume = volume;

    const bool audioEnabled = !m_muted && m_volume > 0.0;
    m_audioEnabledAtom.store(audioEnabled, std::memory_order_release);
    if (m_demuxer) {
        m_demuxer->setAudioEnabled(audioEnabled);
    }

    if (m_audioOutput) {
        m_audioOutput->setVolume(QAudio::convertVolume(volume,
                                                       QAudio::LogarithmicVolumeScale,
                                                       QAudio::LinearVolumeScale));
    }
    if (m_volume <= 0.0) {
        m_audioIODevice.clear();
    }

    emit volumeChanged(volume);
}

void QmlAVPlayer::setPresentationEnabled(QmlAVPropertyType<bool> enabled)
{
    if (m_presentationEnabled == enabled) {
        return;
    }

    m_presentationEnabled = enabled;
    m_presentationEnabledAtom.store(enabled, std::memory_order_release);

    if (!enabled) {
        m_framePaceTimer.stop();
        {
            std::lock_guard<std::mutex> lock(m_pendingVideoFrameMutex);
            m_pendingVideoFrames.clear();
            m_videoFrameQueued.store(false, std::memory_order_release);
        }
        m_lastPresentedPtsUs = AV_NOPTS_VALUE;
        m_lastPresentedWallUs = 0;
    }

    emit presentationEnabledChanged(enabled);
}

void QmlAVPlayer::setAutoReconnect(QmlAVPropertyType<bool> autoReconnect)
{
    if (m_autoReconnect == autoReconnect) {
        return;
    }

    m_autoReconnect = autoReconnect;
    if (!m_autoReconnect) {
        cancelReconnect();
    }

    emit autoReconnectChanged(autoReconnect);
}

bool QmlAVPlayer::load()
{
    if (!m_demuxer && m_source.isValid() && !m_source.isEmpty()) {
        m_demuxer = new QmlAVDemuxer();
        const bool audioEnabled = !m_muted && m_volume > 0.0;
        m_audioEnabledAtom.store(audioEnabled, std::memory_order_release);
        m_demuxer->setAudioEnabled(audioEnabled);

        connect(m_demuxer, &QmlAVDemuxer::frameFinished, this, &QmlAVPlayer::onFrameDecoded, Qt::DirectConnection);
        connect(m_demuxer, &QmlAVDemuxer::playbackStateChanged, this, &QmlAVPlayer::setPlaybackState);
        connect(m_demuxer, &QmlAVDemuxer::mediaStatusChanged, this, &QmlAVPlayer::setStatus);
        connect(m_demuxer, &QmlAVDemuxer::errorOccurred, this, &QmlAVPlayer::setErrorString);

        m_demuxer->load(m_source, m_avOptions);

        return true;
    }

    return false;
}

void QmlAVPlayer::scheduleReconnect()
{
    if (!m_autoPlay || !m_autoReconnect || !m_source.isValid() || m_source.isEmpty()) {
        setReconnecting(false);
        setReconnectDelayMs(0);
        return;
    }

    setReconnecting(true);
    setReconnectAttempt(m_reconnectAttempt + 1);

    if (m_reconnectAttempt == 1) {
        m_currentBackoffMs = m_reconnectInterval;
    } else {
        m_currentBackoffMs = std::min(m_maxReconnectInterval, static_cast<int>(m_currentBackoffMs * 1.5));
        if (m_videoSurface && m_videoSurface->isActive()) {
            m_videoSurface->stop();
        }
        setHasVideo(false);
    }

    const int jitterMs = static_cast<int>(QRandomGenerator::global()->bounded(250));
    const int delayMs = std::min(m_maxReconnectInterval, m_currentBackoffMs + jitterMs);

    setReconnectDelayMs(delayMs);

    logInfo() << QString("Scheduling reconnect attempt %1 in %2 ms for %3")
                 .arg(m_reconnectAttempt)
                 .arg(delayMs)
                 .arg(m_source.toString());

    m_reconnectTimer.start(delayMs);
}

void QmlAVPlayer::cancelReconnect()
{
    m_reconnectTimer.stop();
    setReconnecting(false);
    setReconnectAttempt(0);
    setReconnectDelayMs(0);
    setErrorString(QString());
    m_currentBackoffMs = m_reconnectInterval;
}

void QmlAVPlayer::onReconnectTimer()
{
    if (m_autoPlay && m_autoReconnect && m_reconnecting && m_source.isValid() && !m_source.isEmpty()) {
        setReconnectDelayMs(0);
        setErrorString(QString());
        logInfo() << QString("Executing reconnect attempt %1 for %2")
                     .arg(m_reconnectAttempt)
                     .arg(m_source.toString());
        cleanup(m_reconnectAttempt <= 1);
        m_timeSinceLastVideoFrame.restart();
        if (load()) {
            m_demuxer->start();
            m_metricsTimer.start();
        }
    }
}

void QmlAVPlayer::stateMachine()
{
    logDebug() << QString("stateMachine[m_status=%1; m_playbackState=%2]()").arg(m_status).arg(m_playbackState);

    if (m_playbackState == QMediaPlayer::PausedState) {
        logInfo() << QString("%1:%2 Not implemented!").arg(__FILE__).arg(__LINE__);
    } else if (m_playbackState == QMediaPlayer::StoppedState) {
        switch (m_status) {
        case QMediaPlayer::NoMedia:
        case QMediaPlayer::EndOfMedia:
        case QMediaPlayer::InvalidMedia: {
            // Internal demuxer interrupt or error
            if (m_demuxer) {
                const bool isLive = m_demuxer->clock().realTime;
                const bool willReconnect = m_autoPlay && (
                    m_loops == -1 /*MediaPlayer.Infinite*/ ||
                    (m_autoReconnect && (m_status != QMediaPlayer::EndOfMedia || isLive))
                );
                const bool preserveFrame = willReconnect && (m_reconnectAttempt == 0) && m_hasVideo;
                cleanup(preserveFrame);

                if (willReconnect) {
                    scheduleReconnect();
                }
            }
            break;
        }
        default:
            break;
        }
    }
}

void QmlAVPlayer::reset()
{
    if (m_complete) {
        cleanup();

        if (m_autoPlay) {
            play();
        } else if (m_autoLoad) {
            load();
        }
    }
}

void QmlAVPlayer::updateMetrics()
{
    if (m_sawVideoFrameSinceMetrics.exchange(false, std::memory_order_relaxed)) {
        m_timeSinceLastVideoFrame.restart();
    }

    // Stalled video feed watchdog: if video is active and no video frame was presented for > 15s,
    // immediately tear down the socket first so the camera/HomeBase can clean up before backoff expires.
    if (m_playbackState == QMediaPlayer::PlayingState && m_hasVideo && m_autoReconnect && !m_reconnecting) {
        if (m_timeSinceLastVideoFrame.isValid() && m_timeSinceLastVideoFrame.hasExpired(15000)) {
            logWarning() << QString("Stalled video feed detected (no frames for 15s). Closing socket and scheduling reconnect: %1").arg(m_source.toString());
            cleanup(true);
            scheduleReconnect();
            return;
        }
    }

    qint64 elapsed = m_fpsTimer.restart();
    if (elapsed > 0) {
        double currentFps = (m_presentedFramesCount * 1000.0) / elapsed;
        setFps(std::round(currentFps * 10.0) / 10.0);
    }
    m_presentedFramesCount = 0;

    if (m_demuxer) {
        if (!m_hasAudio && m_demuxer->hasAudioStream()) {
            setHasAudio(true);
        }
        auto stat = m_demuxer->stat();
        setFramesDecoded(stat.value("videoFramesDecoded").toInt());
        setFramesDiscarded(stat.value("videoFramesDiscarded").toInt() + m_supersededVideoFrames.load(std::memory_order_relaxed));

        qulonglong dropped = stat.value("videoPacketsDropped").toULongLong();
        if (dropped < m_lastPacketsDropped) {
            m_lastPacketsDropped = 0; // New demuxer after reconnect
        }
        if (dropped > m_lastPacketsDropped) {
            logWarning() << QString("Decoder fell behind: skipped %1 video packets to the next keyframe (%2)")
                                .arg(dropped - m_lastPacketsDropped).arg(m_source.toString(QUrl::RemoveUserInfo));
            m_lastPacketsDropped = dropped;
        }

        QString codec = m_demuxer->videoCodecName();
        if (!codec.isEmpty()) {
            setVideoCodec(codec);
        }

        QSize res = m_demuxer->videoResolution();
        if (res.isValid()) {
            setVideoResolution(QString("%1x%2").arg(res.width()).arg(res.height()));
        }

        int64_t br = m_demuxer->bitrate();
        if (br > 0) {
            setBitrate(br / 1000); // in kbps
        }

        setIsHWAccelerated(m_demuxer->isHWAccelerated());
    }
}

void QmlAVPlayer::setPlaybackState(const QMediaPlayer::State state)
{
    if (m_playbackState == state) {
        return;
    }

    logDebug() << QString("setPlaybackState(state=%1)").arg(state);

    m_playbackState = state;

    if (sender()) {
        stateMachine();
    }

    emit playbackStateChanged(state);
}

void QmlAVPlayer::setStatus(const QMediaPlayer::MediaStatus status)
{
    if (m_status == status) {
        return;
    }

    logDebug() << QString("setStatus(status=%1)").arg(status);

    m_status = status;

    stateMachine();

    if (m_reconnecting && m_playbackState == QMediaPlayer::PlayingState && m_demuxer &&
        status == QMediaPlayer::BufferedMedia &&
        !m_demuxer->hasVideoStream() && m_demuxer->hasAudioStream()) {
        cancelReconnect();
    }

    emit statusChanged(status);
}

void QmlAVPlayer::setHasVideo(bool hasVideo)
{
    if (m_hasVideo == hasVideo) {
        return;
    }

    logDebug() << QString("setHasVideo(hasVideo=%1)").arg(hasVideo);

    m_hasVideo = hasVideo;

    emit hasVideoChanged(hasVideo);
}

void QmlAVPlayer::setHasAudio(bool hasAudio)
{
    if (m_hasAudio == hasAudio) {
        return;
    }

    logDebug() << QString("setHasAudio(hasAudio=%1)").arg(hasAudio);

    m_hasAudio = hasAudio;

    emit hasAudioChanged(hasAudio);
}

void QmlAVPlayer::setFps(double fps)
{
    if (qFuzzyCompare(m_fps, fps)) return;
    m_fps = fps;
    emit fpsChanged(fps);
}

void QmlAVPlayer::setBitrate(qint64 bitrate)
{
    if (m_bitrate == bitrate) return;
    m_bitrate = bitrate;
    emit bitrateChanged(bitrate);
}

void QmlAVPlayer::setVideoCodec(const QString &codec)
{
    if (m_videoCodec == codec) return;
    m_videoCodec = codec;
    emit videoCodecChanged(codec);
}

void QmlAVPlayer::setVideoResolution(const QString &res)
{
    if (m_videoResolution == res) return;
    m_videoResolution = res;
    emit videoResolutionChanged(res);
}

void QmlAVPlayer::setIsHWAccelerated(bool hw)
{
    if (m_isHWAccelerated == hw) return;
    m_isHWAccelerated = hw;
    emit isHWAcceleratedChanged(hw);
}

void QmlAVPlayer::setFramesDecoded(int count)
{
    if (m_framesDecoded == count) return;
    m_framesDecoded = count;
    emit framesDecodedChanged(count);
}

void QmlAVPlayer::setFramesDiscarded(int count)
{
    if (m_framesDiscarded == count) return;
    m_framesDiscarded = count;
    emit framesDiscardedChanged(count);
}

void QmlAVPlayer::setReconnecting(bool reconnecting)
{
    if (m_reconnecting == reconnecting) return;
    m_reconnecting = reconnecting;
    m_reconnectingAtom.store(reconnecting, std::memory_order_release);
    emit reconnectingChanged(reconnecting);
}

void QmlAVPlayer::setReconnectAttempt(int attempt)
{
    if (m_reconnectAttempt == attempt) return;
    m_reconnectAttempt = attempt;
    emit reconnectAttemptChanged(attempt);
}

void QmlAVPlayer::setReconnectDelayMs(int delayMs)
{
    if (m_reconnectDelayMs == delayMs) return;
    m_reconnectDelayMs = delayMs;
    emit reconnectDelayMsChanged(delayMs);
}

void QmlAVPlayer::setErrorString(const QString &error)
{
    if (m_errorString == error) return;
    m_errorString = error;
    emit errorStringChanged(error);
}
