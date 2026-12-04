#include <QDir>
#include <QFile>
#include <QJsonObject>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "mqtt.h"
#include "theme.h"
#include "translator.h"

class PlateTests : public QObject {
    Q_OBJECT

private slots:
    void mqttFramesPackets()
    {
        // CONNECT: 0x10, length, "MQTT", level 4, flags, keep-alive 60, then the strings.
        const QByteArray connect = Mqtt::connect("c", "bblp", "123", 60);
        QCOMPARE(connect.left(12), QByteArray::fromHex("10180004" "4d515454" "04c2003c"));
        QCOMPARE(connect.size(), 2 + 0x18);
        QCOMPARE(Mqtt::ping(), QByteArray::fromHex("c000"));

        // A payload over 127 bytes needs a two-byte length.
        const QByteArray big(300, 'x');
        QByteArray buffer = Mqtt::publish("t/r", big);
        QCOMPARE(buffer.mid(1, 2), QByteArray::fromHex("b102"));

        // Split across reads: nothing until the packet is whole.
        QByteArray partial = buffer.left(100);
        bool malformed = true;
        QVERIFY(Mqtt::take(partial, &malformed).isEmpty());
        QVERIFY(!malformed);
        QCOMPARE(partial.size(), 100);

        buffer += Mqtt::ping();
        const auto packets = Mqtt::take(buffer, &malformed);
        QCOMPARE(packets.size(), 2);
        QVERIFY(buffer.isEmpty());
        QString topic;
        QByteArray payload;
        QVERIFY(Mqtt::parsePublish(packets[0], &topic, &payload));
        QCOMPARE(topic, QString("t/r"));
        QCOMPARE(payload, big);
        QCOMPARE(packets[1].type(), quint8(Mqtt::Pingresp - 1)); // PINGREQ is 12.

        QByteArray bad = QByteArray::fromHex("30ffffffff01");
        Mqtt::take(bad, &malformed);
        QVERIFY(malformed);
    }

    void reportsMerge()
    {
        QJsonObject state = Backend::merge({}, R"({"print":{"gcode_state":"RUNNING","mc_percent":10,"nozzle_temper":220}})");
        state = Backend::merge(state, R"({"print":{"mc_percent":11}})");
        state = Backend::merge(state, R"({"info":{"command":"get_version"}})");
        state = Backend::merge(state, "not json");
        QCOMPARE(state.value("mc_percent").toInt(), 11);
        QCOMPARE(state.value("gcode_state").toString(), QString("RUNNING"));
        QCOMPARE(state.value("nozzle_temper").toInt(), 220);
        QCOMPARE(state.size(), 3);
    }

    void configIsRead()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("printer.env");
        QCOMPARE(Backend::readConfig(path).error, QString("missing"));

        write(path, "# comment\nPRINTER_HOST=10.0.0.5\nBAMBU_SERIAL=01P00A\nBAMBU_TOKEN=\"12=34\"\n");
        const auto config = Backend::readConfig(path);
        QVERIFY(config.error.isEmpty());
        QCOMPARE(config.host, QString("10.0.0.5"));
        QCOMPARE(config.serial, QString("01P00A"));
        QCOMPARE(config.accessCode, QString("12=34"));

        // A serial that would change the MQTT topic is refused.
        write(path, "PRINTER_HOST=h\nBAMBU_SERIAL=#\nBAMBU_TOKEN=1\n");
        QCOMPARE(Backend::readConfig(path).error, QString("incomplete"));
    }

    void missingConfigIsReported()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("none.env"));
        QCOMPARE(backend.connection(), QString("settings"));
        QCOMPARE(backend.message(), dir.filePath("none.env"));
    }

    void silentPrinterTimesOut()
    {
        // Accepts TCP but never speaks TLS, like a broker at its connection limit.
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 8883));
        QTemporaryDir dir;
        write(dir.filePath("printer.env"), "PRINTER_HOST=127.0.0.1\nBAMBU_SERIAL=01P00A\nBAMBU_TOKEN=1\n");
        Backend backend(dir.filePath("printer.env"));
        QCOMPARE(backend.connection(), QString("connecting"));
        QTRY_COMPARE_WITH_TIMEOUT(backend.connection(), QString("offline"), 12000);
        QCOMPARE(backend.message(), QString("the printer didn't answer"));
    }

    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
    }

    void themeReadsAccent()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        QFile colors(dir.path() + "/theme/colors.toml");
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write("accent = \"#112233\"\n");
        colors.close();

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
    }

    void themeFollowsHyprlandRounding()
    {
        QTemporaryDir dir;
        const QString response = dir.filePath("response.json"), command = dir.filePath("hyprctl");
        auto write = [](const QString &path, const QByteArray &data) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
        };
        QVERIFY(write(command, "#!/bin/sh\ncat '" + response.toUtf8() + "'\n"));
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(write(response, "{\"int\":0}"));

        Theme theme(dir.path(), nullptr, command);
        QCOMPARE(theme.radius(), 0);
        QVERIFY(write(response, "{\"int\":6}"));
        QTRY_COMPARE(theme.radius(), 6);
    }

    void translatorFallsBackToEnglish()
    {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "pt-BR\n");
        write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})");
        write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorPicksPluralForms()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "ru\n");
        write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"}})");
        write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        QCOMPARE(Translator::pluralCategory("ar", 11), QString("many"));
        QCOMPARE(Translator::pluralCategory("ja", 1), QString("other"));
    }

private:
    static void write(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
};

QTEST_MAIN(PlateTests)
#include "plate_tests.moc"
