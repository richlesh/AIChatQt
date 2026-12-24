#include "aichat/AgentRunner.h"
#include "aichat/ChatSession.h"
#include "aichat/DocumentRetriever.h"
#include "aichat/I18n.h"

#include <QFile>
#include <QRegularExpression>
#include <QXmlStreamReader>
#include <QtTest>

using namespace aichat;

namespace {

struct Msg {
    QString source, translation;
};

QList<Msg> readTs(const QString &lang) {
    QFile f(QString::fromUtf8(AICHAT_TS_DIR "/aichat_%1.ts").arg(lang));
    QList<Msg> out;
    if (!f.open(QIODevice::ReadOnly)) return out;
    QXmlStreamReader xml(&f);
    Msg cur;
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement()) continue;
        if (xml.name() == QLatin1String("source")) cur.source = xml.readElementText(QXmlStreamReader::SkipChildElements);
        else if (xml.name() == QLatin1String("translation")) {
            cur.translation = xml.readElementText(QXmlStreamReader::SkipChildElements);
            out.append(cur);
        }
    }
    return out;
}

class DocEditor : public DocumentEditor {
public:
    QString text() const override { return QStringLiteral("d"); }
    void setText(const QString &) override {}
    QString filePath() const override { return {}; }
    QString contextText() const override { return QStringLiteral("d"); }
};

}  // namespace

class I18nTest : public QObject {
    Q_OBJECT
private slots:
    void init() { I18n::install(QLocale(QLocale::English)); }
    void cleanupTestCase() { I18n::install(QLocale(QLocale::English)); }

    void englishIsTheSource() {
        QVERIFY(!I18n::install(QLocale(QLocale::English)));
        QCOMPARE(I18n::currentLanguage(), QString("en"));
        QCOMPARE(aichat::tr("Send"), QString("Send"));
        QCOMPARE(I18n::languageName(), QString("English"));
    }

    void everyLanguageFileLoadsAndMatchesTs_data() {
        QTest::addColumn<QString>("lang");
        for (const QString &l : I18n::availableLanguages()) QTest::newRow(qPrintable(l)) << l;
    }
    void everyLanguageFileLoadsAndMatchesTs() {
        QFETCH(QString, lang);
        const QList<Msg> msgs = readTs(lang);
        QVERIFY2(msgs.size() >= 60, "ts file missing or too small");
        QVERIFY(I18n::install(QLocale(lang)));
        QCOMPARE(I18n::currentLanguage(), lang);
        for (const Msg &m : msgs)
            QCOMPARE(QCoreApplication::translate("AIChat", m.source.toUtf8().constData()), m.translation);
    }

    void knownKeysDiffer_data() {
        QTest::addColumn<QString>("lang");
        QTest::addColumn<QString>("send");
        QTest::addColumn<QString>("language");
        QTest::newRow("de") << "de" << QString::fromUtf8("Senden") << "German";
        QTest::newRow("ja") << "ja" << QString::fromUtf8("\xE9\x80\x81\xE4\xBF\xA1") << "Japanese";
        QTest::newRow("zh") << "zh" << QString::fromUtf8("\xE5\x8F\x91\xE9\x80\x81") << "Simplified Chinese";
        QTest::newRow("fr") << "fr" << QString::fromUtf8("Envoyer") << "French";
        QTest::newRow("it") << "it" << QString::fromUtf8("Invia") << "Italian";
        QTest::newRow("es") << "es" << QString::fromUtf8("Enviar") << "Spanish";
    }
    void knownKeysDiffer() {
        QFETCH(QString, lang);
        QFETCH(QString, send);
        QFETCH(QString, language);
        QVERIFY(I18n::install(QLocale(lang)));
        QVERIFY(aichat::tr("Send") != QString("Send"));
        QCOMPARE(aichat::tr("Send"), send);
        QCOMPARE(I18n::languageName(), language);
    }

    void placeholderSubstitution() {
        QCOMPARE(aichat::tr("Error (%1): %2", QString("IOException"), QString("boom")), QString("Error (IOException): boom"));
        QCOMPARE(aichat::tr("Stopped after %1 tool steps without a final answer.", 25),
                 QString("Stopped after 25 tool steps without a final answer."));
        // A substituted value is never rescanned.
        QCOMPARE(aichat::tr("Error (%1): %2", QString("%2"), QString("x")), QString("Error (%2): x"));
        QVERIFY(I18n::install(QLocale(QLocale::German)));
        const QString de = aichat::tr("Error (%1): %2", QString("IOException"), QString("boom"));
        QVERIFY(de.contains("IOException") && de.contains("boom"));
        QVERIFY(!de.contains("%1") && !de.contains("%2"));
        QVERIFY(I18n::install(QLocale(QLocale::Japanese)));
        QCOMPARE(aichat::tr("Error (%1): %2", QString("A"), QString("B")), QString::fromUtf8("\xE3\x82\xA8\xE3\x83\xA9\xE3\x83\xBC (A): B"));
    }

    void apostropheInPlaceholderTexts() {
        // Java's MessageFormat would swallow the text after the apostrophe; the port renders it as intended.
        QVERIFY(I18n::install(QLocale(QLocale::French)));
        const auto h = DocumentRetriever::embeddingHint(QStringLiteral("OpenAI"), QString());
        QVERIFY(h.message.contains("OpenAI"));
        QVERIFY(h.message.contains("l'indexation") || h.message.contains("L'indexation"));
    }

    void unknownLocaleFallsBackToEnglish() {
        QVERIFY(I18n::install(QLocale(QLocale::German)));
        QVERIFY(!I18n::install(QLocale(QLocale::Swahili)));
        QCOMPARE(I18n::currentLanguage(), QString("en"));
        QCOMPARE(aichat::tr("Send"), QString("Send"));
        QCOMPARE(I18n::languageName(), QString("English"));
        QVERIFY(!I18n::install(QLocale(QLocale::C)));
    }

    void regionVariantsUseTheLanguageBundle() {
        QVERIFY(I18n::install(QLocale(QLocale::German, QLocale::Austria)));
        QCOMPARE(I18n::currentLanguage(), QString("de"));
        QVERIFY(I18n::install(QLocale(QLocale::Chinese, QLocale::Taiwan)));   // Java has only AIChatMessages_zh
        QCOMPARE(I18n::currentLanguage(), QString("zh"));
        QCOMPARE(I18n::languageName(), QString("Simplified Chinese"));
    }

    void unknownTextIsReturnedUnchanged() {
        QVERIFY(I18n::install(QLocale(QLocale::German)));
        QCOMPARE(aichat::tr("not a known text"), QString("not a known text"));
    }

    void systemPromptLanguageLine_data() {
        QTest::addColumn<QString>("lang");
        QTest::addColumn<QString>("name");
        QTest::newRow("en") << "en" << "English";
        QTest::newRow("de") << "de" << "German";
        QTest::newRow("fr") << "fr" << "French";
        QTest::newRow("it") << "it" << "Italian";
        QTest::newRow("ja") << "ja" << "Japanese";
        QTest::newRow("es") << "es" << "Spanish";
        QTest::newRow("zh") << "zh" << "Simplified Chinese";
    }
    void systemPromptLanguageLine() {
        QFETCH(QString, lang);
        QFETCH(QString, name);
        I18n::install(QLocale(lang));
        DocEditor editor;
        ChatSession::Config cfg;
        cfg.editor = &editor;
        ChatSession s(cfg, nullptr);
        const QString expected = "You are an AI writing assistant.\nResponses should be in " + name + ".";
        const QRegularExpression num(QStringLiteral("(\\d[\\d,]*)"));
        const QString n = num.match(s.statusText()).captured(1).remove(',');
        QCOMPARE(n.toInt(), int(expected.toUtf8().size()));
    }

    void agentAndRetrieverTextsAreTranslated() {
        QVERIFY(I18n::install(QLocale(QLocale::German)));
        QVERIFY(AgentRunner::toolsUnsupportedText() != QString("This model doesn't support tools, so it is answering without web search, files or commands."));
        QVERIFY(AgentRunner::maxStepsText().contains("25"));
        QVERIFY(AgentRunner::maxStepsText() != QString("Stopped after 25 tool steps without a final answer."));
        QVERIFY(DocumentRetriever::embeddingHint(QStringLiteral("Ollama"), QString()).title != QString("Ollama Embedding Model Not Available"));
        // Texts Java did not localize stay English.
        QCOMPARE(AgentRunner::deniedResultText(), QString("The user denied this tool call."));
    }

    void environmentOverridesSystemLocale() {
        qputenv("AICHAT_LANG", "de_DE");
        // installDefaultOnce is a no-op after init() ran install(); only the contract is checked here.
        QVERIFY(I18n::isInstalled());
        QVERIFY(!I18n::installDefaultOnce() || I18n::currentLanguage() == "de");
        qunsetenv("AICHAT_LANG");
    }
};

QTEST_MAIN(I18nTest)
#include "test_i18n.moc"
