// (c) 2026 Glowing Cat Software
// aichat-app: a minimal host window for manual testing of the chat panel: a plain-text document
// editor with Open/Save and the chat panel docked on the right.
//   aichat-app --selftest   shows the window, waits for the chat page, checks window.javaBridge, exits.
#include "aichat/ChatModel.h"
#include "aichat/GenericVendorConfig.h"
#include "aichat/Preferences.h"
#include "aichat/ui/AIChatPanel.h"
#include "aichat/ui/AIChatPreferencesDialog.h"
#include "aichat/ui/UiStrings.h"

#include <QAction>
#include <QApplication>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QMainWindow>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QTextStream>
#include <QTimer>
#include <QWebEnginePage>

using namespace aichat;
using namespace aichat::ui;

namespace {

class PlainTextDocument : public DocumentEditor {
public:
    explicit PlainTextDocument(QPlainTextEdit *edit) : m_edit(edit) {}
    QString text() const override { return m_edit->toPlainText(); }
    void setText(const QString &t) override { m_edit->setPlainText(t); }
    QString filePath() const override { return m_path; }
    void setFilePath(const QString &p) { m_path = p; }

private:
    QPlainTextEdit *m_edit;
    QString m_path;
};

class MainWindow : public QMainWindow {
public:
    MainWindow() : m_edit(new QPlainTextEdit), m_doc(m_edit) {
        setWindowTitle(QStringLiteral("AIChat"));
        setCentralWidget(m_edit);
        resize(1100, 700);

        QMenu *file = menuBar()->addMenu(strings::appFile());
        file->addAction(strings::appOpen(), QKeySequence::Open, this, [this]() { open(); });
        file->addAction(strings::appSave(), QKeySequence::Save, this, [this]() { save(false); });
        file->addAction(strings::appSaveAs(), QKeySequence::SaveAs, this, [this]() { save(true); });

        m_panel = AIChatPanel::Builder().editor(&m_doc).contentType(QStringLiteral("text")).build(this);
        auto *dock = new QDockWidget(this);
        dock->setTitleBarWidget(new QWidget);
        dock->setWidget(m_panel);
        addDockWidget(Qt::RightDockWidgetArea, dock);

        QMenu *help = menuBar()->addMenu(strings::appHelp());
        QAction *toggle = help->addAction(strings::appAiAssistant());
        toggle->setCheckable(true);
        toggle->setChecked(true);
        connect(toggle, &QAction::toggled, dock, &QWidget::setVisible);
        help->addAction(strings::appAiSettings(), this, [this]() { openAiSettings(); });
    }

    AIChatPanel *panel() const { return m_panel; }

private:
    void openAiSettings() {
        AIChatPreferencesDialog dlg(Preferences::load(), nullptr, this);
        if (dlg.exec() == QDialog::Accepted) {
            m_panel->refreshPreferences();  // reloads the saved preferences, resets the client, updates fonts
            m_panel->updateFont();
        }
    }
    void open() {
        const QString path = QFileDialog::getOpenFileName(this);
        if (path.isEmpty()) return;
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            QMessageBox::warning(this, windowTitle(), f.errorString());
            return;
        }
        m_edit->setPlainText(QString::fromUtf8(f.readAll()));
        m_doc.setFilePath(path);
    }
    void save(bool as) {
        QString path = m_doc.filePath();
        if (as || path.isEmpty()) path = QFileDialog::getSaveFileName(this);
        if (path.isEmpty()) return;
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            QMessageBox::warning(this, windowTitle(), f.errorString());
            return;
        }
        f.write(m_edit->toPlainText().toUtf8());
        m_doc.setFilePath(path);
    }

    QPlainTextEdit *m_edit;
    PlainTextDocument m_doc;
    AIChatPanel *m_panel = nullptr;
};

}  // namespace

int main(int argc, char **argv) {
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication app(argc, argv);
    const bool selftest = app.arguments().contains(QStringLiteral("--selftest"));

    GenericVendorConfig::applyTrustStore();

    MainWindow w;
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
