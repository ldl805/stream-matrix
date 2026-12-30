#ifndef QMLAVOPTIONS_H
#define QMLAVOPTIONS_H

extern "C" {
#include <libavformat/avformat.h>
}

#include <memory>
#include <optional>

#include <QVariantMap>

#include "qmlavutils.h"

class QmlAVHWOutput;

// Unlike std::unique_ptr, Deleter in std::shared_ptr is not part of the type,
// so for convenience you have to use a wrapper.
class AVDictionaryPtr
{
public:
    void set(std::string key, std::string value) {
        av_dict_set(m_avDict.get(), key.c_str(), value.c_str(), AV_DICT_MULTIKEY);
    }

    std::optional<std::string> get(const std::string &key) const {
        const AVDictionaryEntry *entry = av_dict_get(*m_avDict.get(), key.c_str(), nullptr, AV_DICT_MATCH_CASE);
        if (entry && entry->value) {
            return std::string(entry->value);
        }
        return std::nullopt;
    }

    void remove(const std::string &key) {
        av_dict_set(m_avDict.get(), key.c_str(), nullptr, AV_DICT_MATCH_CASE);
    }

    void replace(const std::string &key, const std::string &value) {
        av_dict_set(m_avDict.get(), key.c_str(), value.c_str(), AV_DICT_MATCH_CASE);
    }

    operator AVDictionary *() { return *m_avDict.get(); }
    operator AVDictionary **() { return m_avDict.get(); }

    std::string toString() const {
        char *buf = nullptr;
        if (av_dict_get_string(*m_avDict.get(), &buf, '=', ',') < 0 || !buf) {
            av_freep(&buf);
            return {};
        }
        std::string str(buf);
        av_freep(&buf);
        return str;
    }

private:
    std::shared_ptr<AVDictionary *> m_avDict = std::shared_ptr<AVDictionary *>(new AVDictionary *{}, [](auto p) {
        av_dict_free(p);
        delete p;
    });
};

class QmlAVOptions
{
public:
    enum FindControl {
        SingleKey,
        MultiKey
    };

    QmlAVOptions() { }
    QmlAVOptions(const QVariantMap &avOptions);
    operator const QVariantMap&() const { return m_avOptions; }

    operator AVDictionaryPtr() const;

    LIBAVFORMAT_CONST AVInputFormat *avInputFormat() const;
    AVHWDeviceType avHWDeviceType() const;
    std::shared_ptr<QmlAVHWOutput> hwOutput() const;
    const AVCodec *avCodec(const AVCodecParameters *avCodecPar) const;
    uint32_t demuxerTimeout() const;
    bool videoDisable() const;
    bool audioDisable() const;
    std::optional<bool> realTime() const;
    std::optional<AVRational> aspectRatio() const;

protected:
    template<typename T> T sTo(std::string value) const { return value; }
    template<typename Callback> int find(std::string opt, Callback cb) const;
    template<typename Callback> int find(std::vector<std::string> opts, Callback cb) const;

private:
    QVariantMap m_avOptions;
};

#endif // QMLAVOPTIONS_H
