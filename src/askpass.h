#pragma once

#include <QLocalServer>
#include <QObject>
#include <QString>

// Serves a user-entered sudo password over a private 0600 Unix domain socket
// for the duration of a single privileged package operation, so passwords are
// never placed on command lines, environment variables, or disk.
class AskpassServer : public QObject {
    Q_OBJECT

public:
    explicit AskpassServer(QObject *parent = nullptr);
    ~AskpassServer() override;

    bool start(const QString &password, QString *error = nullptr);
    void stop();
    QString socketPath() const { return m_socketPath; }
    bool isActive() const { return m_server.isListening(); }

    // Invoked by main() when sudo executes Parcel as SUDO_ASKPASS.
    static int runAskpassClient(const QString &socketPath);

private:
    void handleConnection();

    QLocalServer m_server;
    QString m_socketPath;
    QByteArray m_password;
};
