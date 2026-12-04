#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

// Just enough MQTT 3.1.1 to talk to a Bambu printer over LAN: connect,
// subscribe, publish at QoS 0, and keep-alive. Qt ships no MQTT client in its
// base modules, and the printer needs nothing more than this.
namespace Mqtt {

enum Type : quint8 { Connack = 2, Publish = 3, Suback = 9, Pingresp = 13 };

struct Packet {
    quint8 header = 0; // Type in the high nibble, flags in the low one.
    QByteArray body;
    quint8 type() const { return header >> 4; }
};

QByteArray connect(const QString &clientId, const QString &user, const QString &password, quint16 keepAlive);
QByteArray subscribe(quint16 packetId, const QString &topic);
QByteArray publish(const QString &topic, const QByteArray &payload);
QByteArray ping();

// Removes every complete packet from the front of buffer, leaving a partial
// one for the next read. Sets malformed when the length can't be decoded.
QList<Packet> take(QByteArray &buffer, bool *malformed);

bool parsePublish(const Packet &packet, QString *topic, QByteArray *payload);

}
