#include <algorithm>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDebug>
#include <QQmlEngine>
#include "context.h"

void Context::init()
{
    QCommandLineOption configOption({{"c", "config"}, tr("Path to the config file."), "config"});
    QCommandLineOption presetOption({{"p", "preset"}, tr("Index of the current preset."), "preset"});
    QCommandLineOption fullScreenOption({{"f", "full-screen"}, tr("Force full-screen mode.")});
    QCommandLineOption kioskModeOption({{"k", "kiosk"}, tr("Kiosk mode functionality.")});
    QCommandLineOption logOption({{"l", "log"}, tr("Log level [%1...%2].").arg(Config::LogBeginRange).arg(Config::LogEndRange), "level"});

    QCommandLineParser parser;
    parseCommandLineOptions(parser,
                            {configOption,
                             presetOption,
                             fullScreenOption,
                             kioskModeOption,
                             logOption});

    if (m_config) {
        delete m_config.data();
    }
    QCoreApplication *app = QCoreApplication::instance();
    if (parser.isSet(configOption)) {
        m_config = new Config(parser.value(configOption), app);
    } else {
        m_config = new Config(app);
    }
    QQmlEngine::setObjectOwnership(m_config.data(), QQmlEngine::CppOwnership);
    if (parser.isSet(presetOption)) {
        bool ok = false;
        const int presetIndex = parser.value(presetOption).toInt(&ok);
        if (ok) {
            m_config->setCurrentIndex(presetIndex);
        } else {
            qWarning() << "Invalid preset index:" << parser.value(presetOption);
        }
    }
    m_config->setFullScreen(parser.isSet(fullScreenOption));
    m_config->setKioskMode(parser.isSet(kioskModeOption));
    if (parser.isSet(logOption)) {
        bool ok = false;
        const int parsedLevel = parser.value(logOption).toInt(&ok);
        if (ok) {
            const auto level = std::clamp(parsedLevel,
                                          static_cast<int>(Config::LogBeginRange),
                                          static_cast<int>(Config::LogEndRange));
            m_config->setLogLevel(static_cast<Config::LogLevel>(level));
        } else {
            qWarning() << "Invalid log level:" << parser.value(logOption);
        }
    }
}

void Context::parseCommandLineOptions(QCommandLineParser &parser,
                                      const QList<QCommandLineOption> &options)
{
    parser.setApplicationDescription(tr("StreamMatrix - high performance viewer and monitor for video streams."));
    parser.addHelpOption();
    parser.addVersionOption();

    parser.addOptions(options);

    QCoreApplication *app = QCoreApplication::instance();
    if (app) {
        parser.process(*app);
    }
}
