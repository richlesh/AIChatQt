// (c) 2026 Glowing Cat Software
// aichat-app host pieces, header-only so main.cpp and ui/tests/test_app_host.cpp share them.
// Modelled on PurplePlatypus (EditorWindow.java, SelectionScope.java).
#pragma once
#include "aichat/ChatModel.h"
#include "aichat/GenericVendorConfig.h"
#include "aichat/Preferences.h"
#include "aichat/ui/AIChatPanel.h"
#include "aichat/ui/AIChatPreferencesDialog.h"
#include "aichat/ui/UiStrings.h"

#include <QAction>
#include <QCloseEvent>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <functional>
#include <memory>
#include <vector>

namespace apphost {

using aichat::DocumentEditor;

// ---- user-visible strings (single place, English) ----
inline QString appName() { return QStringLiteral("AIChat Demo"); }
inline QString menuNew() { return QStringLiteral("&New"); }
inline QString menuEdit() { return QStringLiteral("&Edit"); }
inline QString menuView() { return QStringLiteral("&View"); }
inline QString menuUndo() { return QStringLiteral("&Undo"); }
inline QString menuRedo() { return QStringLiteral("&Redo"); }
inline QString menuDarkMode() { return QStringLiteral("&Dark Mode"); }
// Messages.properties of PurplePlatypus
inline QString menuImproveWriting() { return QStringLiteral("Improve Writing (AI)"); }
inline QString improveWritingDocument() {
    return QStringLiteral("Improve the writing of this document: fix grammar, spelling, clarity, and flow while "
                          "preserving the original meaning, Markdown structure, code blocks, and links. Return the "
                          "changes as a diff.");
}
inline QString improveWritingSelection() {
    return QStringLiteral("Improve the writing of this text: fix grammar, spelling, clarity, and flow while "
                          "preserving the original meaning and any Markdown formatting. Return the change as a diff.");
}
inline QString improveWritingChanged() {
    return QStringLiteral("The selected text has changed since the request, so the improved text was not applied. "
                          "Select the text and run Improve Writing again.");
}
inline QString documentTruncated() {
    return QStringLiteral("This document is too large to send in full to the LLM.\n"
                          "Only 20,000 characters centered at the caret position are being sent.");
}
inline QString documentTruncatedTitle() { return QStringLiteral("Document Truncated"); }
inline QString registrationTitle() { return QStringLiteral("Registration Reminder"); }
inline QString registrationText() {
    return QStringLiteral("This is a placeholder registration reminder. A real application would remind "
                          "unlicensed users to register here.");
}

constexpr int kMaxContext = 20000;
constexpr int kHalfContext = 10000;

inline int countNewlines(const QString &s, int from, int to) {
    int n = 0;
    for (int i = from; i < to; ++i)
        if (s.at(i) == QLatin1Char('\n')) ++n;
    return n;
}

/// Port of the getContextText() logic of EditorWindow.java. `truncated` (optional) is set when
/// the document was shortened.
inline QString truncateForContext(const QString &full, int caret, bool *truncated = nullptr) {
    if (truncated) *truncated = false;
    if (full.length() <= kMaxContext) return full;
    if (truncated) *truncated = true;
    const int start = qMax(0, caret - kHalfContext);
    const int end = qMin(int(full.length()), caret + kHalfContext);
    QString sb;
    if (start > 0) {
        sb += QStringLiteral("[... ") + QString::number(countNewlines(full, 0, start)) + QStringLiteral(" lines, ")
              + QString::number(start) + QStringLiteral(" characters omitted from beginning ...]\n");
    }
    sb += full.mid(start, end - start);
    if (end < full.length()) {
        sb += QStringLiteral("\n[... ") + QString::number(countNewlines(full, end, full.length()))
              + QStringLiteral(" lines, ") + QString::number(full.length() - end)
              + QStringLiteral(" characters omitted from end ...]");
    }
    return sb;
}

/// Replaces the whole text through a single QTextCursor edit block so QPlainTextEdit undo
/// restores it in one step.
inline void replaceAllUndoable(QPlainTextEdit *edit, const QString &text) {
    QTextCursor c(edit->document());
    c.beginEditBlock();
    c.select(QTextCursor::Document);
    if (text.isEmpty())
        c.removeSelectedText();
    else
        c.insertText(text);
    c.endEditBlock();
    QTextCursor home(edit->document());
    home.setPosition(0);
    edit->setTextCursor(home);
}

/// The editor as the AI's DocumentEditor: long documents are shortened around the caret.
class EditorDocument : public DocumentEditor {
public:
    explicit EditorDocument(QPlainTextEdit *edit) : m_edit(edit) {}
    QString text() const override { return m_edit->toPlainText(); }
    QString filePath() const override { return m_path; }
    void setFilePath(const QString &p) { m_path = p; }
    void setText(const QString &t) override { replaceAllUndoable(m_edit, t); }
    /// Called once each time a document becomes too large (the notice shows once until the
    /// document is short again). Default shows a QMessageBox.
    void setTruncationNotice(std::function<void()> f) { m_notice = std::move(f); }

    QString contextText() const override {
        bool truncated = false;
        const QString r = truncateForContext(m_edit->toPlainText(), m_edit->textCursor().position(), &truncated);
        if (!truncated) {
            m_warned = false;
        } else if (!m_warned) {
            m_warned = true;
            if (m_notice) m_notice();
        }
        return r;
    }

private:
    QPlainTextEdit *m_edit;
    QString m_path;
    mutable bool m_warned = false;
    std::function<void()> m_notice;
};

/// Port of SelectionScope.java: the selected text stands in for the document for one request.
class SelectionScope : public DocumentEditor {
public:
    SelectionScope(QPlainTextEdit *edit, QString path, QString original, int start, std::function<void()> onMismatch)
        : m_edit(edit), m_path(std::move(path)), m_original(std::move(original)), m_start(start),
          m_onMismatch(std::move(onMismatch)) {}

    QString text() const override { return m_original; }
    QString filePath() const override { return m_path; }

    void setText(const QString &rewritten) override {
        const QString doc = m_edit->toPlainText();
        const int at = locate(doc);
        if (at < 0) {
            if (m_onMismatch) m_onMismatch();
            return;
        }
        const QString t = keepEnding(m_original, rewritten);
        QTextCursor c(m_edit->document());
        c.beginEditBlock();
        c.setPosition(at);
        c.setPosition(at + int(m_original.length()), QTextCursor::KeepAnchor);
        if (t.isEmpty())
            c.removeSelectedText();
        else
            c.insertText(t);
        c.endEditBlock();
        QTextCursor sel(m_edit->document());
        sel.setPosition(at);
        sel.setPosition(at + int(t.length()), QTextCursor::KeepAnchor);
        m_edit->setTextCursor(sel);
    }

    static QString keepEnding(const QString &original, const QString &rewritten) {
        const bool wants = original.endsWith(QLatin1Char('\n'));
        const bool has = rewritten.endsWith(QLatin1Char('\n'));
        if (wants && !has) return rewritten + QLatin1Char('\n');
        if (!wants && has) {
            QString r = rewritten;
            r.remove(QRegularExpression(QStringLiteral("\n+$")));
            return r;
        }
        return rewritten;
    }

private:
    int locate(const QString &doc) const {
        if (m_start >= 0 && doc.mid(m_start, m_original.length()) == m_original) return m_start;
        const int first = int(doc.indexOf(m_original));
        return first >= 0 && doc.indexOf(m_original, first + 1) < 0 ? first : -1;
    }

    QPlainTextEdit *m_edit;
    QString m_path;
    QString m_original;
    int m_start;
    std::function<void()> m_onMismatch;
};

/// The demo host window.
class AppWindow : public QMainWindow {
public:
    explicit AppWindow(std::shared_ptr<aichat::LLMClient> client = nullptr, std::shared_ptr<aichat::Preferences> prefs = nullptr)
        : m_edit(new QPlainTextEdit), m_doc(m_edit) {
        setCentralWidget(m_edit);
        resize(1100, 700);
        m_doc.setTruncationNotice([this]() { QMessageBox::information(this, documentTruncatedTitle(), documentTruncated()); });
        connect(m_edit->document(), &QTextDocument::modificationChanged, this, [this](bool m) {
            setWindowModified(m);
            updateTitle();
        });

        QFile prompt(QStringLiteral(":/system_prompt.md"));
        QString systemPrompt;
        if (prompt.open(QIODevice::ReadOnly)) systemPrompt = QString::fromUtf8(prompt.readAll());

        aichat::ui::AIChatPanel::Builder b;
        b.editor(&m_doc).contentType(QStringLiteral("markdown")).systemPrompt(systemPrompt);
        if (client) b.llmClient(client);
        if (prefs) b.preferences(prefs);
        b.onPromptNag([this]() { showRegistrationReminder(); });
        b.contextProvider(QStringLiteral("Word count"), [this]() {
            const QString t = m_edit->toPlainText();
            const auto words = t.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
            return QString::number(words.size()) + QStringLiteral(" words");
        });
        m_panel = b.build(this);
        m_dock = new QDockWidget(this);
        m_dock->setTitleBarWidget(new QWidget);
        m_dock->setWidget(m_panel);
        addDockWidget(Qt::RightDockWidgetArea, m_dock);

        buildMenus();
        updateTitle();
    }

    aichat::ui::AIChatPanel *panel() const { return m_panel; }
    QPlainTextEdit *editor() const { return m_edit; }
    EditorDocument &document() { return m_doc; }
    bool isDirty() const { return m_edit->document()->isModified(); }
    QAction *improveAction() const { return m_improve; }
    QAction *darkModeAction() const { return m_dark; }
    /// Called instead of the QMessageBox when the selection changed under an Improve Writing request.
    void setMismatchNotice(std::function<void()> f) { m_mismatchNotice = std::move(f); }
    void setNagHandler(std::function<void()> f) { m_nagHandler = std::move(f); }
    void setAskSave(std::function<QMessageBox::StandardButton()> f) { m_askSave = std::move(f); }

    // ---- file operations (public so tests can drive them without dialogs) ----
    bool newDocument() {
        if (!maybeSave()) return false;
        replaceAllUndoable(m_edit, QString());
        m_edit->document()->clearUndoRedoStacks();
        m_doc.setFilePath(QString());
        m_edit->document()->setModified(false);
        updateTitle();
        return true;
    }
    bool openFile(const QString &path) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            QMessageBox::warning(this, appName(), f.errorString());
            return false;
        }
        m_edit->setPlainText(QString::fromUtf8(f.readAll()));
        m_edit->document()->clearUndoRedoStacks();
        m_doc.setFilePath(path);
        m_edit->document()->setModified(false);
        updateTitle();
        return true;
    }
    bool saveTo(const QString &path) {
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            QMessageBox::warning(this, appName(), f.errorString());
            return false;
        }
        f.write(m_edit->toPlainText().toUtf8());
        m_doc.setFilePath(path);
        m_edit->document()->setModified(false);
        updateTitle();
        return true;
    }
    bool save(bool as) {
        QString path = m_doc.filePath();
        if (as || path.isEmpty()) {
            path = QFileDialog::getSaveFileName(this, QString(), path, QStringLiteral("Markdown (*.md *.markdown);;All files (*)"));
        }
        return !path.isEmpty() && saveTo(path);
    }
    /// True if it is fine to discard the current document (saved, or the user chose to discard).
    bool maybeSave() {
        if (!isDirty()) return true;
        QMessageBox::StandardButton r = m_askSave ? m_askSave() : defaultAskSave();
        if (r == QMessageBox::Save) return save(false);
        return r == QMessageBox::Discard;
    }

    /// Edit > Improve Writing (AI).
    void improveWriting() {
        if (!m_panel) return;
        m_dock->show();
        m_toggleAi->setChecked(true);
        const QTextCursor c = m_edit->textCursor();
        const int s = c.selectionStart();
        const int e = c.selectionEnd();
        if (s == e) {
            m_panel->submitPrompt(improveWritingDocument());
            return;
        }
        auto scope = std::make_shared<SelectionScope>(m_edit, m_doc.filePath(), c.selectedText().replace(QChar(0x2029), QLatin1Char('\n')), s,
                                                      [this]() {
                                                          if (m_mismatchNotice)
                                                              m_mismatchNotice();
                                                          else
                                                              QMessageBox::warning(this, menuImproveWriting(), improveWritingChanged());
                                                      });
        m_scopes.push_back(scope);  // the session holds a raw pointer; keep it alive with the window
        m_panel->submitPrompt(improveWritingSelection(), scope.get());
    }

    void setDark(bool dark) {
        m_dark->setChecked(dark);
        m_panel->setDarkMode(dark);
        m_edit->setStyleSheet(dark ? QStringLiteral("QPlainTextEdit { background: #1e1e1e; color: #e0e0e0; }") : QString());
    }

protected:
    void closeEvent(QCloseEvent *e) override {
        if (maybeSave())
            e->accept();
        else
            e->ignore();
    }

private:
    QMessageBox::StandardButton defaultAskSave() {
        return QMessageBox::question(this, appName(), QStringLiteral("Save changes to the document?"),
                                     QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    }
    void updateTitle() {
        const QString name = m_doc.filePath().isEmpty() ? QStringLiteral("Untitled") : QFileInfo(m_doc.filePath()).fileName();
        setWindowTitle(name + QStringLiteral("[*] - ") + appName());
    }
    void showRegistrationReminder() {
        if (m_nagHandler) {
            m_nagHandler();
            return;
        }
        auto *box = new QMessageBox(QMessageBox::Information, registrationTitle(), registrationText(), QMessageBox::Ok, this);
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->setWindowModality(Qt::NonModal);
        box->show();
    }
    void buildMenus() {
        QMenu *file = menuBar()->addMenu(aichat::ui::strings::appFile());
        file->addAction(menuNew(), QKeySequence::New, this, [this]() { newDocument(); });
        file->addAction(aichat::ui::strings::appOpen(), QKeySequence::Open, this, [this]() {
            if (!maybeSave()) return;
            const QString p = QFileDialog::getOpenFileName(this, QString(), QString(), QStringLiteral("Markdown (*.md *.markdown *.txt);;All files (*)"));
            if (!p.isEmpty()) openFile(p);
        });
        file->addAction(aichat::ui::strings::appSave(), QKeySequence::Save, this, [this]() { save(false); });
        file->addAction(aichat::ui::strings::appSaveAs(), QKeySequence::SaveAs, this, [this]() { save(true); });

        QMenu *edit = menuBar()->addMenu(menuEdit());
        edit->addAction(menuUndo(), QKeySequence::Undo, m_edit, &QPlainTextEdit::undo);
        edit->addAction(menuRedo(), QKeySequence::Redo, m_edit, &QPlainTextEdit::redo);
        edit->addSeparator();
        m_improve = edit->addAction(menuImproveWriting(), this, [this]() { improveWriting(); });
        m_improve->setShortcut(QKeySequence(Qt::ALT | Qt::CTRL | Qt::Key_I));  // Option+Cmd+I on macOS, Ctrl+Alt+I elsewhere

        QMenu *view = menuBar()->addMenu(menuView());
        m_dark = view->addAction(menuDarkMode());
        m_dark->setCheckable(true);
        connect(m_dark, &QAction::toggled, this, [this](bool on) { setDark(on); });

        QMenu *help = menuBar()->addMenu(aichat::ui::strings::appHelp());
        m_toggleAi = help->addAction(aichat::ui::strings::appAiAssistant());
        m_toggleAi->setCheckable(true);
        m_toggleAi->setChecked(true);
        connect(m_toggleAi, &QAction::toggled, m_dock, &QWidget::setVisible);
        help->addAction(aichat::ui::strings::appAiSettings(), this, [this]() {
            const auto shared = m_panel->session()->preferences();
            aichat::ui::AIChatPreferencesDialog dlg(*shared, nullptr, this);
            if (dlg.exec() == QDialog::Accepted) {
                // The dialog saved to the file; refreshPreferences() keeps the in-memory object (Java),
                // so hand it the new values here.
                *shared = aichat::Preferences::load();
                m_panel->refreshPreferences();
                m_panel->updateFont();
            }
        });
    }

    QPlainTextEdit *m_edit;
    EditorDocument m_doc;
    aichat::ui::AIChatPanel *m_panel = nullptr;
    QDockWidget *m_dock = nullptr;
    QAction *m_improve = nullptr;
    QAction *m_dark = nullptr;
    QAction *m_toggleAi = nullptr;
    std::vector<std::shared_ptr<SelectionScope>> m_scopes;
    std::function<void()> m_mismatchNotice;
    std::function<void()> m_nagHandler;
    std::function<QMessageBox::StandardButton()> m_askSave;
};

}  // namespace apphost
