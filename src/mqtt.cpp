#include "mqtt.h"

namespace {

QByteArray frame(quint8 header, const QByteArray &body) {
    QByteArray out(1, char(header));
    int length = body.size();
    do {
        quint8 digit = length % 128;
        length /= 128;
        if (length)
            digit |= 0x80;
        out.append(char(digit));
    } while (length);
    return out + body;
}

QByteArray string(const QString &text) {
    const QByteArray utf8 = text.toUtf8();
    return QByteArray(1, char(utf8.size() >> 8)) + char(utf8.size() & 0xff) + utf8;
}

quint16 word(const QByteArray &data, int at) {
    return (quint8(data[at]) << 8) | quint8(data[at + 1]);
}

}

namespace Mqtt {

QByteArray connect(const QString &clientId, const QString &user, const QString &password, quint16 keepAlive) {
    QByteArray body = string("MQTT");
    body.append(char(4));    // Protocol level 3.1.1.
    body.append(char(0xC2)); // Username, password, clean session.
    body.append(char(keepAlive >> 8)).append(char(keepAlive & 0xff));
    body += string(clientId) + string(user) + string(password);
    return frame(0x10, body);
}

QByteArray subscribe(quint16 packetId, const QString &topic) {
    QByteArray body(1, char(packetId >> 8));
    body.append(char(packetId & 0xff));
    body += string(topic);
    body.append(char(0)); // QoS 0.
    return frame(0x82, body);
}

QByteArray publish(const QString &topic, const QByteArray &payload) {
    return frame(0x30, string(topic) + payload);
}

QByteArray ping() {
    return frame(0xC0, {});
}

QList<Packet> take(QByteArray &buffer, bool *malformed) {
    QList<Packet> packets;
    *malformed = false;
    while (buffer.size() >= 2) {
        int length = 0, multiplier = 1, at = 1;
        bool complete = false;
        while (at < buffer.size() && at <= 4) {
            const quint8 digit = buffer[at++];
            length += (digit & 0x7f) * multiplier;
            multiplier *= 128;
            if (!(digit & 0x80)) {
                complete = true;
                break;
            }
        }
        if (!complete) {
            *malformed = at > 4; // A fifth length byte is never valid.
            break;
        }
        if (buffer.size() < at + length)
            break;
        packets.append({quint8(buffer[0]), buffer.mid(at, length)});
        buffer.remove(0, at + length);
    }
    return packets;
}

bool parsePublish(const Packet &packet, QString *topic, QByteArray *payload) {
    if (packet.type() != Publish || packet.body.size() < 2)
        return false;
    const int topicLength = word(packet.body, 0);
    // QoS 1 and 2 carry a packet id between the topic and the payload.
    const int start = 2 + topicLength + ((packet.header & 0x06) ? 2 : 0);
    if (start > packet.body.size())
        return false;
    *topic = QString::fromUtf8(packet.body.mid(2, topicLength));
    *payload = packet.body.mid(start);
    return true;
}

}
