#pragma once

#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QSslSocket>
#include <QTimer>
#include <QVariantMap>

// Watches one Bambu printer over its LAN MQTT broker and keeps the latest
// "print" report, which QML reads field by field (mc_percent, nozzle_temper…).
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString connection READ connection NOTIFY connectionChanged)
    Q_PROPERTY(QString message READ message NOTIFY connectionChanged)
    Q_PROPERTY(QString host READ host NOTIFY connectionChanged)
    Q_PROPERTY(QVariantMap printer READ printer NOTIFY printerChanged)

public:
    struct Config {
        QString host, serial, accessCode, error;
    };

    explicit Backend(const QString &configPath = {}, QObject *parent = nullptr);

    // "settings", "connecting", "online", or "offline".
    QString connection() const { return m_connection; }
    QString message() const { return m_message; }
    QString host() const { return m_config.host; }
    QVariantMap printer() const { return m_state.toVariantMap(); }

    // Asks for a full report, or reconnects (rereading the settings) when offline.
    Q_INVOKABLE void refresh();

    static Config readConfig(const QString &path);
    // P1-series printers send only what changed, so reports are merged.
    static QJsonObject merge(QJsonObject state, const QByteArray &report);

signals:
    void connectionChanged();
    void printerChanged();

private:
    void connectToPrinter();
    void setConnection(const QString &connection, const QString &message = {});
    void onReadyRead();
    void retryLater(const QString &message);

    QString m_configPath;
    Config m_config;
    QString m_connection = "connecting";
    QString m_message;
    QJsonObject m_state;
    QSslSocket m_socket;
    QByteArray m_buffer;
    QTimer m_ping, m_retry, m_handshake;
    QElapsedTimer m_lastSeen;
};
