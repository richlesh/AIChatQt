#include "aichat/EmojiReplacer.h"
#include <QtTest>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using aichat::EmojiReplacer;

class EmojiReplacerTest : public QObject {
    Q_OBJECT
private:
    static QJsonObject load()
    {
        QFile f(QFINDTESTDATA("data/text/emoji_cases.json"));
        if (!f.open(QIODevice::ReadOnly)) return {};
        return QJsonDocument::fromJson(f.readAll()).object();
    }

private slots:
    void golden()
    {
        const QJsonObject root = load();
        const QJsonArray cases = root["cases"].toArray();
        QVERIFY2(cases.size() >= 200, "fixture missing or too small");
        for (const QJsonValue &v : cases) {
            const QJsonObject c = v.toObject();
            const QString got = EmojiReplacer::replaceEmoji(c["input"].toString());
            QVERIFY2(got == c["output"].toString(),
                     qPrintable("input [" + c["input"].toString() + "]\n got  " + got + "\n want " + c["output"].toString()));
        }
    }

    void cssAndScript()
    {
        const QJsonObject root = load();
        QCOMPARE(EmojiReplacer::emojiCss(), root["css"].toString());
        QCOMPARE(EmojiReplacer::emojiFallbackScript(), root["script"].toString());
    }
};

QTEST_APPLESS_MAIN(EmojiReplacerTest)
#include "test_emojireplacer.moc"
