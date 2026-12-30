#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTranslator>
#include <QKeyEvent>
#include <QSocketNotifier>
#include <QTimer>
#include <csignal>
#include <cstring>
#if defined(Q_OS_UNIX)
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>
#elif defined(Q_OS_WIN)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdio>
#endif

#include "qmlavplayer.h"
#include "context.h"
#include "eventfilter.h"
#include "clipboard.h"
#include "singleapplication.h"
#include "viewportslayoutscollectionmodel.h"

#if defined(Q_OS_UNIX)
static int sigintFd[2] = {-1, -1};
static int sigtermFd[2] = {-1, -1};

static int createSignalSocketPair(int fds[2])
{
#if defined(SOCK_CLOEXEC) && defined(SOCK_NONBLOCK)
    return ::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, fds);
#else
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, fds) != 0) {
        return -1;
    }
    for (int i = 0; i < 2; ++i) {
        const int fdFlags = ::fcntl(fds[i], F_GETFD);
        if (fdFlags >= 0) {
            ::fcntl(fds[i], F_SETFD, fdFlags | FD_CLOEXEC);
        }
        const int flFlags = ::fcntl(fds[i], F_GETFL);
        if (flFlags >= 0) {
            ::fcntl(fds[i], F_SETFL, flFlags | O_NONBLOCK);
        }
    }
    return 0;
#endif
}

static void closeSignalSocketPair(int fds[2])
{
    for (int i = 0; i < 2; ++i) {
        if (fds[i] >= 0) {
            ::close(fds[i]);
            fds[i] = -1;
        }
    }
}

static void posixSignalHandler(int sig)
{
    char a = 1;
    if (sig == SIGINT && sigintFd[0] >= 0) {
        [[maybe_unused]] auto res = ::write(sigintFd[0], &a, sizeof(a));
    } else if (sig == SIGTERM && sigtermFd[0] >= 0) {
        [[maybe_unused]] auto res = ::write(sigtermFd[0], &a, sizeof(a));
    }
}
#elif defined(Q_OS_WIN)
static BOOL WINAPI consoleCtrlHandler(DWORD ctrlType)
{
    switch (ctrlType) {
    case CTRL_C_EVENT:
    case CTRL_BREAK_EVENT:
    case CTRL_CLOSE_EVENT:
    case CTRL_LOGOFF_EVENT:
    case CTRL_SHUTDOWN_EVENT:
        qInfo() << "Console control event received (" << ctrlType << "), shutting down StreamMatrix...";
        if (auto *app = QCoreApplication::instance()) {
            QMetaObject::invokeMethod(app, &QCoreApplication::quit, Qt::QueuedConnection);
        }
        return TRUE;
    default:
        return FALSE;
    }
}

static void winSignalHandler([[maybe_unused]] int sig)
{
    if (auto *app = QCoreApplication::instance()) {
        QMetaObject::invokeMethod(app, &QCoreApplication::quit, Qt::QueuedConnection);
    }
}
#endif

class QuitShortcutFilter : public QObject
{
public:
    explicit QuitShortcutFilter(QObject *parent = nullptr) : QObject(parent) {}

protected:
    static bool isTextInputFocused()
    {
        QObject *focus = QGuiApplication::focusObject();
        if (!focus) {
            return false;
        }
        const char *className = focus->metaObject()->className();
        return focus->inherits("QQuickTextInput") ||
               focus->inherits("QQuickTextEdit") ||
               (className && (std::strstr(className, "TextInput") ||
                              std::strstr(className, "TextEdit") ||
                              std::strstr(className, "TextField")));
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::KeyPress || event->type() == QEvent::ShortcutOverride) {
            auto *keyEvent = static_cast<QKeyEvent *>(event);
            const int key = keyEvent->key();
            const Qt::KeyboardModifiers cleanMods = keyEvent->modifiers() &
                (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier | Qt::MetaModifier);

            bool isQuit = false;

            // Global quit shortcuts: Ctrl+Q (with or without Shift) and Alt+F4
            if ((cleanMods == Qt::ControlModifier || cleanMods == (Qt::ControlModifier | Qt::ShiftModifier)) &&
                key == Qt::Key_Q) {
                isQuit = true;
            } else if (cleanMods == Qt::AltModifier && key == Qt::Key_F4) {
                isQuit = true;
            }
            // Ctrl+W, 'q', or 'Q' only when focus is NOT inside a text input field
            else if (cleanMods == Qt::ControlModifier && key == Qt::Key_W && !isTextInputFocused()) {
                isQuit = true;
            } else if ((cleanMods == Qt::NoModifier || cleanMods == Qt::ShiftModifier) &&
                       key == Qt::Key_Q && !isTextInputFocused()) {
                isQuit = true;
            }

            if (isQuit) {
                event->accept();
                if (event->type() == QEvent::KeyPress && !m_quitRequested) {
                    m_quitRequested = true;
                    qInfo() << "Quit hotkey pressed (" << key << "), shutting down StreamMatrix...";
                    QGuiApplication::quit();
                }
                return true;
            }
        }
        return QObject::eventFilter(watched, event);
    }

private:
    bool m_quitRequested = false;
};

void registerQmlTypes()
{
    // StreamMatrix Namespaces
    qmlRegisterSingletonType<Context>("StreamMatrix.Core", 1, 0, "Context",
                                      []([[maybe_unused]] QQmlEngine *engine,
                                         [[maybe_unused]] QJSEngine *scriptEngine) -> QObject * {
        return new Context();
    });
    qmlRegisterSingletonType<Clipboard>("StreamMatrix.Utils", 1, 0, "Clipboard",
                                        []([[maybe_unused]] QQmlEngine *engine,
                                           [[maybe_unused]] QJSEngine *scriptEngine) -> QObject * {
        return new Clipboard();
    });
    qmlRegisterSingletonType<SingleApplication>("StreamMatrix.Utils", 1, 0, "SingleApplication",
                                                []([[maybe_unused]] QQmlEngine *engine,
                                                   [[maybe_unused]] QJSEngine *scriptEngine) -> QObject * {
        return new SingleApplication();
    });

    qmlRegisterType<QmlAVPlayer>("StreamMatrix.Multimedia", 1, 0, "QmlAVPlayer");
    qmlRegisterType<ViewportsLayoutItem>("StreamMatrix.Models", 1, 0, "ViewportsLayoutItem");
    qmlRegisterType<ViewportsLayoutModel>("StreamMatrix.Models", 1, 0, "ViewportsLayoutModel");
    qmlRegisterType<ViewportsLayoutsCollectionModel>("StreamMatrix.Models", 1, 0, "ViewportsLayoutsCollectionModel");
    qmlRegisterType<EventFilter>("StreamMatrix.Utils", 1, 0, "EventFilter");
}

int main(int argc, char *argv[])
{
#if defined(Q_OS_WIN)
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    HANDLE hErr = GetStdHandle(STD_ERROR_HANDLE);
    if ((!hOut || hOut == INVALID_HANDLE_VALUE) && (!hErr || hErr == INVALID_HANDLE_VALUE)) {
        if (AttachConsole(ATTACH_PARENT_PROCESS)) {
            FILE *fp = nullptr;
            freopen_s(&fp, "CONOUT$", "w", stdout);
            freopen_s(&fp, "CONOUT$", "w", stderr);
        }
    }
#endif

    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);

#if defined(APP_NAME)
    QCoreApplication::setApplicationName(QLatin1String(APP_NAME));
#endif
#if defined(APP_VERSION)
    QCoreApplication::setApplicationVersion(QLatin1String(APP_VERSION));
#endif
#if defined(ORG_NAME)
    QCoreApplication::setOrganizationName(QLatin1String(ORG_NAME));
#endif
#if defined(ORG_DOMAIN)
    QCoreApplication::setOrganizationDomain(QLatin1String(ORG_DOMAIN));
#endif

    qInfo() << "StreamMatrix version:" << APP_VERSION;

    registerQmlTypes();

    QGuiApplication app(argc, argv);

    QuitShortcutFilter quitFilter;
    app.installEventFilter(&quitFilter);

#if defined(Q_OS_UNIX)
    const bool signalSocketsReady = (createSignalSocketPair(sigintFd) == 0 &&
                                     createSignalSocketPair(sigtermFd) == 0);
    if (signalSocketsReady) {
        auto *snInt = new QSocketNotifier(sigintFd[1], QSocketNotifier::Read, &app);
        QObject::connect(snInt, &QSocketNotifier::activated, &app, [snInt]() {
            snInt->setEnabled(false);
            char a;
            [[maybe_unused]] auto res = ::read(sigintFd[1], &a, sizeof(a));
            qInfo() << "SIGINT received, shutting down StreamMatrix...";
            QGuiApplication::quit();
        });
        auto *snTerm = new QSocketNotifier(sigtermFd[1], QSocketNotifier::Read, &app);
        QObject::connect(snTerm, &QSocketNotifier::activated, &app, [snTerm]() {
            snTerm->setEnabled(false);
            char a;
            [[maybe_unused]] auto res = ::read(sigtermFd[1], &a, sizeof(a));
            qInfo() << "SIGTERM received, shutting down StreamMatrix...";
            QGuiApplication::quit();
        });

        struct sigaction sa = {};
        sa.sa_handler = posixSignalHandler;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = SA_RESTART;
        sigaction(SIGINT, &sa, nullptr);
        sigaction(SIGTERM, &sa, nullptr);
    } else {
        closeSignalSocketPair(sigintFd);
        closeSignalSocketPair(sigtermFd);
    }
#elif defined(Q_OS_WIN)
    SetConsoleCtrlHandler(consoleCtrlHandler, TRUE);
    std::signal(SIGINT, winSignalHandler);
    std::signal(SIGTERM, winSignalHandler);
#endif

    QQmlApplicationEngine engine;
    QTranslator translator;
    const QString locale = QLocale::system().name();
    if (translator.load(QLatin1String("stream-matrix_") + locale, QLatin1String(":/translations/"))) {
        app.installTranslator(&translator);
    }
    QIcon appIcon(QLatin1String(":/images/stream-matrix.svg"));
    if (appIcon.isNull() || appIcon.availableSizes().isEmpty()) {
        appIcon = QIcon(QLatin1String(":/images/stream-matrix.ico"));
    }
    app.setWindowIcon(appIcon);

    Context::init();

    engine.addImportPath(":/src/imports");
    const QUrl url(QStringLiteral("qrc:/src/RootWindow.qml"));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, &app, [url](QObject *obj, const QUrl &objUrl) {
        if (!obj && url == objUrl)
            QCoreApplication::exit(-1);
    }, Qt::QueuedConnection);
    QObject::connect(&engine, &QQmlApplicationEngine::quit, &app, &QGuiApplication::quit);
    engine.load(url);

#ifdef QT_DEBUG
    if (qEnvironmentVariableIsSet("STREAM_MATRIX_TEST_KEY_QUIT")) {
        QTimer::singleShot(1500, &app, [&app]() {
            qInfo() << "Simulating Ctrl+Q KeyPress event for test...";
            QKeyEvent keyEvent(QEvent::KeyPress, Qt::Key_Q, Qt::ControlModifier, QStringLiteral("q"));
            QCoreApplication::sendEvent(&app, &keyEvent);
        });
    }
#endif

    const int exitCode = app.exec();

#if defined(Q_OS_UNIX)
    if (signalSocketsReady) {
        struct sigaction dfl = {};
        dfl.sa_handler = SIG_DFL;
        sigemptyset(&dfl.sa_mask);
        sigaction(SIGINT, &dfl, nullptr);
        sigaction(SIGTERM, &dfl, nullptr);
    }
    closeSignalSocketPair(sigintFd);
    closeSignalSocketPair(sigtermFd);
#elif defined(Q_OS_WIN)
    std::signal(SIGINT, SIG_DFL);
    std::signal(SIGTERM, SIG_DFL);
    SetConsoleCtrlHandler(consoleCtrlHandler, FALSE);
#endif

    return exitCode;
}
