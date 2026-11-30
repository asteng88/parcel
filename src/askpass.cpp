#include "askpass.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QLocalSocket>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <cstdio>

AskpassServer::AskpassServer(QObject *parent) : QObject(parent) {
    connect(&m_server, &QLocalServer::newConnection, this, &AskpassServer::handleConnection);
}

AskpassServer::~AskpassServer() {
    stop();
}

bool AskpassServer::start(const QString &password, QString *error) {
    stop();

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
    m_password = password.toUtf8();
    return true;
}

void AskpassServer::stop() {
    if (m_server.isListening())
        m_server.close();
    if (!m_socketPath.isEmpty()) {
        QLocalServer::removeServer(m_socketPath);
        QFile::remove(m_socketPath);
        m_socketPath.clear();
    }
    if (!m_password.isEmpty()) {
        m_password.fill('\0');
        m_password.clear();
    }
}

void AskpassServer::handleConnection() {
    while (QLocalSocket *client = m_server.nextPendingConnection()) {
        client->write(m_password);
        client->write("\n");
        client->flush();
        client->disconnectFromServer();
        connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
    }
}

int AskpassServer::runAskpassClient(const QString &socketPath) {
    QLocalSocket socket;
    socket.connectToServer(socketPath, QIODevice::ReadOnly);
    if (!socket.waitForConnected(2000))
        return 1;
    if (!socket.waitForReadyRead(2000))
        return 1;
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
