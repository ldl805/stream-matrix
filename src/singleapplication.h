#ifndef SINGLEAPPLICATION_H
#define SINGLEAPPLICATION_H

#include <QLockFile>
#include <QCoreApplication>
#include <QStandardPaths>
#include <QCryptographicHash>
#if defined(Q_OS_UNIX)
#include <unistd.h>
#endif

class SingleApplication : public QObject
{
    Q_OBJECT

public:
    explicit SingleApplication(QObject *parent = nullptr)
        : QObject(parent),
          m_lockFile(getLockFilePath())
    {
        if (!m_lockFile.isLocked()) {
            m_lockFile.tryLock(100);
        }
    }

    Q_INVOKABLE bool isRunning() { return !m_lockFile.isLocked(); }

private:
    static QString getLockFilePath() {
        QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
        if (runtimeDir.isEmpty()) {
            runtimeDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
        }
#if defined(ORG_DOMAIN) && defined(APP_NAME)
        const QByteArray appId = QByteArrayLiteral(ORG_DOMAIN "/" APP_NAME);
#else
        const QByteArray appId = (QCoreApplication::organizationDomain() + QLatin1Char('/') +
                                  QCoreApplication::applicationName()).toUtf8();
#endif
#if defined(Q_OS_UNIX)
        const QByteArray userId = QByteArray::number(static_cast<qulonglong>(::getuid()));
#else
        QByteArray userId = qgetenv("USERNAME");
        if (userId.isEmpty()) {
            userId = qgetenv("USER");
        }
#endif
        const QString userKey = QString::fromLatin1(
            QCryptographicHash::hash(userId + ':' + appId, QCryptographicHash::Sha1).toHex());
        return runtimeDir + QStringLiteral("/streammatrix-") + userKey + QStringLiteral(".lock");
    }

    QLockFile m_lockFile;
};

#endif // SINGLEAPPLICATION_H
