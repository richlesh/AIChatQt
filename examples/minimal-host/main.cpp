// Minimal host: a text editor with an AI chat panel docked beside it.
//   minimal-host --selftest   builds the panel, waits for the chat page, exits 0 (AICHAT_NO_WEBENGINE=1 honored).
#include "aichat/ChatModel.h"
#include "aichat/GenericVendorConfig.h"
#include "aichat/ui/AIChatPanel.h"

#include <QApplication>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QSplitter>
#include <QTextStream>
#include <QTimer>

using aichat::DocumentEditor;
using aichat::ui::AIChatPanel;

// Adapts a QPlainTextEdit to the chat's DocumentEditor interface (GUI thread only).
class EditorAdapter : public DocumentEditor {
public:
    explicit EditorAdapter(QPlainTextEdit *e) : m_edit(e) {}
    QString text() const override { return m_edit->toPlainText(); }
    void setText(const QString &t) override { m_edit->setPlainText(t); }

private:
    QPlainTextEdit *m_edit;
};

int main(int argc, char **argv) {
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);   // before QApplication; needed by WebEngine
    QApplication app(argc, argv);
    const bool selftest = app.arguments().contains(QStringLiteral("--selftest"));

    aichat::GenericVendorConfig::applyTrustStore();   // early: custom trust store for all HTTPS calls

    QMainWindow window;
    auto *edit = new QPlainTextEdit(QStringLiteral("# Notes\n\nHello from the host editor.\n"));
    EditorAdapter adapter(edit);

    AIChatPanel *panel = AIChatPanel::Builder()
        .editor(&adapter)
        .contentType(QStringLiteral("Markdown"))
        .systemPrompt(QStringLiteral("You help the user edit a Markdown document."))
        .contextProvider(QStringLiteral("Selection"), [edit]() { return edit->textCursor().selectedText(); })
        .build();
    if (!panel) return 2;

    auto *split = new QSplitter;
    split->addWidget(edit);
    split->addWidget(panel);
    window.setCentralWidget(split);
    window.resize(1000, 640);
    window.show();

    QTextStream out(stdout);   // outlives the selftest lambdas
    if (selftest) {
        QTimer::singleShot(60000, &app, [&]() {
            out << "selftest: timeout\n";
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
                out << "selftest: ok (web view)\n";
                out.flush();
                QCoreApplication::exit(0);
            });
        }
    }
    return app.exec();
}
