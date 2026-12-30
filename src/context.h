#ifndef CONTEXT_H
#define CONTEXT_H

#include <QList>
#include <QPointer>

#include "config.h"

class QCommandLineOption;
class QCommandLineParser;

class Context : public QObject
{
    Q_OBJECT

    Q_PROPERTY(Config *config READ config CONSTANT)

public:
    explicit Context(QObject *parent = nullptr) : QObject(parent) { }
    ~Context() override = default;

    static void init();

    static Config *config() { return m_config.data(); }

private:
    static void parseCommandLineOptions(QCommandLineParser &parser,
                                        const QList<QCommandLineOption> &options);

private:
    inline static QPointer<Config> m_config;
};

#endif // CONTEXT_H
