#include "qmlavdecoder.h"
#include "qmlavdemuxer.h"
#include "qmlavoptions.h"
#include "qmlavframe.h"
#include "qmlavhwoutput.h"

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
#include <libswscale/swscale.h>
}

// Backlog limit before keyframe-aware overflow handling.
// Set to 160 packets (~5s at 30 fps) so the buffer spans standard IP camera GOP intervals (2-4s /
// 60-120 frames). During normal playback, queue length remains 0-2 packets; on overflow, the queue
// skips ahead to the newest keyframe cleanly without triggering false multi-second sync stalls.
#define VIDEO_PACKETS_LIMIT 160
#define AUDIO_PACKETS_LIMIT 64
#define VIDEO_FRAMES_LIMIT 24
#define AUDIO_FRAMES_LIMIT 16

QmlAVDecoder::QmlAVDecoder(QmlAVMediaContextHolder *context, Type type)
    : m_avCodecCtx(nullptr)
    , m_type(type)
    , m_context(context)
    , m_streamIndex(-1)
    , m_threadTask(&QmlAVDecoder::worker)
{
    qRegisterMetaType<std::shared_ptr<QmlAVFrame>>();

    m_threadTask.argsQueue()->setProducerLimit(m_type == TypeVideo ? VIDEO_PACKETS_LIMIT : AUDIO_PACKETS_LIMIT);
}

QmlAVDecoder::~QmlAVDecoder()
{
    requestInterrupt(true);
    m_scratchFrame.unref();
    avcodec_free_context(&m_avCodecCtx);
}

void QmlAVDecoder::requestInterrupt(bool wait)
{
    m_threadTask.argsQueue()->requestInterrupt();
    std::lock_guard<std::mutex> lock(m_threadMutex);
    m_thread.requestInterrupt(wait);
}

bool QmlAVDecoder::open(const AVStream *avStream, const QmlAVOptions &avOptions)
{
    int ret;

    if (!avStream || m_avCodecCtx) {
        return false;
    }

    const AVCodec *codec = avOptions.avCodec(avStream->codecpar);
    if (codec) {
        m_avCodecCtx = avcodec_alloc_context3(codec);
        if (!m_avCodecCtx) {
            logWarning() << "Unable allocate codec context";
            return false;
        }

        ret = avcodec_parameters_to_context(m_avCodecCtx, avStream->codecpar);
        if (ret < 0) {
            logWarning() << QString("Unable fill codec context: \"%1\" (%2)").arg(av_err2str(ret)).arg(ret);
            avcodec_free_context(&m_avCodecCtx);
            return false;
        }

        if (m_type == TypeVideo) {
            // Enable multi-threaded slice & frame decoding for software video on multi-core / Pi 5
            m_avCodecCtx->thread_count = 2;
            m_avCodecCtx->thread_type = FF_THREAD_SLICE | FF_THREAD_FRAME;
            if (m_context && m_context->clock.realTime) {
                m_avCodecCtx->flags2 |= AV_CODEC_FLAG2_FAST;
            }
        }

        if (!initVideoDecoder(avOptions)) {
            avcodec_free_context(&m_avCodecCtx);
            return false;
        }

        if (m_type == TypeVideo && m_avCodecCtx->hw_device_ctx != nullptr) {
            // Hardware decoders manage their own surface pools; single-threaded dispatch avoids pool contention and latency
            m_avCodecCtx->thread_count = 1;
        }

        auto buildOpts = [&](bool logLowDelay) {
            AVDictionaryPtr o = static_cast<AVDictionaryPtr>(avOptions);
            if (m_type == TypeVideo) {
                // NOTE: FFmpeg silently disables frame threading when AV_CODEC_FLAG_LOW_DELAY is set
                // (see validate_thread_parameters() in libavcodec/pthread.c). Most IP cameras send a single
                // slice per frame, so slice threading alone leaves decoding on one core. Frame threading costs
                // (threads - 1) frames of latency, which is a good trade for smooth playback on the Pi.
                // Users can still force the old behaviour with "-threads 1 -flags low_delay".
                auto threads = o.get("threads");
                bool singleThreaded = threads.has_value() && *threads == "1";
                if (!singleThreaded) {
                    if (auto flags = o.get("flags"); flags.has_value()) {
                        bool removed = false;
                        std::string kept = QmlAV::removeFlag(*flags, "low_delay", removed);
                        if (removed) {
                            if (logLowDelay) {
                                logInfo() << "Ignoring \"-flags low_delay\" for video: it disables frame-threaded decoding";
                            }
                            if (kept.empty()) {
                                o.remove("flags");
                            } else {
                                o.replace("flags", kept);
                            }
                        }
                    }
                }
            }
            return o;
        };

        AVDictionaryPtr opts = buildOpts(true);
        ret = avcodec_open2(m_avCodecCtx, codec, opts);
        if (ret < 0 && m_type == TypeVideo && m_avCodecCtx->hw_device_ctx != nullptr) {
            logWarning() << QString("Unable initialize HW codec context: \"%1\" (%2), retrying in software mode")
                                .arg(av_err2str(ret)).arg(ret);
            av_buffer_unref(&m_avCodecCtx->hw_device_ctx);
            m_avCodecCtx->get_format = nullptr;
            resetHWOutput();
            avcodec_free_context(&m_avCodecCtx);

            m_avCodecCtx = avcodec_alloc_context3(codec);
            if (!m_avCodecCtx) {
                logWarning() << "Unable allocate codec context for software fallback";
                return false;
            }
            ret = avcodec_parameters_to_context(m_avCodecCtx, avStream->codecpar);
            if (ret < 0) {
                logWarning() << QString("Unable fill codec context for software fallback: \"%1\" (%2)").arg(av_err2str(ret)).arg(ret);
                avcodec_free_context(&m_avCodecCtx);
                return false;
            }
            m_avCodecCtx->thread_count = 2;
            m_avCodecCtx->thread_type = FF_THREAD_SLICE | FF_THREAD_FRAME;
            m_avCodecCtx->get_format = nullptr;
            if (m_context && m_context->clock.realTime) {
                m_avCodecCtx->flags2 |= AV_CODEC_FLAG2_FAST;
            }
            opts = buildOpts(false);
            ret = avcodec_open2(m_avCodecCtx, codec, opts);
        }
        if (ret < 0) {
            logWarning() << QString("Unable initialize codec context: \"%1\" (%2)").arg(av_err2str(ret)).arg(ret);
            avcodec_free_context(&m_avCodecCtx);
            return false;
        }

        logDebug() << "avcodec_open2() options ignored: " << QmlAV::Quote << opts.toString();

        if (m_type == TypeVideo) {
            QString mode;
            if (m_avCodecCtx->active_thread_type & FF_THREAD_FRAME) {
                mode = "frame";
            } else if (m_avCodecCtx->active_thread_type & FF_THREAD_SLICE) {
                mode = "slice";
            } else {
                mode = "none";
            }
            logInfo() << QString("Video decoder \"%1\": %2 thread(s), threading mode: %3")
                             .arg(codec->name).arg(m_avCodecCtx->thread_count).arg(mode);
        }

        m_streamIndex = avStream->index;
        m_timeBase = avStream->time_base;
        m_startTime = avStream->start_time;
        if (avStream->codecpar) {
            m_sampleAspectRatio = avStream->codecpar->sample_aspect_ratio;
        }
        if (m_context) {
            setDropOnOverflow(m_context->clock.realTime);
        }

        // Start video decoder worker immediately; audio worker starts lazily on first unmuted packet
        if (m_type == TypeVideo) {
            std::lock_guard<std::mutex> lock(m_threadMutex);
            if (!m_threadTask.argsQueue()->isInterrupted()) {
                m_thread = m_threadTask.getLiveController();
            }
        }

        return true;
    }

    return false;
}

bool QmlAVDecoder::isOpen() const
{
    return m_avCodecCtx && avcodec_is_open(m_avCodecCtx);
}

QString QmlAVDecoder::name() const
{
    return isOpen() ? m_avCodecCtx->codec->name : "";
}

bool QmlAVDecoder::decodeAVPacket(const AVPacketPtr &avPacket)
{
    if (isOpen()) {
        {
            std::lock_guard<std::mutex> lock(m_threadMutex);
            if (m_threadTask.argsQueue()->isInterrupted()) {
                return false;
            }
            if (!m_thread.isRunning()) {
                m_thread = m_threadTask.getLiveController();
            }
        }
        return m_threadTask(this, avPacket);
    }

    return false;
}

bool QmlAVDecoder::decodeAVPacket(AVPacketPtr &&avPacket)
{
    if (isOpen()) {
        {
            std::lock_guard<std::mutex> lock(m_threadMutex);
            if (m_threadTask.argsQueue()->isInterrupted()) {
                return false;
            }
            if (!m_thread.isRunning()) {
                m_thread = m_threadTask.getLiveController();
            }
        }
        return m_threadTask(this, std::move(avPacket));
    }

    return false;
}

QmlAVLoopController QmlAVDecoder::worker(const AVPacketPtr &avPacket)
{
    assert(m_avCodecCtx);

    if (!m_scratchFrame.get()) {
        m_scratchFrame = AVFramePtr();
        if (!m_scratchFrame.get()) {
            return QmlAVLoopController::Continue;
        }
    }

    if (m_context && m_context->clock.realTime) {
        const int maxQueuedFrames = (m_type == TypeVideo) ? VIDEO_FRAMES_LIMIT : AUDIO_FRAMES_LIMIT;
        auto dispatchFrame = [&]() {
            if (frameQueueLength() < maxQueuedFrames) {
                auto f = makeFrame(m_scratchFrame, m_context->shared_from_this());
                m_scratchFrame.unref();
                if (f && f->isValid()) {
                    m_counters.framesDecoded++;
                    if (m_context->demuxer) {
                        m_context->demuxer->frameHandler(f);
                    }
                }
            } else {
                m_scratchFrame.unref();
                m_counters.framesDiscarded++;
                logDebug() << QString("Exceeding %1 frame queue limit (%2)").arg(typeName()).arg(maxQueuedFrames);
            }
        };

        // Real-time RTSP/network mode: send packet and immediately drain all ready frames
        int ret = avcodec_send_packet(m_avCodecCtx, avPacket);
        while (ret == AVERROR(EAGAIN)) {
            // Buffer full: drain ready frames first, then resend
            int r = avcodec_receive_frame(m_avCodecCtx, m_scratchFrame);
            if (r < 0) {
                break;
            }
            dispatchFrame();
            ret = avcodec_send_packet(m_avCodecCtx, avPacket);
        }

        if (ret < 0) {
            if (ret != AVERROR_EOF && ret != AVERROR(EAGAIN)) {
                logWarning() << QString("Unable send packet to decoder: \"%1\" (%2)").arg(av_err2str(ret)).arg(ret);
            }
        } else {
            m_counters.packetsDecoded++;
        }

        while (true) {
            int r = avcodec_receive_frame(m_avCodecCtx, m_scratchFrame);
            if (r == AVERROR(EAGAIN) || r == AVERROR_EOF) {
                break;
            }
            if (r < 0) {
                logWarning() << QString("Unable to read decoded frame: \"%1\" (%2)").arg(av_err2str(r)).arg(r);
                break;
            }
            dispatchFrame();
        }

        return QmlAVLoopController::Continue;
    }

    // Non-realtime mode (local files with presentation time sync)
    int ret = avcodec_receive_frame(m_avCodecCtx, m_scratchFrame);
    if (ret < 0) {
        if (ret != AVERROR_EOF && ret != AVERROR(EAGAIN)) {
            logWarning() << QString("Unable to read decoded frame: \"%1\" (%2)").arg(av_err2str(ret)).arg(ret);
        }
        if (ret == AVERROR_EOF) {
            return QmlAVLoopController::Continue;
        }

        const AVPacket *pkt = avPacket ? avPacket.get() : nullptr;
        ret = avcodec_send_packet(m_avCodecCtx, pkt);
        if (ret < 0) {
            if (ret != AVERROR_EOF) {
                logWarning() << QString("Unable send packet to decoder: \"%1\" (%2)").arg(av_err2str(ret)).arg(ret);
            }
            return QmlAVLoopController::Continue;
        }
        if (pkt) {
            m_counters.packetsDecoded++;
            return QmlAVLoopController::Continue;
        }
        // Flush packet accepted: keep retrying until avcodec_receive_frame() returns AVERROR_EOF
        return QmlAVLoopController::Retry;
    } else {
        if (m_frameQueueLimit.addValue(frameQueueLength())) {
            auto f = makeFrame(m_scratchFrame, m_context->shared_from_this());
            m_scratchFrame.unref();
            if (f && f->isValid()) {
                m_counters.framesDecoded++;
                if (m_context && m_context->demuxer) {
                    m_context->demuxer->frameHandler(f);
                    const int64_t framePts = f->pts();
                    if (framePts != AV_NOPTS_VALUE) {
                        auto presentTime = m_context->demuxer->startTime() + framePts - f->startPts();
                        return QmlAVLoopController(QmlAVLoopController::Retry, presentTime - Clock::now());
                    }
                }
            }
        } else {
            m_scratchFrame.unref();
            m_counters.framesDiscarded++;
            logDebug() << QString("Exceeding %1 frame queue limit: ").arg(typeName()) << m_frameQueueLimit;
        }
    }

    return QmlAVLoopController::Retry;
}

QmlAVVideoDecoder::QmlAVVideoDecoder(QmlAVMediaContextHolder *context)
    : QmlAVDecoder(context, TypeVideo)
{   
    setPacketQueueLimit(VIDEO_PACKETS_LIMIT);
    setDropOnOverflow(true);
    setKeyframeAwareDrop();
    m_frameQueueLimit.setLimit(VIDEO_FRAMES_LIMIT);
}

QmlAVVideoDecoder::~QmlAVVideoDecoder()
{
    {
        std::lock_guard<std::mutex> lock(m_swsMutex);
        if (m_swsCtx) {
            sws_freeContext(m_swsCtx);
            m_swsCtx = nullptr;
        }
    }
    {
        std::lock_guard<std::mutex> lock(m_hwFmtMutex);
        av_buffer_unref(&m_cachedHwFramesRef);
        m_cachedSwPixelFormat = AV_PIX_FMT_NONE;
    }
    if (m_avCodecCtx) {
        av_buffer_unref(&m_avCodecCtx->hw_device_ctx);
    }
}

AVFramePtr QmlAVVideoDecoder::swsScale(const AVFramePtr &srcFrame, AVPixelFormat dstFormat)
{
    AVFramePtr avFrameSws;
    if (!srcFrame || !avFrameSws.get()) {
        return {};
    }

    AVPixelFormat srcAVFormat = QmlAVPixelFormat(srcFrame->format); // Normalize

    std::lock_guard<std::mutex> lock(m_swsMutex);
    m_swsCtx = sws_getCachedContext(m_swsCtx,
                                    srcFrame->width, srcFrame->height,
                                    srcAVFormat,
                                    srcFrame->width, srcFrame->height,
                                    dstFormat,
                                    SWS_FAST_BILINEAR,
                                    nullptr, nullptr, nullptr);

    if (!m_swsCtx) {
        return {};
    }

    avFrameSws->width = srcFrame->width;
    avFrameSws->height = srcFrame->height;
    avFrameSws->format = dstFormat;
    int ret = av_frame_get_buffer(avFrameSws, FFMPEG_ALIGNMENT);
    if (ret < 0) {
        logWarning() << QString("Failed to allocate buffer for swsScale: \"%1\" (%2)").arg(av_err2str(ret)).arg(ret);
        return {};
    }

    sws_scale(m_swsCtx, srcFrame->data, srcFrame->linesize, 0, srcFrame->height, avFrameSws->data, avFrameSws->linesize);

    return avFrameSws;
}

AVPixelFormat QmlAVVideoDecoder::resolveSwPixelFormat(AVBufferRef *hwFramesCtxRef)
{
    if (!hwFramesCtxRef || !hwFramesCtxRef->data) {
        return AV_PIX_FMT_NONE;
    }

    {
        std::lock_guard<std::mutex> lock(m_hwFmtMutex);
        if (m_cachedHwFramesRef && m_cachedHwFramesRef->data == hwFramesCtxRef->data) {
            return m_cachedSwPixelFormat;
        }
    }

    AVHWFramesContext *hwFramesCtx = reinterpret_cast<AVHWFramesContext *>(hwFramesCtxRef->data);
    QmlAVPixelFormat swFmt(hwFramesCtx->sw_format);
    AVPixelFormat resolved = swFmt;

    if (!swFmt.isQtNative()) {
        // For tiled/proprietary HW formats (e.g. rpi4_8 / SAND128 on Raspberry Pi 5 DRM HEVC),
        // query libavutil for supported direct transfer target formats (e.g. yuv420p, nv12).
        AVPixelFormat *formats = nullptr;
        if (av_hwframe_transfer_get_formats(hwFramesCtxRef,
                                            AV_HWFRAME_TRANSFER_DIRECTION_FROM,
                                            &formats, 0) == 0 && formats) {
            AVPixelFormat chosen = AV_PIX_FMT_NONE;
            for (int i = 0; formats[i] != AV_PIX_FMT_NONE; ++i) {
                if (QmlAVPixelFormat(formats[i]).isQtNative()) {
                    chosen = formats[i];
                    break;
                }
            }
            if (chosen == AV_PIX_FMT_NONE && formats[0] != AV_PIX_FMT_NONE) {
                chosen = formats[0];
            }
            av_free(formats);
            if (chosen != AV_PIX_FMT_NONE) {
                resolved = chosen;
            }
        }
    }

    std::lock_guard<std::mutex> lock(m_hwFmtMutex);
    av_buffer_unref(&m_cachedHwFramesRef);
    m_cachedHwFramesRef = av_buffer_ref(hwFramesCtxRef);
    m_cachedSwPixelFormat = resolved;
    return resolved;
}

bool QmlAVVideoDecoder::isHWAccelerated() const
{
    return m_hwOutput != nullptr || (m_avCodecCtx && m_avCodecCtx->hw_device_ctx != nullptr);
}

bool QmlAVVideoDecoder::initVideoDecoder(const QmlAVOptions &avOptions)
{
    if (!m_avCodecCtx) {
        return false;
    }

    m_avCodecCtx->get_format = negotiatePixelFormatCb;

    AVHWDeviceType avHWDeviceType = avOptions.avHWDeviceType();
#if defined(__linux__) && defined(__aarch64__) && !defined(__ANDROID__)
    // On ARM64 Linux (Raspberry Pi 5 / SBCs), automatically use DRM hardware decoding for HEVC/H.265
    // if no explicit hwaccel was specified and the codec supports AV_HWDEVICE_TYPE_DRM.
    if (avHWDeviceType == AV_HWDEVICE_TYPE_NONE && m_avCodecCtx->codec_id == AV_CODEC_ID_HEVC && m_avCodecCtx->codec) {
        for (int i = 0; const AVCodecHWConfig *config = avcodec_get_hw_config(m_avCodecCtx->codec, i); ++i) {
            if ((config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) &&
                config->device_type == AV_HWDEVICE_TYPE_DRM) {
                avHWDeviceType = AV_HWDEVICE_TYPE_DRM;
                break;
            }
        }
    }
#endif
    if (avHWDeviceType != AV_HWDEVICE_TYPE_NONE) {
        AVDictionaryPtr opts;
        AVBufferRef *avHWDeviceCtx = nullptr;

        m_hwOutput = avOptions.hwOutput();
        if (m_hwOutput && m_hwOutput->type() == QmlAVHWOutput::TypeVAAPI_GLX) {
            // NOTE: The X11 windowing subsystem can also be initialized in the "QmlAVHWOutput_VAAPI_GLX" module manually
            opts.set("connection_type", "x11");
        }

        // TODO: Use parameters to initialize the HW device. See ffmpeg_hw.c (-hwaccel_device, -init_hw_device options)
        if (av_hwdevice_ctx_create(&avHWDeviceCtx, avHWDeviceType, nullptr, opts, 0) < 0) {
            logWarning() << "Failed to create HW device (" << av_hwdevice_get_type_name(avHWDeviceType) << "), falling back to software decoding";
            m_hwOutput.reset();
            return true;
        }

        // NOTE: This field should be set before avcodec_open2() is called and must not be written to thereafter
        m_avCodecCtx->hw_device_ctx = av_buffer_ref(avHWDeviceCtx);

        av_buffer_unref(&avHWDeviceCtx);
    }

    return true;
}

// NOTE: The default FFmpeg implementation for this callback can be seen as equal or even superior.
// See libavcodec/decode.c: avcodec_default_get_format()
AVPixelFormat QmlAVVideoDecoder::negotiatePixelFormatCb(AVCodecContext *avCodecCtx, const AVPixelFormat *avCodecPixelFormats)
{
    if (avCodecCtx->hw_device_ctx) {
        AVHWDeviceContext *hwDeviceCtx = reinterpret_cast<AVHWDeviceContext *>(avCodecCtx->hw_device_ctx->data);

        for (int i = 0; const AVCodecHWConfig *config = avcodec_get_hw_config(avCodecCtx->codec, i); ++i) {
            if (config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX &&
                config->device_type == hwDeviceCtx->type) {

                for (int i = 0; avCodecPixelFormats[i] != AV_PIX_FMT_NONE; ++i) {
                    if (avCodecPixelFormats[i] == config->pix_fmt) {
                        return avCodecPixelFormats[i];
                    }
                }
            }
        }
    }

    // Choose the first suitable entry if the HW format matching failed or the HW device context was not provided
    for (int i = 0; avCodecPixelFormats[i] != AV_PIX_FMT_NONE; ++i) {
        if (QmlAVPixelFormat(avCodecPixelFormats[i]).isQtNative()) {
            return avCodecPixelFormats[i];
        }
    }

    // NOTE: If we do reach this point, the codec will modify "avCodecPixelFormats[]" until it is satisfied
    return *avCodecPixelFormats;
}

const std::shared_ptr<QmlAVFrame> QmlAVVideoDecoder::makeFrame(const AVFramePtr &avFrame, const std::shared_ptr<QmlAVMediaContextHolder> &context) const
{
    if (avFrame && avFrame->hw_frames_ctx && !m_hwOutput) {
        AVFramePtr avFrameSw;
        if (!avFrameSw.get()) {
            return {};
        }
        // Transfer HW frame to system memory on the decoder thread so the GUI thread never stalls
        // and hardware surfaces (e.g. Pi 5 DRM) are released immediately back to the decoder pool.
        AVPixelFormat swFmt = const_cast<QmlAVVideoDecoder *>(this)->resolveSwPixelFormat(avFrame->hw_frames_ctx);
        if (swFmt != AV_PIX_FMT_NONE) {
            avFrameSw->format = swFmt;
        }
        int ret = av_hwframe_transfer_data(avFrameSw, avFrame, 0);
        if (ret != 0) {
            logWarning() << QString("Failed to transfer HW frame on decoder thread: \"%1\" (%2)")
                                .arg(av_err2str(ret)).arg(ret);
            return {};
        }
        ret = av_frame_copy_props(avFrameSw, avFrame);
        if (ret != 0) {
            logWarning() << QString("Failed to copy HW frame properties on decoder thread: \"%1\" (%2)")
                                .arg(av_err2str(ret)).arg(ret);
            return {};
        }
        return std::make_shared<QmlAVVideoFrame>(avFrameSw, context);
    }
    return std::make_shared<QmlAVVideoFrame>(avFrame, context);
}

QmlAVAudioDecoder::QmlAVAudioDecoder(QmlAVMediaContextHolder *context)
    : QmlAVDecoder(context, TypeAudio)
{
    setPacketQueueLimit(AUDIO_PACKETS_LIMIT);
    setDropOnOverflow(true);
    m_frameQueueLimit.setLimit(AUDIO_FRAMES_LIMIT);
}

const std::shared_ptr<QmlAVFrame> QmlAVAudioDecoder::makeFrame(const AVFramePtr &avFrame, const std::shared_ptr<QmlAVMediaContextHolder> &context) const
{
    return std::make_shared<QmlAVAudioFrame>(avFrame, context);
}
