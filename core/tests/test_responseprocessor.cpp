#include "../src/ResponseProcessor.h"

#include <QtTest>

using namespace aichat::detail;
using Kind = ParsedResponse::Kind;

class ResponseProcessorTest : public QObject {
    Q_OBJECT
private slots:
    void trimJavaStripsControlAndSpaceOnly() {
        QCOMPARE(trimJava(QString("\t \n x y \r\n")), QString("x y"));
        QCOMPARE(trimJava(QString(QChar(0xA0)) + "x"), QString(QChar(0xA0)) + "x");  // NBSP is kept
        QCOMPARE(trimJava("   "), QString());
    }

    void newlines() { QCOMPARE(normalizeNewlines("a\r\nb\rc\n"), QString("a\nb\nc\n")); }

    void plain() {
        const auto p = parseResponse("Just text\r\nmore", "text");
        QCOMPARE(p.kind, Kind::Plain);
        QCOMPARE(p.response, QString("Just text\r\nmore"));  // untouched for text
    }

    void fulltextWithExplanationAndTail() {
        const auto p = parseResponse("Here you go.\n```fulltext\nline1\nline2\n```\nBye.", "text");
        QCOMPARE(p.kind, Kind::FullReplacement);
        QCOMPARE(p.newSource, QString("line1\nline2"));
        QCOMPARE(p.explanation, QString("Here you go.\nBye."));
    }

    void fulltextNoExplanation() {
        const auto p = parseResponse("```fulltext\nabc\n```", "text");
        QCOMPARE(p.kind, Kind::FullReplacement);
        QCOMPARE(p.newSource, QString("abc"));
        QCOMPARE(p.explanation, QString());
    }

    void fulltextLongFenceKeepsInnerFences() {
        const QString r = "````fulltext\nA\n```js\nx\n```\nB\n````\n";
        const auto p = parseResponse(r, "text");
        QCOMPARE(p.kind, Kind::FullReplacement);
        QCOMPARE(p.newSource, QString("A\n```js\nx\n```\nB"));
    }

    void fulltextUnclosedFallsThrough() {
        const auto p = parseResponse("```fulltext\nabc", "text");
        QCOMPARE(p.kind, Kind::Plain);
    }

    void fulltextBeatsDiff() {
        const auto p = parseResponse("```diff\n-a\n+b\n```\n```fulltext\nz\n```", "text");
        QCOMPARE(p.kind, Kind::FullReplacement);
        QCOMPARE(p.newSource, QString("z"));
    }

    void diffBlock() {
        const auto p = parseResponse("Change it:\n```diff\n@@ -1 +1 @@\n-a\n+b\n```\nDone", "text");
        QCOMPARE(p.kind, Kind::Diff);
        QCOMPARE(p.diff, QString("@@ -1 +1 @@\n-a\n+b"));
        QCOMPARE(p.explanation, QString("Change it:\nDone"));
    }

    void diffAtEndWithoutTrailingNewline() {
        const auto p = parseResponse("```diff\n-a\n+b\n```", "text");
        QCOMPARE(p.kind, Kind::Diff);
        QCOMPARE(p.diff, QString("-a\n+b"));
        QCOMPARE(p.explanation, QString());
    }

    void diffUsesLastClosingFence() {
        // findClosingFence picks the LAST fence line, so a nested fence inside the diff survives
        const auto p = parseResponse("```diff\n+```js\n+x\n+```\n```", "text");
        QCOMPARE(p.kind, Kind::Diff);
        QCOMPARE(p.diff, QString("+```js\n+x\n+```"));
    }

    void closingFenceHelpers() {
        const QString t = "x\n```\nmore\n```\n";
        QCOMPARE(findClosingFence(t, 0), 10);
        QCOMPARE(findClosingFence("abc", 0), -1);
        QCOMPARE(findClosingFenceExact("a\n````\nb", 0, "```"), -1);   // longer fence is not a match
        QCOMPARE(findClosingFenceExact("a\n```x\nb\n```", 0, "```"), 8);
        QCOMPARE(findClosingFenceExact("a\n```", 0, "```"), 1);
    }

    void unwrapOnlyForCodeContentTypes() {
        const QString wrapped = "````markdown\n```cpp\nint x;\n```\n````";
        QCOMPARE(unwrapNestedCodeFences(wrapped), QString("```cpp\nint x;\n```"));
        QCOMPARE(parseResponse(wrapped, "markdown").response, wrapped);
        QCOMPARE(parseResponse(wrapped, "text").response, wrapped);
        QCOMPARE(parseResponse(wrapped, "cpp").response, QString("```cpp\nint x;\n```"));
    }

    void unwrapKeepsOuterWithTwoInnerBlocks() {
        const QString two = "````\n```a\n1\n```\ntext\n```b\n2\n```\n````";
        QCOMPARE(unwrapNestedCodeFences(two), two);
    }

    void unwrapTildesAndMd() {
        QCOMPARE(unwrapNestedCodeFences("~~~md\n```js\nx\n```\n~~~"), QString("```js\nx\n```"));
        QCOMPARE(unwrapNestedCodeFences("pre\n````\n```js\nx\n```\n````\npost"), QString("pre\n```js\nx\n```\npost"));
    }

    void fulltextInsideUnwrappedResponseForCode() {
        const auto p = parseResponse("````markdown\n```fulltext\nint x;\n```\n````", "cpp");
        QCOMPARE(p.kind, Kind::FullReplacement);
        QCOMPARE(p.newSource, QString("int x;"));
    }
};

QTEST_GUILESS_MAIN(ResponseProcessorTest)
#include "test_responseprocessor.moc"
