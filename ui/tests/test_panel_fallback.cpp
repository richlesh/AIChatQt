// (c) 2026 Glowing Cat Software
// Builds the chat panel with the plain-text fallback view (AICHAT_NO_WEBENGINE=1, offscreen) and
// drives it through the widgets.
#include "aichat/ConfigPaths.h"
#include "aichat/ui/AIChatPanel.h"
#include "aichat/ui/LightboxSaver.h"

#include <QApplication>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBrowser>
#include <QSignalSpy>
#include <QThread>
#include <atomic>

using namespace aichat;
using namespace aichat::ui;

namespace {
class MemoryDoc : public DocumentEditor {
public:
    QString text() const override { return m_text; }
    void setText(const QString &t) override { m_text = t; }
    QString m_text = QStringLiteral("hello document");
};
}  // namespace

namespace {
class SlowLLM : public LLMClient {
public:
    std::atomic_bool release{false};
    QString chat(const QList<ChatMessage> &, const QString &) override {
        while (!release) QThread::msleep(10);
        return QStringLiteral("answer");
    }
};

class ToolLLM : public LLMClient {
public:
    std::atomic<int> step{0};
    QString chat(const QList<ChatMessage> &, const QString &) override { return QStringLiteral("plain"); }
    bool supportsTools() const override { return true; }
    AgentReply chatWithTools(const QString &, const QList<AgentMessage> &, const QList<ToolSpec> &) override {
        if (step++ == 0) {
            AgentReply r;
            r.toolCalls = {{"c1", "write_file", R"({"path":"p.txt","content":"x"})"}};
            return r;
        }
        return AgentReply{"finished", {}};
    }
};
}  // namespace

class PanelFallbackTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_home;
    std::unique_ptr<QApplication> m_app;

private slots:
    void initTestCase() {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        qputenv("AICHAT_NO_WEBENGINE", "1");
        QVERIFY(m_home.isValid());
        ConfigPaths::setHomeOverride(m_home.path());
        static int argc = 1;
        static char arg0[] = "test_panel_fallback";
        static char *argv[] = {arg0, nullptr};
        m_app = std::make_unique<QApplication>(argc, argv);
    }
    void cleanupTestCase() { m_app.reset(); }

    void builderNeedsEditor() { QVERIFY(AIChatPanel::Builder().build() == nullptr); }

    void submitAndClear() {
        MemoryDoc doc;
        auto prefs = std::make_shared<Preferences>();
        std::unique_ptr<AIChatPanel> panel(AIChatPanel::Builder().editor(&doc).preferences(prefs).build());
        QVERIFY(panel);
        QVERIFY(!panel->usesWebView());
        panel->resize(400, 600);
        panel->show();

        auto *input = panel->findChild<QPlainTextEdit *>(QStringLiteral("aichat.input"));
        auto *clear = panel->findChild<QPushButton *>(QStringLiteral("aichat.clear"));
        QVERIFY(input && clear);
        QVERIFY(panel->findChild<QPushButton *>(QStringLiteral("aichat.send")));
        QVERIFY(panel->findChild<QPushButton *>(QStringLiteral("aichat.setDir")));

        // Shift+Enter inserts a newline and does not send
        input->setFocus();
        QTest::keyClicks(input, QStringLiteral("line one"));
        QTest::keyClick(input, Qt::Key_Return, Qt::ShiftModifier);
        QTest::keyClicks(input, QStringLiteral("line two"));
        QCOMPARE(input->toPlainText(), QStringLiteral("line one\nline two"));
        QCOMPARE(panel->session()->entries().size(), 0);

        // Enter sends
        QTest::keyClick(input, Qt::Key_Return);
        QVERIFY(input->toPlainText().isEmpty());
        QVERIFY(!panel->session()->entries().isEmpty());
        QCOMPARE(panel->session()->entries().first().role, QStringLiteral("user"));
        QCOMPARE(panel->session()->entries().first().markdown, QStringLiteral("line one\nline two"));

        // The fallback view shows the prompt
        auto shows = [&](const QString &needle) {
            const auto views = panel->findChildren<QTextBrowser *>(QStringLiteral("aichat.fallback.text"));
            for (auto *tb : views)
                if (tb->toPlainText().contains(needle)) return true;
            return false;
        };
        QVERIFY(shows(QStringLiteral("line two")));

        // submitPrompt (queued, like the host would call it) goes through the same path
        QTRY_VERIFY_WITH_TIMEOUT(!panel->session()->isBusy(), 20000);
        const int before = panel->session()->entries().size();
        panel->submitPrompt(QStringLiteral("second prompt"));
        QTRY_VERIFY(panel->session()->entries().size() > before);
        QTRY_VERIFY(shows(QStringLiteral("second prompt")));
        QTRY_VERIFY_WITH_TIMEOUT(!panel->session()->isBusy(), 20000);

        // Clear empties transcript and view
        QTest::mouseClick(clear, Qt::LeftButton);
        QCOMPARE(panel->session()->entries().size(), 0);
        QVERIFY(!shows(QStringLiteral("second prompt")));
    }

    void sendDisabledWhileBusy() {
        MemoryDoc doc;
        auto llm = std::make_shared<SlowLLM>();
        std::unique_ptr<AIChatPanel> panel(
            AIChatPanel::Builder().editor(&doc).preferences(std::make_shared<Preferences>()).llmClient(llm).build());
        panel->show();
        auto *send = panel->findChild<QPushButton *>(QStringLiteral("aichat.send"));
        auto *input = panel->findChild<QPlainTextEdit *>(QStringLiteral("aichat.input"));
        QVERIFY(send->isEnabled());
        input->setPlainText(QStringLiteral("hi"));
        QTest::mouseClick(send, Qt::LeftButton);
        QVERIFY(panel->session()->isBusy());
        QVERIFY(!send->isEnabled());
        // a host submitPrompt during a request must not overwrite the draft
        input->setPlainText(QStringLiteral("draft"));
        panel->submitPrompt(QStringLiteral("host prompt"));
        QTest::qWait(50);
        QCOMPARE(input->toPlainText(), QStringLiteral("draft"));
        llm->release = true;
        QTRY_VERIFY_WITH_TIMEOUT(!panel->session()->isBusy(), 20000);
        QVERIFY(send->isEnabled());
    }

    void thinkingRowHiddenWhileToolPending() {
        QTemporaryDir work;
        class PathDoc : public MemoryDoc {
        public:
            QString p;
            QString filePath() const override { return p; }
        } doc;
        doc.p = work.filePath(QStringLiteral("d.txt"));
        auto llm = std::make_shared<ToolLLM>();
        std::unique_ptr<AIChatPanel> panel(
            AIChatPanel::Builder().editor(&doc).preferences(std::make_shared<Preferences>()).llmClient(llm).build());
        panel->show();
        QSignalSpy approval(panel->session(), &ChatSession::toolApprovalNeeded);
        QVERIFY(panel->session()->submit(QStringLiteral("write")));
        QTRY_VERIFY(panel->findChild<QWidget *>(QStringLiteral("aichat.fallback.thinking")) != nullptr);
        QTRY_COMPARE_WITH_TIMEOUT(approval.size(), 1, 20000);
        QTRY_VERIFY(panel->findChild<QPushButton *>(QStringLiteral("aichat.tool.allow")) != nullptr);
        QVERIFY(panel->session()->isBusy());
        QTRY_VERIFY(panel->findChild<QWidget *>(QStringLiteral("aichat.fallback.thinking")) == nullptr);
        QVERIFY(panel->findChild<QPushButton *>(QStringLiteral("aichat.cancel")) == nullptr);
        panel->findChild<QPushButton *>(QStringLiteral("aichat.tool.allow"))->click();
        QTRY_VERIFY_WITH_TIMEOUT(!panel->session()->isBusy(), 20000);
    }

    void lightboxHelpers() {
        QCOMPARE(LightboxSaver::sanitize(QStringLiteral("a/b:c.png"), QStringLiteral("x")), QStringLiteral("a_b_c.png"));
        QCOMPARE(LightboxSaver::sanitize(QStringLiteral("..."), QStringLiteral("x")), QStringLiteral("x"));
        QCOMPARE(LightboxSaver::withExtension(QStringLiteral("pic.PNG"), QStringLiteral("svg")), QStringLiteral("pic.svg"));
        QCOMPARE(LightboxSaver::fileNameFor(QStringLiteral("data:image/jpeg;base64,AAAA"), QStringLiteral("cat")),
                 QStringLiteral("cat.jpg"));
        QCOMPARE(LightboxSaver::fileNameFor(QStringLiteral("https://x.org/a/photo%20one.png?v=1"), QString()),
                 QStringLiteral("photo one.png"));

        QTemporaryDir dir;
        const QString png = dir.filePath(QStringLiteral("o.png"));
        QString err;
        QVERIFY(LightboxSaver::write(QStringLiteral("url"), QStringLiteral("data:image/png;base64,SGVsbG8="), png, &err));
        QFile f(png);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("Hello"));
        const QString svg = dir.filePath(QStringLiteral("o.svg"));
        QVERIFY(LightboxSaver::write(QStringLiteral("svg"), QStringLiteral("<svg/>"), svg, &err));
        QFile g(svg);
        QVERIFY(g.open(QIODevice::ReadOnly));
        QVERIFY(g.readAll().startsWith("<?xml"));
        QVERIFY(!LightboxSaver::write(QStringLiteral("url"), QStringLiteral("ftp://x/y"), png, &err));
    }
};

QTEST_APPLESS_MAIN(PanelFallbackTest)
#include "test_panel_fallback.moc"
