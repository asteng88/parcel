#include "askpass.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QLocalSocket>
#include <QPointer>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTimer>
#include <cstdio>
#include <utility>

AskpassServer::AskpassServer(QObject *parent) : QObject(parent) {
    connect(&m_server, &QLocalServer::newConnection, this, &AskpassServer::handleConnection);
}

AskpassServer::~AskpassServer() {
    stop();
}

void AskpassServer::wipeByteArray(QByteArray &buf) {
    if (!buf.isEmpty()) {
        buf.fill('\0');
        buf.clear();
    }
}

bool AskpassServer::listenOnNewSocket(QString *error) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (dir.isEmpty() || !QDir(dir).exists())
        dir = QDir::tempPath();

    const quint64 token = QRandomGenerator::global()->generate64();
    m_socketPath = QString("%1/parcel-askpass-%2-%3.sock")
                       .arg(dir)
                       .arg(QCoreApplication::applicationPid())
                       .arg(token, 16, 16, QLatin1Char('0'));

    QLocalServer::removeServer(m_socketPath);
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    if (!m_server.listen(m_socketPath)) {
        if (error)
            *error = m_server.errorString();
        m_socketPath.clear();
        return false;
    }

    QFile::setPermissions(m_socketPath, QFile::ReadOwner | QFile::WriteOwner);
    return true;
}

bool AskpassServer::start(const QString &password, QString *error) {
    stop();
    if (!listenOnNewSocket(error))
        return false;
    m_interactive = false;
    m_password = password.toUtf8();
    return true;
}

bool AskpassServer::startInteractive(QString *error) {
    stop();
    if (!listenOnNewSocket(error))
        return false;
    m_interactive = true;
    return true;
}

void AskpassServer::stop() {
    cancelPendingRequests();
    if (m_server.isListening())
        m_server.close();
    if (!m_socketPath.isEmpty()) {
        QLocalServer::removeServer(m_socketPath);
        QFile::remove(m_socketPath);
        m_socketPath.clear();
    }
    m_interactive = false;
    wipeByteArray(m_password);
    wipeByteArray(m_queuedPassword);
}

void AskpassServer::deliverPasswordToClient(QLocalSocket *client, const QByteArray &passwordBytes) {
    if (!client)
        return;
    client->write(passwordBytes);
    client->write("\n");
    client->flush();
    client->disconnectFromServer();
    connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
    if (client->state() == QLocalSocket::UnconnectedState)
        client->deleteLater();
}

bool AskpassServer::submitPassword(const QString &password) {
    if (!m_server.isListening() || !m_interactive)
        return false;

    QByteArray pw = password.toUtf8();
    if (!m_pendingClients.isEmpty()) {
        const QList<QLocalSocket *> clients = std::exchange(m_pendingClients, {});
        for (QLocalSocket *client : clients) {
            if (!client)
                continue;
            client->disconnect(this);
            deliverPasswordToClient(client, pw);
        }
        wipeByteArray(pw);
        wipeByteArray(m_queuedPassword);
        emit passwordDelivered();
        return true;
    }

    // No SUDO_ASKPASS client is connected yet (e.g., PAM is still waiting on
    // pam_fprintd before falling through to pam_unix). Queue it one-shot so
    // the upcoming SUDO_ASKPASS invocation gets it immediately.
    wipeByteArray(m_queuedPassword);
    m_queuedPassword = pw;
    wipeByteArray(pw);
    return false;
}

void AskpassServer::cancelPendingRequests() {
    wipeByteArray(m_queuedPassword);
    if (m_pendingClients.isEmpty())
        return;
    const QList<QLocalSocket *> clients = std::exchange(m_pendingClients, {});
    for (QLocalSocket *client : clients) {
        if (!client)
            continue;
        client->disconnect(this);
        client->abort();
        client->deleteLater();
    }
    emit pendingRequestsCleared();
}

void AskpassServer::clearQueuedPassword() {
    wipeByteArray(m_queuedPassword);
}

void AskpassServer::handleConnection() {
    while (QLocalSocket *client = m_server.nextPendingConnection()) {
        if (!m_interactive) {
            deliverPasswordToClient(client, m_password);
            continue;
        }

        // If a password was already queued while PAM was finishing fingerprint
        // verification, deliver it immediately and wipe it (one-shot).
        if (!m_queuedPassword.isEmpty()) {
            QByteArray pw = m_queuedPassword;
            wipeByteArray(m_queuedPassword);
            deliverPasswordToClient(client, pw);
            wipeByteArray(pw);
            emit passwordDelivered();
            continue;
        }

        m_pendingClients.append(client);
        QPointer<QLocalSocket> guardedClient(client);
        client->setProperty("parcelPromptEmitted", false);

        auto emitPromptOnce = [this, guardedClient](const QString &prompt) {
            if (!guardedClient || !m_pendingClients.contains(guardedClient))
                return;
            if (guardedClient->property("parcelPromptEmitted").toBool())
                return;
            guardedClient->setProperty("parcelPromptEmitted", true);
            emit passwordRequested(prompt.trimmed());
        };

        connect(client, &QLocalSocket::readyRead, this, [guardedClient, emitPromptOnce]() {
            if (!guardedClient || guardedClient->property("parcelPromptEmitted").toBool())
                return;
            if (guardedClient->canReadLine()) {
                const QString prompt = QString::fromUtf8(guardedClient->readLine()).trimmed();
                emitPromptOnce(prompt);
            }
        });

        connect(client, &QLocalSocket::disconnected, this, [this, guardedClient]() {
            if (!guardedClient)
                return;
            const bool removed = m_pendingClients.removeOne(guardedClient);
            guardedClient->deleteLater();
            if (removed && m_pendingClients.isEmpty())
                emit pendingRequestsCleared();
        });

        // Fallback if an askpass client connects without sending a header line.
        QTimer::singleShot(100, this, [guardedClient, emitPromptOnce]() {
            if (!guardedClient || guardedClient->property("parcelPromptEmitted").toBool())
                return;
            const QString prompt = QString::fromUtf8(guardedClient->readAll()).trimmed();
            emitPromptOnce(prompt);
        });
    }
}

int AskpassServer::runAskpassClient(const QString &socketPath, const QString &prompt) {
    QLocalSocket socket;
    socket.connectToServer(socketPath, QIODevice::ReadWrite);
    if (!socket.waitForConnected(2000))
        return 1;

    // Always send a single-line header (prompt or blank) so interactive mode
    // receives readyRead immediately without waiting for the fallback timer.
    QByteArray header = prompt.toUtf8();
    header.replace('\r', ' ');
    header.replace('\n', ' ');
    header.append('\n');
    socket.write(header);
    socket.flush();

    // Wait until the parent Parcel instance delivers a password or closes the
    // socket (on cancellation or shutdown).
    while (socket.state() == QLocalSocket::ConnectedState && socket.bytesAvailable() == 0) {
        if (socket.waitForReadyRead(1000))
            break;
    }

    QByteArray line = socket.readAll();
    if (line.isEmpty())
        return 1;
    if (!line.endsWith('\n'))
        line.append('\n');
    std::fwrite(line.constData(), 1, static_cast<size_t>(line.size()), stdout);
    std::fflush(stdout);
    line.fill('\0');
    return 0;
}
