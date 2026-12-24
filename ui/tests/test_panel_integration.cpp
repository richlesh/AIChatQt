// (c) 2026 Glowing Cat Software
// End to end: real ChatSession + real ChatHtmlRenderer in QtWebEngine. A fake LLM returns a
// Markdown answer and then a diff; the test checks the rendered page (bubbles, highlighted
// code, MathJax, Accept button) and clicks Accept through the page's own JS, which must reach
// ChatSession over the javaBridge/QWebChannel and change the document. Skips without WebEngine.
#include "aichat/ConfigPaths.h"
#include "aichat/ui/AIChatPanel.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QTextBrowser>
#include <QWebEnginePage>
#include <QWebEngineView>
#include <functional>

using namespace aichat;
using namespace aichat::ui;

namespace {
class MemoryDoc : public DocumentEditor {
public:
    QString text() const override { return m_text; }
    void setText(const QString &t) override { m_text = t; }
    QString filePath() const override { return {}; }
    QString m_text;
};

class ScriptedLLM : public LLMClient {
public:
    QStringList replies;
    QString chat(const QList<ChatMessage> &, const QString &) override {
        return replies.isEmpty() ? QStringLiteral("done") : replies.takeFirst();
    }
};

QVariant evalJs(QWebEnginePage *page, const QString &js) {
    QVariant result;
    bool done = false;
    QEventLoop loop;
    page->runJavaScript(js, [&](const QVariant &v) {
        result = v;
        done = true;
        loop.quit();
    });
    QTimer::singleShot(10000, &loop, &QEventLoop::quit);
    if (!done) loop.exec();
    return result;
}

bool waitJs(QWebEnginePage *page, const QString &js, int ms = 20000) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        if (evalJs(page, js).toBool()) return true;
        QTest::qWait(100);
    }
    return false;
}
}  // namespace

class PanelIntegrationTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_home;
    std::unique_ptr<QApplication> m_app;

private slots:
    void initTestCase() {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        qputenv("QTWEBENGINE_CHROMIUM_FLAGS", "--no-sandbox");
        qunsetenv("AICHAT_NO_WEBENGINE");
        QVERIFY(m_home.isValid());
        ConfigPaths::setHomeOverride(m_home.path());
        QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
        static int argc = 1;
        static char arg0[] = "test_panel_integration";
        static char *argv[] = {arg0, nullptr};
        m_app = std::make_unique<QApplication>(argc, argv);
    }
    void cleanupTestCase() { m_app.reset(); }

    void fallsBackWhenRenderProcessTerminates() {
        MemoryDoc doc;
        auto prefs = std::make_shared<Preferences>();
        std::unique_ptr<AIChatPanel> panel(AIChatPanel::Builder().editor(&doc).preferences(prefs).build());
        QVERIFY(panel);
        if (!panel->usesWebView()) QSKIP("QtWebEngine is not available");
        panel->resize(500, 700);
        panel->show();
        QWebEnginePage *page = panel->webPage();
        QVERIFY(page);
        QSignalSpy loaded(panel.get(), &AIChatPanel::chatPageLoaded);
        emit page->renderProcessTerminated(QWebEnginePage::CrashedTerminationStatus, 11);
        QVERIFY(!panel->usesWebView());
        QVERIFY(panel->webPage() == nullptr);
        QVERIFY(panel->findChild<QWidget *>(QStringLiteral("aichat.fallback")) != nullptr);
        QTest::qWait(100);
        QVERIFY(panel->findChild<QWidget *>(QStringLiteral("aichat.web")) == nullptr);
        // still usable: a prompt shows up in the plain view
        QVERIFY(panel->session()->submit(QStringLiteral("hello after crash")));
        QTRY_VERIFY(!panel->findChildren<QTextBrowser *>(QStringLiteral("aichat.fallback.text")).isEmpty());
    }

    void fallsBackWhenFirstLoadFails() {
        MemoryDoc doc;
        std::unique_ptr<AIChatPanel> panel(
            AIChatPanel::Builder().editor(&doc).preferences(std::make_shared<Preferences>()).build());
        if (!panel->usesWebView()) QSKIP("QtWebEngine is not available");
        panel->show();
        auto *view = panel->findChild<QWebEngineView *>(QStringLiteral("aichat.web"));
        QVERIFY(view);
        QVERIFY(!panel->isChatPageLoaded());
        emit view->loadFinished(false);
        QVERIFY(!panel->usesWebView());
    }

    void renderAndAcceptThroughPage() {
        MemoryDoc doc;
        doc.m_text = "one\ntwo\nthree";
        auto llm = std::make_shared<ScriptedLLM>();
        llm->replies << QStringLiteral("Here is code:\n\n```cpp\nint main() { return 0; }\n```\n\nand math $E=mc^2$.")
                     << QStringLiteral("Fix:\n```diff\n@@ -1,3 +1,3 @@\n one\n-two\n+TWO\n three\n```");
        auto prefs = std::make_shared<Preferences>();
        std::unique_ptr<AIChatPanel> panel(
            AIChatPanel::Builder().editor(&doc).preferences(prefs).llmClient(llm).build());
        QVERIFY(panel);
        if (!panel->usesWebView()) QSKIP("QtWebEngine is not available");
        panel->resize(500, 700);
        panel->show();
        if (!panel->isChatPageLoaded()) {
            QSignalSpy loaded(panel.get(), &AIChatPanel::chatPageLoaded);
            if (!loaded.wait(40000)) QSKIP("QtWebEngine did not load the chat page in this environment");
        }
        QWebEnginePage *page = panel->webPage();
        QVERIFY(page);

        // 1. Markdown answer: user bubble, AI bubble, highlighted code, MathJax output.
        panel->submitPrompt(QStringLiteral("show me code"));
        QVERIFY2(waitJs(page, "document.querySelectorAll('.user-bubble').length >= 1"), "no user bubble");
        QVERIFY2(waitJs(page, "!!document.querySelector('pre code')"), "no code block");
        QVERIFY2(waitJs(page, "!!document.querySelector('pre code span[class^=\"hljs-\"]')"), "code not highlighted");
        QVERIFY2(waitJs(page, "!!document.querySelector('mjx-container')"), "math not typeset");

        // 2. Diff proposal: an Accept button appears; clicking it in the page applies the change.
        panel->submitPrompt(QStringLiteral("fix it"));
        const QString findAccept =
            "Array.from(document.querySelectorAll('button')).find(b => /accept/i.test(b.textContent))";
        QVERIFY2(waitJs(page, "!!(" + findAccept + ")"), "no Accept button");
        evalJs(page, "(" + findAccept + ").click(); true");
        QTRY_COMPARE_WITH_TIMEOUT(doc.m_text, QStringLiteral("one\nTWO\nthree"), 10000);
    }
};

QTEST_APPLESS_MAIN(PanelIntegrationTest)
#include "test_panel_integration.moc"
