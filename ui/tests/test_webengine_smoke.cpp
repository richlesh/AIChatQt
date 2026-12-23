// (c) 2026 Glowing Cat Software
// Loads the chat page in QtWebEngine and checks the javaBridge shim. Skips when WebEngine cannot start.
#include "aichat/ConfigPaths.h"
#include "aichat/ui/AIChatPanel.h"

#include <QApplication>
#include <QClipboard>
#include <QEventLoop>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QWebEnginePage>

using namespace aichat;
using namespace aichat::ui;

namespace {
class MemoryDoc : public DocumentEditor {
public:
    QString text() const override { return m_text; }
    void setText(const QString &t) override { m_text = t; }
    QString m_text;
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
}  // namespace

class WebEngineSmokeTest : public QObject {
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
        static char arg0[] = "test_webengine_smoke";
        static char *argv[] = {arg0, nullptr};
        m_app = std::make_unique<QApplication>(argc, argv);
    }
    void cleanupTestCase() { m_app.reset(); }

    void bridgeExistsAndForwards() {
        MemoryDoc doc;
        auto prefs = std::make_shared<Preferences>();
        std::unique_ptr<AIChatPanel> panel(AIChatPanel::Builder().editor(&doc).preferences(prefs).build());
        QVERIFY(panel);
        if (!panel->usesWebView()) QSKIP("QtWebEngine is not available");
        panel->resize(400, 600);
        panel->show();

        if (!panel->isChatPageLoaded()) {
            QSignalSpy loaded(panel.get(), &AIChatPanel::chatPageLoaded);
            if (!loaded.wait(40000)) QSKIP("QtWebEngine did not load the chat page (cannot start in this environment)");
        }
        QWebEnginePage *page = panel->webPage();
        QVERIFY(page);

        QCOMPARE(evalJs(page, QStringLiteral("typeof javaBridge")).toString(), QStringLiteral("object"));
        const QStringList expected{"saveImage",   "acceptChanges", "rejectChanges", "copyMarkdown", "copyText",
                                   "setCodeBlockExpanded", "openLink", "toolDecision", "cancelRequest"};
        for (const QString &name : expected)
            QCOMPARE(evalJs(page, QStringLiteral("typeof javaBridge.%1").arg(name)).toString(), QStringLiteral("function"));

        // A call through the shim reaches the C++ ChatBridge (copyText -> clipboard).
        evalJs(page, QStringLiteral("javaBridge.copyText('bridge-works'); 1"));
        QTRY_COMPARE_WITH_TIMEOUT(QGuiApplication::clipboard()->text(), QStringLiteral("bridge-works"), 10000);
    }
};

QTEST_APPLESS_MAIN(WebEngineSmokeTest)
#include "test_webengine_smoke.moc"
