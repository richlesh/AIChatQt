// (c) 2026 Glowing Cat Software
// Golden tests: markdown -> HTML must equal the output of the Java pipeline
// (AIChatPanel.renderMarkdownToHtml: MarkdownExtras + commonmark-java 0.24.0 + EmojiReplacer).
// Fixtures: golden/html/cases.txt and golden/html/expected/*.html (see generate_html_fixtures.sh).
#include "../src/ChatHtmlInternal.h"
#include "../src/MarkdownExtras.h"

#include <QFile>
#include <QTest>

using namespace aichat;

namespace {

QString readFile(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll());
}

struct Case {
    QString name;
    QString markdown;
};

QList<Case> loadCases(const QString &path) {
    QList<Case> cases;
    const QString all = readFile(path);
    QString name;
    QString body;
    bool have = false;
    const QStringList lines = all.split(QLatin1Char('\n'));
    auto flush = [&] {
        if (!have) return;
        // Same trimming as HtmlGolden.java: drop the final newline, then one blank line before the next separator.
        if (body.endsWith(QLatin1Char('\n'))) body.chop(1);
        if (body.endsWith(QLatin1Char('\n'))) body.chop(1);
        cases.append({name, body});
    };
    for (const QString &line : lines) {
        if (line.startsWith(QLatin1String("@@@ "))) {
            flush();
            name = line.mid(4).trimmed();
            body.clear();
            have = true;
        } else {
            body += line + QLatin1Char('\n');
        }
    }
    flush();
    return cases;
}

}  // namespace

class TestMarkdown : public QObject {
    Q_OBJECT
private slots:
    void goldenCases_data() {
        QTest::addColumn<QString>("markdown");
        QTest::addColumn<QString>("expected");
        const QString cases = QFINDTESTDATA("golden/html/cases.txt");
        QVERIFY2(!cases.isEmpty(), "golden/html/cases.txt not found");
        const QString dir = QFileInfo(cases).absolutePath() + QStringLiteral("/expected/");
        const QList<Case> all = loadCases(cases);
        QVERIFY(all.size() >= 80);
        for (const Case &c : all) {
            QFile f(dir + c.name + QStringLiteral(".html"));
            QVERIFY2(f.exists(), qPrintable(c.name));
            QTest::newRow(qPrintable(c.name)) << c.markdown << readFile(dir + c.name + QStringLiteral(".html"));
        }
    }
    void goldenCases() {
        QFETCH(QString, markdown);
        QFETCH(QString, expected);
        QCOMPARE(chathtml::renderMarkdownToHtml(markdown), expected);
    }

    void rowHashMatchesJava() {
        const QString cases = QFINDTESTDATA("golden/html/cases.txt");
        const QString dir = QFileInfo(cases).absolutePath() + QStringLiteral("/expected/");
        const QStringList lines = readFile(dir + QStringLiteral("_rowhash.tsv")).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        QVERIFY(lines.size() >= 80);
        for (const QString &line : lines) {
            const QStringList kv = line.split(QLatin1Char('\t'));
            QCOMPARE(kv.size(), 2);
            QCOMPARE(chathtml::rowHash(readFile(dir + kv[0] + QStringLiteral(".html"))), kv[1]);
        }
    }

    void emptyAndNull() {
        QCOMPARE(chathtml::renderMarkdownToHtml(QString()), QString());
        QCOMPARE(chathtml::renderMarkdownToHtml(QStringLiteral("")), QString());
    }

    void emojiRegistry() {
        const int before = MarkdownExtras::emojiShortcodeCount();
        QVERIFY(before >= 70);
        QVERIFY(MarkdownExtras::isKnownShortcode(QStringLiteral("TADA")));
        QVERIFY(!MarkdownExtras::isKnownShortcode(QStringLiteral("zzz_custom")));
        MarkdownExtras::registerCustomEmojiImages({{QStringLiteral("shipit"), QStringLiteral("http://x/shipit.png")}});
        QVERIFY(MarkdownExtras::isKnownShortcode(QStringLiteral("shipit")));
        QCOMPARE(MarkdownExtras::preprocessMarkdown(QStringLiteral(":shipit:")),
                 QStringLiteral("<img class=\"emoji\" title=\":shipit:\" alt=\":shipit:\" src=\"http://x/shipit.png\" "
                                "height=\"20\" width=\"20\">"));
        MarkdownExtras::registerEmojiShortcodes({{QStringLiteral("Zzz_Custom"), QStringLiteral("\U0001F634")}});
        QVERIFY(MarkdownExtras::isKnownShortcode(QStringLiteral("zzz_custom")));
        QCOMPARE(MarkdownExtras::preprocessMarkdown(QStringLiteral("a :zzz_custom: b")), QStringLiteral("a \U0001F634 b"));
    }

    void preprocessKeepsCode() {
        QCOMPARE(MarkdownExtras::preprocessMarkdown(QStringLiteral("`:tada:` H~2~O")),
                 QStringLiteral("`:tada:` H<sub>2</sub>O"));
    }
};

QTEST_APPLESS_MAIN(TestMarkdown)
#include "test_markdown.moc"
