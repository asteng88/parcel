#pragma once

#include <QList>
#include <QLocalServer>
#include <QObject>
#include <QString>

class QLocalSocket;

// Serves sudo passwords over a private 0600 Unix domain socket for the duration
// of a privileged package operation, so passwords are never placed on command
// lines, environment variables, or disk.
//
// Supports both static one-shot mode (start(password)) and interactive on-demand
// mode (startInteractive()), where each SUDO_ASKPASS invocation dynamically
// prompts the user (or consumes a password queued during a fingerprint check).
class AskpassServer : public QObject {
    Q_OBJECT

public:
    explicit AskpassServer(QObject *parent = nullptr);
    ~AskpassServer() override;

    bool start(const QString &password, QString *error = nullptr);
    bool startInteractive(QString *error = nullptr);
    void stop();

    // Interactive mode controls:
    // - submitPassword(): immediately replies to any waiting SUDO_ASKPASS client,
    //   or queues the password (one-shot) if sudo has not invoked SUDO_ASKPASS yet
    //   (e.g., while pam_fprintd is still waiting for a fingerprint touch).
    // - cancelPendingRequests(): wipes any queued password and disconnects waiting
    //   SUDO_ASKPASS clients so sudo aborts cleanly.
    // - clearQueuedPassword(): wipes an unused queued password (e.g., when
    //   fingerprint authentication succeeded instead).
    bool submitPassword(const QString &password);
    void cancelPendingRequests();
    void clearQueuedPassword();

    QString socketPath() const { return m_socketPath; }
    bool isActive() const { return m_server.isListening(); }
    bool isInteractive() const { return m_interactive; }
    bool hasPendingRequest() const { return !m_pendingClients.isEmpty(); }
    bool hasQueuedPassword() const { return !m_queuedPassword.isEmpty(); }

    // Invoked by main() when sudo executes Parcel as SUDO_ASKPASS.
    static int runAskpassClient(const QString &socketPath, const QString &prompt = {});

signals:
    void passwordRequested(const QString &prompt);
    void passwordDelivered();
    void pendingRequestsCleared();

private:
    bool listenOnNewSocket(QString *error);
    void handleConnection();
    void deliverPasswordToClient(QLocalSocket *client, const QByteArray &passwordBytes);
    void wipeByteArray(QByteArray &buf);

    QLocalServer m_server;
    QString m_socketPath;
    bool m_interactive = false;
    QByteArray m_password;
    QByteArray m_queuedPassword;
    QList<QLocalSocket *> m_pendingClients;
};
