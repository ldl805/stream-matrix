#ifndef QMLAVDECODER_H
#define QMLAVDECODER_H

#include <mutex>

extern "C" {
#include <libavutil/time.h>
}

#include <QVideoSurfaceFormat>
#include <QAudioOutput>

#include "qmlavthread.h"
#include "qmlavresampler.h"

struct AVCodecContext;
struct SwsContext;

class QmlAVMediaContextHolder;
class QmlAVOptions;
class QmlAVFrame;
class QmlAVHWOutput;

class QmlAVDecoder
{
public:
    struct Clock {
        std::atomic<int64_t> startTime{0};
        QmlAVRelaxedAtomic<bool> realTime = true;
        QmlAVReleaseAcquireAtomic<int64_t> videoLeftPts = 0; // PTS of the last destructed video frame
        QmlAVReleaseAcquireAtomic<int64_t> audioLeftPts = 0; // PTS of the last destructed audio frame

        static int64_t now() { return av_gettime_relative(); }
    };

    struct Counters {
        QmlAVRelaxedAtomic<uint32_t> packetsDecoded = 0;
        QmlAVRelaxedAtomic<uint32_t> framesDecoded = 0;
        QmlAVRelaxedAtomic<uint32_t> framesDiscarded = 0;

    protected:
        QmlAVReleaseAcquireAtomic<int> frameQueueLength = 0;

        friend class QmlAVDecoder;
        friend class QmlAVFrame;
    };

    enum Type {
        TypeUnknown,
        TypeVideo,
        TypeAudio
    };

protected:
    QmlAVDecoder(QmlAVMediaContextHolder *context, Type type = TypeUnknown);

public:
    virtual ~QmlAVDecoder();

    Type type() const { return m_type; }
    QString typeName() const { return m_type == TypeVideo ? "Video" : "Audio"; }

    bool open(const AVStream *avStream, const QmlAVOptions &avOptions);
    bool isOpen() const;
    QString name() const;
    int streamIndex() const { return m_streamIndex; }
    AVRational timeBase() const { return m_timeBase; }
    int64_t startTime() const { return m_startTime; }
    AVRational sampleAspectRatio() const { return m_sampleAspectRatio; }

    void setDropOnOverflow(bool drop) { m_threadTask.argsQueue()->setDropOnOverflow(drop); }
    void setPacketQueueLimit(size_t limit) { m_threadTask.argsQueue()->setProducerLimit(limit); }
    // On packet queue overflow, skip ahead to the next keyframe instead of dropping arbitrary packets
    void setKeyframeAwareDrop() {
        m_threadTask.argsQueue()->setSyncPointPredicate([](const auto &args) {
            const auto &avPacket = std::get<AVPacketPtr>(args);
            return avPacket && (avPacket->flags & AV_PKT_FLAG_KEY) != 0;
        });
    }

    bool decodeAVPacket(const AVPacketPtr &avPacket);
    bool decodeAVPacket(AVPacketPtr &&avPacket);

    void interruptQueue() { m_threadTask.argsQueue()->requestInterrupt(); }
    void requestInterrupt(bool wait = false);
    bool isRunning() const {
        std::lock_guard<std::mutex> lock(m_threadMutex);
        return m_thread.isRunning();
    }
    void waitForEmptyPacketQueue() {
        bool running = false;
        {
            std::lock_guard<std::mutex> lock(m_threadMutex);
            running = m_thread.isRunning();
        }
        if (running) {
            m_threadTask.argsQueue()->waitForEmpty();
        }
    }
    void clearPacketQueue() { m_threadTask.argsQueue()->clear(); }

    int packetQueueLength() const { return m_threadTask.argsQueue()->length(); }
    size_t packetsDropped() const { return m_threadTask.argsQueue()->droppedCount(); }
    int frameQueueLength() const { return m_counters.frameQueueLength; }

    auto &counters() { return m_counters; }
    const auto &counters() const { return m_counters; }

signals:
    void frameFinished(const std::shared_ptr<QmlAVFrame> frame);

protected:
    QmlAVLoopController worker(const AVPacketPtr &avPacket);

    virtual bool initVideoDecoder([[maybe_unused]] const QmlAVOptions &avOptions) { return true; }
    virtual void resetHWOutput() { }
    virtual const std::shared_ptr<QmlAVFrame> makeFrame([[maybe_unused]] const AVFramePtr &avFrame,
                                                        [[maybe_unused]] const std::shared_ptr<QmlAVMediaContextHolder> &context) const {
        // NOTE: Cannot be pure virtual!
        // A stub method called on an early (static) binding when the destructor is executed.
        return {};
    }

protected:
    AVCodecContext *m_avCodecCtx;
    QMLAVSoftLimit<double> m_frameQueueLimit;

private:
    Type m_type;
    // We do not use std::weak_ptr so that the class instance can be created in the constructor
    QmlAVMediaContextHolder *m_context;

    int m_streamIndex = -1;
    AVRational m_timeBase = {0, 1};
    int64_t m_startTime = AV_NOPTS_VALUE;
    AVRational m_sampleAspectRatio = {0, 1};

    AVFramePtr m_scratchFrame;
    QmlAVThreadTask<decltype(&QmlAVDecoder::worker)> m_threadTask;
    mutable std::mutex m_threadMutex;
    QmlAVThreadLiveController<QmlAVLoopController> m_thread;

    Counters m_counters;
};

class QmlAVVideoDecoder final : public QmlAVDecoder
{
public:
    QmlAVVideoDecoder(QmlAVMediaContextHolder *context);
    ~QmlAVVideoDecoder() override;

    std::shared_ptr<QmlAVHWOutput> hwOutput() const { return m_hwOutput; }
    bool isHWAccelerated() const;
    AVFramePtr swsScale(const AVFramePtr &srcFrame, AVPixelFormat dstFormat);
    AVPixelFormat resolveSwPixelFormat(AVBufferRef *hwFramesCtxRef);

protected:
    bool initVideoDecoder(const QmlAVOptions &avOptions) override;
    void resetHWOutput() override { m_hwOutput.reset(); }
    static AVPixelFormat negotiatePixelFormatCb(struct AVCodecContext *avCodecCtx, const AVPixelFormat *avCodecPixelFormats);
    const std::shared_ptr<QmlAVFrame> makeFrame(const AVFramePtr &avFrame, const std::shared_ptr<QmlAVMediaContextHolder> &context) const override;

private:
    std::shared_ptr<QmlAVHWOutput> m_hwOutput;
    std::mutex m_swsMutex;
    SwsContext *m_swsCtx = nullptr;
    std::mutex m_hwFmtMutex;
    AVBufferRef *m_cachedHwFramesRef = nullptr;
    AVPixelFormat m_cachedSwPixelFormat = AV_PIX_FMT_NONE;
};

class QmlAVAudioDecoder final : public QmlAVDecoder
{
public:
    QmlAVAudioDecoder(QmlAVMediaContextHolder *context);

    auto &resampler() { return m_resampler; }

protected:
    std::shared_ptr<QmlAVFrame> const makeFrame(const AVFramePtr &avFrame, const std::shared_ptr<QmlAVMediaContextHolder> &context) const override;

private:
    QmlAVResampler m_resampler;
};

#endif // QMLAVDECODER_H
