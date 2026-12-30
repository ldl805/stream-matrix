#include "qmlavoptions.h"
#include "qmlavhwoutput.h"

#include <algorithm>
#include <cctype>
#include <limits>
#include <stdexcept>

#include <QGuiApplication>

extern "C" {
#include <libavutil/hwcontext.h>
#include <libavutil/parseutils.h>
}

QmlAVOptions::QmlAVOptions(const QVariantMap &avOptions)
    : m_avOptions(avOptions)
{
}

QmlAVOptions::operator AVDictionaryPtr() const
{
    AVDictionaryPtr dict;

    static const std::vector<std::string> ignoredKeys = {
        // QmlAV-internal keys handled separately
        "f", "hwaccel", "hwaccel_output", "vcodec", "codec:v", "c:v",
        "acodec", "codec:a", "c:a", "demuxer_timeout", "vn", "an", "rt", "aspect",
        // ffmpeg CLI-only options (not valid libavformat/libavcodec AVOptions)
        "thread_queue_size", "i", "y", "n", "nostdin", "hide_banner", "stats"
    };

    for (const auto &[key, value] : asKeyValueRange(m_avOptions)) {
        std::string k = key.toStdString();
        std::string v = value.toString().toStdString();

        if (std::find(ignoredKeys.begin(), ignoredKeys.end(), k) != ignoredKeys.end()) {
            continue;
        }

#if (LIBAVFORMAT_VERSION_MAJOR >= 59)
        if (k == "stimeout") {
            if (!m_avOptions.contains("timeout")) {
                logInfo() << "Mapping deprecated FFmpeg option -stimeout to -timeout (" << value << ")";
                k = "timeout";
            } else {
                continue;
            }
        }
#endif
        dict.set(k, v);
        logDebug() << "Added AVFormat option: -" << QString::fromStdString(k) << QmlAV::Space << value;
    }

    return dict;
}

LIBAVFORMAT_CONST AVInputFormat *QmlAVOptions::avInputFormat() const
{
    LIBAVFORMAT_CONST AVInputFormat *avInputFormat = nullptr;

    find("f", [&](std::string value) {
        avInputFormat = av_find_input_format(value.c_str());
        if (!avInputFormat) {
            logWarning() << "Unknown input format: -f " << value << ". Ignore this.";
        }
    });

    return avInputFormat;
}

AVHWDeviceType QmlAVOptions::avHWDeviceType() const
{
    AVHWDeviceType type = AV_HWDEVICE_TYPE_NONE;

    find("hwaccel", [&](std::string value) {
        if (value == "auto") {
#if defined(_WIN32)
            type = av_hwdevice_find_type_by_name("d3d11va");
            if (type == AV_HWDEVICE_TYPE_NONE) {
                type = av_hwdevice_find_type_by_name("dxva2");
            }
            if (type == AV_HWDEVICE_TYPE_NONE) {
                type = av_hwdevice_iterate_types(AV_HWDEVICE_TYPE_NONE);
            }
#elif defined(__linux__)
#if defined(__aarch64__) || defined(__arm__)
            const char *const candidates[] = {"drm", "vaapi"};
#else
            const char *const candidates[] = {"vaapi", "drm"};
#endif
            for (const char *name : candidates) {
                AVHWDeviceType candidate = av_hwdevice_find_type_by_name(name);
                if (candidate == AV_HWDEVICE_TYPE_NONE) {
                    continue;
                }
                AVBufferRef *probeCtx = nullptr;
                if (av_hwdevice_ctx_create(&probeCtx, candidate, nullptr, nullptr, 0) == 0) {
                    av_buffer_unref(&probeCtx);
                    type = candidate;
                    break;
                }
            }
            if (type == AV_HWDEVICE_TYPE_NONE) {
                AVHWDeviceType iter = AV_HWDEVICE_TYPE_NONE;
                while ((iter = av_hwdevice_iterate_types(iter)) != AV_HWDEVICE_TYPE_NONE) {
                    if (iter == AV_HWDEVICE_TYPE_DRM || iter == AV_HWDEVICE_TYPE_VAAPI) {
                        continue;
                    }
                    AVBufferRef *probeCtx = nullptr;
                    if (av_hwdevice_ctx_create(&probeCtx, iter, nullptr, nullptr, 0) == 0) {
                        av_buffer_unref(&probeCtx);
                        type = iter;
                        break;
                    }
                }
            }
#else
            type = av_hwdevice_iterate_types(AV_HWDEVICE_TYPE_NONE);
#endif
            return;
        }
        type = av_hwdevice_find_type_by_name(value.c_str());
        if (type == AV_HWDEVICE_TYPE_NONE) {
            logWarning() << "Device type \"" << value << "\" is not supported!";
        }
    });

    return type;
}

std::shared_ptr<QmlAVHWOutput> QmlAVOptions::hwOutput() const
{
    std::shared_ptr<QmlAVHWOutput> hwOutput;

    find("hwaccel_output", [&](std::string value) {
#if defined(__linux__) && !defined(__ANDROID__)
        if (value == "glx") {
            if (avHWDeviceType() != AV_HWDEVICE_TYPE_VAAPI ||
                QGuiApplication::platformName() != "xcb") {
                logWarning() << "The \"" << value << "\" output module does not match the selected hardware decoder or the \"xcb\" platform underlying Qt!";
                return;
            }

            hwOutput = std::make_shared<QmlAVHWOutput_VAAPI_GLX>();
            return;
        }
#endif

        logWarning() << "Output module \"" << value << "\" is not supported!";
    });

    return hwOutput;
}

const AVCodec *QmlAVOptions::avCodec(const AVCodecParameters *avCodecPar) const
{
    std::vector<std::string> opts;

    if (!avCodecPar) {
        return nullptr;
    }

    switch (avCodecPar->codec_type) {
    case AVMEDIA_TYPE_VIDEO:
        opts = {"vcodec", "codec:v", "c:v"};
        break;
    case AVMEDIA_TYPE_AUDIO:
        opts = {"acodec", "codec:a", "c:a"};
        break;
    default:
        return nullptr;
    }

    const AVCodec *codec = nullptr;
    bool forced = find(opts, [&](std::string value) {
        codec = avcodec_find_decoder_by_name(value.c_str());
        if (!codec) {
            logWarning() << "Could not find codec with name: " << QmlAV::Quote << value;
        }
    });

    if (!forced) {
        codec = avcodec_find_decoder(avCodecPar->codec_id);
        if (!codec) {
            logWarning() << "Unable find decoder";
        }
    }

    return codec;
}

uint32_t QmlAVOptions::demuxerTimeout() const
{
    uint32_t t = 30000000; // 30 sec. by default

    find("demuxer_timeout", [&](uint32_t value) {
        t = value;
    });

    return t;
}

bool QmlAVOptions::videoDisable() const
{
    bool disable = false;

    find("vn", [&](bool value) {
        disable = value;
    });

    return disable;
}

bool QmlAVOptions::audioDisable() const
{
    bool disable = false;

    find("an", [&](bool value) {
        disable = value;
    });

    return disable;
}

std::optional<bool> QmlAVOptions::realTime() const
{
    std::optional<bool> rt = std::nullopt;

    find("rt", [&](bool value) {
        rt = value;
    });

    return rt;
}

std::optional<AVRational> QmlAVOptions::aspectRatio() const
{
    std::optional<AVRational> ratio = std::nullopt;

    find("aspect", [&](std::string value) {
        AVRational q;
        if (av_parse_ratio_quiet(&q, value.c_str(), 255) < 0 || q.num <= 0 || q.den <= 0) {
            logWarning() << "Invalid aspect ratio: " << QmlAV::Quote << value;
            return;
        }

        ratio = q;
    });

    return ratio;
}

template<>
bool QmlAVOptions::sTo<bool>(std::string value) const
{
    if (value.empty()) {
        return true;
    }
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value == "true" || value == "1" || value == "yes" || value == "on";
}

template<>
uint32_t QmlAVOptions::sTo<uint32_t>(std::string value) const
{
    size_t start = 0;
    while (start < value.size() && std::isspace(static_cast<unsigned char>(value[start]))) {
        ++start;
    }
    if (start >= value.size() || value[start] == '-') {
        throw std::invalid_argument("negative or empty uint32_t");
    }
    size_t pos = 0;
    unsigned long parsed = std::stoul(value.substr(start), &pos);
    if (pos != value.size() - start || parsed > std::numeric_limits<uint32_t>::max()) {
        throw std::out_of_range("uint32_t out of range or trailing characters");
    }
    return static_cast<uint32_t>(parsed);
}

template<typename Callback>
int QmlAVOptions::find(std::string opt, Callback cb) const
{
    return find(std::initializer_list<std::string>{opt}, cb);
}

template<typename Callback>
int QmlAVOptions::find(std::vector<std::string> opts, Callback cb) const
{
    int count = 0;

    using Result = QmlAVUtils::InvokeResult<Callback>;
    using ValueType = std::tuple_element_t<0, QmlAVUtils::InvokeArgsTuple<Callback>>;

    for (const auto &opt : opts) {
        auto it = m_avOptions.constFind(QString::fromStdString(opt));
        if (it == m_avOptions.constEnd()) {
            continue;
        }
        ++count;

        try {
            auto typedValue = sTo<ValueType>(it.value().toString().toStdString());

            if constexpr (std::is_same_v<Result, QmlAVOptions::FindControl>) {
                if (cb(typedValue) == QmlAVOptions::MultiKey) {
                    continue;
                }
            } else {
                cb(typedValue);
            }
        } catch (...) {
            logWarning() << "Invalid value for -" << it.key() << " option";
        }

        break;
    }

    return count;
}
