// (c) 2026 Glowing Cat Software
// aichat-app: demo host (see AppHost.h): Markdown editor with New/Open/Save, Improve Writing (AI),
// dark mode, context provider, prompt-nag reminder and the chat panel docked on the right.
//   aichat-app --selftest   shows the window, waits for the chat page, checks window.javaBridge, exits.
#include "AppHost.h"

#include <QApplication>
#include <QTextStream>
#include <QTimer>
#include <QWebEnginePage>

using namespace aichat;
using namespace aichat::ui;

int main(int argc, char **argv) {
    Q_INIT_RESOURCE(app);
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication app(argc, argv);
    const bool selftest = app.arguments().contains(QStringLiteral("--selftest"));

    GenericVendorConfig::applyTrustStore();

    apphost::AppWindow w;
    w.show();

    QTextStream out(stdout);
    if (selftest) {
        AIChatPanel *panel = w.panel();
        QTimer::singleShot(60000, &app, [&]() {
            out << "selftest: timeout waiting for the chat page\n";
            out.flush();
            QCoreApplication::exit(3);
        });
        if (!panel->usesWebView()) {
            QTimer::singleShot(0, &app, [&]() {
                out << "selftest: ok (fallback view)\n";
                out.flush();
                QCoreApplication::exit(0);
            });
        } else {
            QObject::connect(panel, &AIChatPanel::chatPageLoaded, &app, [&]() {
                panel->webPage()->runJavaScript(QStringLiteral("typeof javaBridge"), [&](const QVariant &v) {
                    const bool ok = v.toString() == QLatin1String("object");
                    out << "selftest: " << (ok ? "ok" : "FAILED") << " (typeof javaBridge = " << v.toString() << ")\n";
                    out.flush();
                    QCoreApplication::exit(ok ? 0 : 1);
                });
            });
        }
    }
    return app.exec();
}
