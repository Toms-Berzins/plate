#include "backend.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSignalBlocker>

#include "mqtt.h"

namespace {
constexpr quint16 KeepAlive = 60;
}

Backend::Backend(const QString &configPath, QObject *parent)
    : QObject(parent),
      m_configPath(configPath.isEmpty() ? QDir::homePath() + "/.config/plate/printer.env" : configPath) {
    // The printer's certificate is signed by Bambu's private CA for its serial,
    // not for the IP we dial, so standard verification always fails on LAN.
    // shortcut: trusts any certificate on the LAN; pin Bambu's CA if the
    // printer is ever reached over an untrusted network.
    connect(&m_socket, &QSslSocket::sslErrors, this, [this] { m_socket.ignoreSslErrors(); });
    connect(&m_socket, &QSslSocket::encrypted, this, [this] {
        const QString client = QString("plate-%1").arg(QRandomGenerator::global()->generate(), 8, 16, QChar('0'));
        m_socket.write(Mqtt::connect(client, "bblp", m_config.accessCode, KeepAlive));
    });
    connect(&m_socket, &QSslSocket::readyRead, this, &Backend::onReadyRead);
    connect(&m_socket, &QSslSocket::errorOccurred, this, [this] { retryLater(m_socket.errorString()); });
    connect(&m_socket, &QSslSocket::disconnected, this, [this] { retryLater(tr("the connection closed")); });

    // A printer that loses power never closes the socket, so silence past the
    // keep-alive counts as a drop.
    m_ping.setInterval(KeepAlive * 1000 / 2);
    connect(&m_ping, &QTimer::timeout, this, [this] {
        if (m_lastSeen.elapsed() > KeepAlive * 1500) {
            retryLater(tr("the printer stopped answering"));
            m_socket.abort();
            return;
        }
        m_socket.write(Mqtt::ping());
    });
    m_retry.setSingleShot(true);
    m_retry.setInterval(5000);

    // A broker at its connection limit can accept TLS and then never answer,
    // which would otherwise leave the app connecting forever.
    m_handshake.setSingleShot(true);
    m_handshake.setInterval(10000);
    connect(&m_handshake, &QTimer::timeout, this, [this] {
        retryLater(tr("the printer didn't answer"));
        m_socket.abort();
    });
    connect(&m_retry, &QTimer::timeout, this, &Backend::connectToPrinter);

    connectToPrinter();
}

Backend::Config Backend::readConfig(const QString &path) {
    Config config;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        config.error = "missing";
        return config;
    }
    // KEY=VALUE lines, the same keys as the Bambu MCP server's .env.
    for (const QString &line : QString::fromUtf8(file.readAll()).split('\n')) {
        const QString key = line.section('=', 0, 0).trimmed();
        QString value = line.section('=', 1).trimmed();
        if (value.size() >= 2 && (value.startsWith('"') || value.startsWith('\'')) && value.endsWith(value[0]))
            value = value.mid(1, value.size() - 2);
        if (key == "PRINTER_HOST") config.host = value;
        else if (key == "BAMBU_SERIAL") config.serial = value;
        else if (key == "BAMBU_TOKEN") config.accessCode = value;
    }
    // The serial becomes part of the MQTT topic, where / + # would change its meaning.
    static const QRegularExpression serial("^[A-Za-z0-9]+$");
    if (config.host.isEmpty() || config.accessCode.isEmpty() || !serial.match(config.serial).hasMatch())
        config.error = "incomplete";
    return config;
}

QJsonObject Backend::merge(QJsonObject state, const QByteArray &report) {
    const QJsonObject print = QJsonDocument::fromJson(report).object().value("print").toObject();
    for (auto it = print.begin(); it != print.end(); ++it)
        state.insert(it.key(), it.value());
    return state;
}

void Backend::refresh() {
    if (m_connection == "online")
        m_socket.write(Mqtt::publish(QString("device/%1/request").arg(m_config.serial),
                                     R"({"pushing":{"sequence_id":"0","command":"pushall"}})"));
    else
        connectToPrinter();
}

void Backend::connectToPrinter() {
    {
        // A deliberate reconnect isn't a drop, so its disconnect isn't reported.
        const QSignalBlocker quiet(&m_socket);
        m_socket.abort();
    }
    m_retry.stop();
    m_ping.stop();
    m_buffer.clear();
    const QString previousHost = m_config.host;
    m_config = readConfig(m_configPath);
    if (!m_config.error.isEmpty()) {
        setConnection("settings", m_configPath);
        return;
    }
    setConnection("connecting");
    // host shares the connection signal, which stays quiet when only the host changed.
    if (m_config.host != previousHost)
        emit connectionChanged();
    m_handshake.start();
    m_socket.connectToHostEncrypted(m_config.host, 8883);
}

void Backend::retryLater(const QString &message) {
    // errorOccurred and disconnected both arrive for one drop; report the first.
    if (m_connection == "settings" || m_retry.isActive())
        return;
    m_ping.stop();
    m_handshake.stop();
    if (m_connection != "offline" || m_message.isEmpty())
        setConnection("offline", message);
    m_retry.start();
}

void Backend::setConnection(const QString &connection, const QString &message) {
    if (connection == m_connection && message == m_message)
        return;
    m_connection = connection;
    m_message = message;
    emit connectionChanged();
}

void Backend::onReadyRead() {
    m_lastSeen.start();
    m_buffer += m_socket.readAll();
    bool malformed = false;
    const auto packets = Mqtt::take(m_buffer, &malformed);
    for (const auto &packet : packets) {
        if (packet.type() == Mqtt::Connack) {
            if (packet.body.size() < 2 || packet.body[1] != 0) {
                retryLater(tr("the printer refused the access code"));
                m_socket.abort();
                return;
            }
            m_handshake.stop();
            setConnection("online");
            m_ping.start();
            m_socket.write(Mqtt::subscribe(1, QString("device/%1/report").arg(m_config.serial)));
            refresh();
        } else if (packet.type() == Mqtt::Publish) {
            QString topic;
            QByteArray payload;
            if (Mqtt::parsePublish(packet, &topic, &payload)) {
                const QJsonObject merged = merge(m_state, payload);
                if (merged != m_state) {
                    m_state = merged;
                    emit printerChanged();
                }
            }
        }
    }
    if (malformed) {
        retryLater(tr("the printer sent data Plate can't read"));
        m_socket.abort();
    }
}
