#include "aichat/ConfigPaths.h"
#include "aichat/Preferences.h"
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

using aichat::ConfigPaths;
using aichat::Preferences;

static QByteArray readAll(const QString& p) {
    QFile f(p);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

static QString dataFile() { return QFileInfo(QStringLiteral(__FILE__)).absolutePath() + "/data/ai-settings-java.json"; }

// Unix mode bits of a path (Qt reports owner and user flags both, so map back to a plain mode).
[[maybe_unused]] static int ownerBits(const QString& path) {
    const auto p = QFileInfo(path).permissions();
    int m = 0;
    if (p & QFileDevice::ReadOwner) m |= 0400;
    if (p & QFileDevice::WriteOwner) m |= 0200;
    if (p & QFileDevice::ExeOwner) m |= 0100;
    if (p & QFileDevice::ReadGroup) m |= 040;
    if (p & QFileDevice::WriteGroup) m |= 020;
    if (p & QFileDevice::ExeGroup) m |= 010;
    if (p & QFileDevice::ReadOther) m |= 04;
    if (p & QFileDevice::WriteOther) m |= 02;
    if (p & QFileDevice::ExeOther) m |= 01;
    return m;
}

class PreferencesTest : public QObject {
    Q_OBJECT
    QTemporaryDir home;

private slots:
    void init() {
        QVERIFY(home.isValid());
        QDir(home.path()).removeRecursively();
        QDir().mkpath(home.path());
        ConfigPaths::setHomeOverride(home.path());
    }
    void cleanupTestCase() { ConfigPaths::setHomeOverride(QString()); }

    void defaults() {
        const Preferences p;
        QCOMPARE(p.llmVendor, QString("OpenAI"));
        QCOMPARE(p.llmModel, QString("gpt-4o"));
        QVERIFY(p.llmApiKey.isNull());
        QCOMPARE(p.aiFontSize, 14);
        QCOMPARE(p.aiCodeFontSize, 13);
        QCOMPARE(p.userPromptColor, QString("#88FF88"));
        QCOMPARE(p.aiTextColor, QString("#DDFFDD"));
        QVERIFY(!p.aiFontFamily.isEmpty());
        QVERIFY(!p.aiCodeFontFamily.isEmpty());
        QVERIFY(Preferences::load().llmApiKey.isNull()); // no file
    }
    void readsJavaFile() {
        const QByteArray json = readAll(dataFile());
        QVERIFY(!json.isEmpty());
        bool ok = false;
        const Preferences p = Preferences::fromJson(json, &ok);
        QVERIFY(ok);
        QCOMPARE(p.llmVendor, QString("Anthropic"));
        QCOMPARE(p.llmApiKey, QString("sk-ant-=abc&def"));
        QVERIFY(p.llmEndpoint.isNull());
        QCOMPARE(p.webSearchProvider, QString("Tavily"));
        QCOMPARE(p.webSearchApiKey("Brave Search"), QString("brave-key"));
        QCOMPARE(p.webSearchApiKey("Tavily"), QString("tvly-key"));
        QVERIFY(p.webSearchApiKey("Other").isNull());
        QCOMPARE(p.aiFontFamily, QString("Calibri"));
        QCOMPARE(p.aiFontSize, 16);
        QCOMPARE(p.aiCodeFontFamily, QString("Menlo"));
        QCOMPARE(p.aiCodeFontSize, 12);
    }
    void writesByteIdenticalToGson() {
        // the fixture's map order is alphabetical, so it round-trips byte for byte
        const QByteArray json = readAll(dataFile());
        QCOMPARE(Preferences::fromJson(json).toJson(), json);
    }
    void nullsOmittedAndEmptyMap() {
        Preferences p;
        p.aiFontFamily = "A";
        p.aiCodeFontFamily = "B";
        p.setWebSearchApiKey("Tavily", "k");
        p.setWebSearchApiKey("Tavily", "  "); // blank removes
        const QByteArray expected =
            "{\n  \"llmVendor\": \"OpenAI\",\n  \"llmModel\": \"gpt-4o\",\n  \"webSearchApiKeys\": {},\n"
            "  \"aiFontFamily\": \"A\",\n  \"aiFontSize\": 14,\n  \"aiCodeFontFamily\": \"B\",\n"
            "  \"aiCodeFontSize\": 13,\n  \"userPromptColor\": \"#88FF88\",\n  \"userTextColor\": \"#555555\",\n"
            "  \"aiResponseColor\": \"#33BB00\",\n  \"aiTextColor\": \"#DDFFDD\"\n}";
        QCOMPARE(p.toJson(), expected);
    }
    void escapingLikeGson() {
        Preferences p;
        p.llmApiKey = QString::fromUtf8("a<b>&\"='\\\n\xF0\x9F\x98\x80\xC3\xA9");
        const QByteArray j = p.toJson();
        QVERIFY(j.contains("\"llmApiKey\": \"a\\u003cb\\u003e\\u0026\\\"\\u003d\\u0027\\\\\\n\xF0\x9F\x98\x80\xC3\xA9\""));
        QCOMPARE(Preferences::fromJson(j).llmApiKey, p.llmApiKey);
    }
    void saveLoadRoundTripAndPermissions() {
        Preferences p;
        p.llmVendor = "Generic OpenAI API";
        p.llmEndpoint = "http://localhost:1234/v1";
        p.llmApiKey = "secret";
        p.setWebSearchApiKey("Brave Search", " bk ");
        p.aiFontSize = 20;
        p.userTextColor = "#abcdef";
        QVERIFY(p.save());
        const QString path = Preferences::settingsPath();
        QCOMPARE(path, home.path() + "/.config/glowingcat/ai-settings.json");
#ifndef Q_OS_WIN
        QCOMPARE(ownerBits(path), 0600);
#endif
        const Preferences q = Preferences::load();
        QCOMPARE(q.llmVendor, p.llmVendor);
        QCOMPARE(q.llmEndpoint, p.llmEndpoint);
        QCOMPARE(q.llmApiKey, QString("secret"));
        QCOMPARE(q.webSearchApiKey("Brave Search"), QString("bk"));
        QCOMPARE(q.aiFontSize, 20);
        QCOMPARE(q.userTextColor, QString("#abcdef"));
        QCOMPARE(q.aiFontFamily, p.aiFontFamily);
    }
    void legacyMigration() {
        QFile l(home.path() + "/.glowingcat-ai-settings.json");
        QVERIFY(l.open(QIODevice::WriteOnly));
        l.write("{\"llmVendor\":\"Groq\",\"aiFontSize\":\"18\"}");
        l.close();
        const Preferences p = Preferences::load();
        QCOMPARE(p.llmVendor, QString("Groq"));
        QCOMPARE(p.aiFontSize, 18); // Gson accepts numeric strings
        QCOMPARE(p.llmModel, QString("gpt-4o")); // missing field keeps its default
        QVERIFY(!QFileInfo::exists(home.path() + "/.glowingcat-ai-settings.json"));
        QVERIFY(QFileInfo::exists(Preferences::settingsPath()));
    }
    void corruptOrEmptyGivesDefaults() {
        bool ok = true;
        QCOMPARE(Preferences::fromJson("{not json", &ok).llmVendor, QString("OpenAI"));
        QVERIFY(!ok);
        Preferences::fromJson("", &ok);
        QVERIFY(!ok);
        Preferences::fromJson("{\"aiFontSize\": 14.5}", &ok);
        QVERIFY(!ok);
        Preferences::fromJson("{\"llmModel\": [1]}", &ok);
        QVERIFY(!ok);
        const Preferences n = Preferences::fromJson("{\"llmModel\": null, \"aiFontSize\": null}", &ok);
        QVERIFY(ok);
        QVERIFY(n.llmModel.isNull()); // explicit null wins, like Gson
        QCOMPARE(n.aiFontSize, 14);
    }
    void fontPredicate() {
        Preferences::setFontExistsPredicate([](const QString& f) { return f == "Arial" || f == "JetBrains Mono"; });
        QCOMPARE(Preferences::detectAIFont(), QString("Arial"));
        QCOMPARE(Preferences::detectCodeFont(), QString("JetBrains Mono"));
        Preferences::setFontExistsPredicate(nullptr);
        QCOMPARE(Preferences::detectAIFont(), QString("SansSerif"));
        QCOMPARE(Preferences::detectCodeFont(), QString("Monospaced"));
    }
};

QTEST_APPLESS_MAIN(PreferencesTest)
#include "test_preferences.moc"
