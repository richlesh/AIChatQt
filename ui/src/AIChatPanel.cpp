// (c) 2026 Glowing Cat Software
#include "aichat/ui/AIChatPanel.h"

#include "aichat/ChatHtmlRenderer.h"
#include "aichat/ConfigPaths.h"
#include "aichat/I18n.h"
#include "aichat/GenericClient.h"
#include "aichat/ui/ChatBridge.h"
#include "aichat/ui/FallbackChatView.h"
#include "aichat/ui/LightboxSaver.h"
#include "aichat/ui/UiStrings.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFontDatabase>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMetaObject>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextEdit>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>
#include "aichat/ui/QtGlyphProvider.h"
#include <QWebEngineSettings>
#include <QWebEngineView>
#include "aichat/ui/WebEngineBundleGuard.h"
#include <QJsonArray>
#include <QJsonDocument>

static void initUiResources() { Q_INIT_RESOURCE(aichat_ui); }

namespace aichat::ui {

namespace {

void installFontPredicate() {
    static bool done = false;
    if (done) return;
    done = true;
    Preferences::setFontExistsPredicate([](const QString &family) {
        return QFontDatabase::families().contains(family, Qt::CaseInsensitive);
    });
}

QString readResource(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll());
}

bool colorsEmpty(const ChatColors &c) {
    return c.userPromptColor.isEmpty() && c.userTextColor.isEmpty() && c.aiResponseColor.isEmpty() &&
           c.aiTextColor.isEmpty();
}

QFont makeFont(const QString &family, int size) {
    QFont f(family);
    f.setPointSize(qMax(size, 6));
    return f;
}

void setClipboardText(const QString &text) {
    if (QClipboard *cb = QGuiApplication::clipboard()) cb->setText(text);
}

}  // namespace

/// The chat page. Link clicks are handed to the host (never navigated); pop-ups are refused.
class ChatPage : public QWebEnginePage {
    Q_OBJECT
public:
    ChatPage(AIChatPanel *panel, QObject *parent) : QWebEnginePage(parent), m_panel(panel) {}

protected:
    bool acceptNavigationRequest(const QUrl &url, NavigationType type, bool isMainFrame) override {
        if (type == NavigationTypeLinkClicked && isMainFrame) {
            if (m_panel) QTimer::singleShot(0, m_panel, [p = m_panel, u = url.toString()]() { p->handleOpenLink(u); });
            return false;
        }
        return true;
    }
    QWebEnginePage *createWindow(WebWindowType) override { return nullptr; }

private:
    QPointer<AIChatPanel> m_panel;
};

class AIChatPanel::Impl {
public:
    QPlainTextEdit *input = nullptr;
    QPushButton *sendBtn = nullptr;
    QPushButton *clearBtn = nullptr;
    QLabel *status = nullptr;
    QLabel *folder = nullptr;
    QTimer folderTimer;

    QWebEngineView *view = nullptr;
    ChatPage *page = nullptr;
    QWebChannel *channel = nullptr;
    ChatBridge *bridge = nullptr;
    FallbackChatView *fallback = nullptr;

    ChatHtmlRenderer renderer;
    QMap<QString, bool> codeBlockExpanded;
    QString loadedShellKey;
    bool renderPending = false;
    bool scrollNext = false;
    bool everLoaded = false;
    QVBoxLayout *col = nullptr;
    bool dark = false;
    ChatColors hostColors;
    std::function<void()> nag;
    DocumentEditor *pendingScope = nullptr;
    QPointer<QDialog> indexDialog;
};

AIChatPanel *AIChatPanel::Builder::build(QWidget *parent) const {
    if (!m_config.editor) return nullptr;
    return new AIChatPanel(*this, parent);
}

AIChatPanel::AIChatPanel(const Builder &b, QWidget *parent) : QWidget(parent), d(new Impl) {
    I18n::installDefaultOnce();   // no-op when the host already called I18n::install()
    initUiResources();
    installFontPredicate();
    QtGlyphProvider::install();
    WebEngineBundleGuard::install();   // macOS: keep QtWebEngineProcess from leaving the bundle unsigned
    d->hostColors = b.m_colors;
    d->nag = b.m_nag;

    std::shared_ptr<Preferences> prefs = b.m_prefs ? b.m_prefs : std::make_shared<Preferences>(Preferences::load());
    ChatSession::Config cfg = b.m_config;
    cfg.onPromptNag = [this]() {
        if (d->nag) d->nag();
    };
    m_session = new ChatSession(cfg, prefs, this);
    if (b.m_client) m_session->setLlmClient(b.m_client);

    // ---- layout
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *box = new QGroupBox(strings::title());
    outer->addWidget(box);
    auto *col = new QVBoxLayout(box);
    d->col = col;
    col->setContentsMargins(4, 4, 4, 4);
    col->setSpacing(2);

    const bool noWeb = qEnvironmentVariableIntValue("AICHAT_NO_WEBENGINE") != 0;
    if (!noWeb) {
        d->view = new QWebEngineView;
        d->view->setObjectName(QStringLiteral("aichat.web"));
        d->page = new ChatPage(this, d->view);
        d->view->setPage(d->page);
        d->view->setContextMenuPolicy(Qt::DefaultContextMenu);
        d->bridge = new ChatBridge(this);
        d->channel = new QWebChannel(d->view);
        d->channel->registerObject(QStringLiteral("chatBridge"), d->bridge);
        d->page->setWebChannel(d->channel);

        QString shim = readResource(QStringLiteral(":/aichat/ui/bridge_shim.js"));
        // JSON array of the bridge method names. (A ternary of two QStringLiteral temporaries
        // inside a QStringBuilder expression here crashed in -O3 builds against Qt 6.12.)
        const QString names = QString::fromUtf8(
            QJsonDocument(QJsonArray::fromStringList(ChatBridge::methodNames())).toJson(QJsonDocument::Compact));
        shim.replace(QStringLiteral("__AICHAT_BRIDGE_METHODS__"), names);
        QWebEngineScript script;
        script.setName(QStringLiteral("aichat-bridge"));
        script.setSourceCode(readResource(QStringLiteral(":/qtwebchannel/qwebchannel.js")) + QLatin1Char('\n') + shim);
        script.setInjectionPoint(QWebEngineScript::DocumentCreation);
        script.setWorldId(QWebEngineScript::MainWorld);
        script.setRunsOnSubFrames(false);
        d->page->scripts().insert(script);

        connect(d->view, &QWebEngineView::loadStarted, this, [this]() { m_loaded = false; });
        connect(d->view, &QWebEngineView::loadFinished, this, [this](bool ok) { onPageLoadFinished(ok); });
        // Java falls back to the Swing renderer when the WebView cannot start.
        connect(d->page, &QWebEnginePage::renderProcessTerminated, this, [this]() { switchToFallback(); });
        col->addWidget(d->view, 1);
        m_usesWebView = true;
    } else {
        connectFallback();
        col->addWidget(d->fallback, 1);
        m_loaded = true;
    }

    // Input row
    d->input = new QPlainTextEdit;
    d->input->setObjectName(QStringLiteral("aichat.input"));
    d->input->setFont(makeFont(prefs->aiFontFamily, prefs->aiFontSize));
    d->input->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    d->input->setFixedHeight(d->input->fontMetrics().lineSpacing() * 3 + 16);
    d->input->installEventFilter(this);
    d->sendBtn = new QPushButton(strings::send());
    d->sendBtn->setObjectName(QStringLiteral("aichat.send"));
    d->clearBtn = new QPushButton(strings::clear());
    d->clearBtn->setObjectName(QStringLiteral("aichat.clear"));
    auto *btnCol = new QVBoxLayout;
    btnCol->setSpacing(2);
    btnCol->addWidget(d->sendBtn);
    btnCol->addWidget(d->clearBtn);
    auto *inputRow = new QHBoxLayout;
    inputRow->setContentsMargins(4, 4, 4, 4);
    inputRow->addWidget(d->input, 1);
    inputRow->addLayout(btnCol);
    col->addLayout(inputRow);

    // Status + folder
    QFont small = font();
    small.setPointSize(10);
    d->status = new QLabel(QStringLiteral(" "));
    d->status->setObjectName(QStringLiteral("aichat.status"));
    d->status->setFont(small);
    d->status->setContentsMargins(4, 2, 4, 2);
    col->addWidget(d->status);
    d->folder = new QLabel(QStringLiteral(" "));
    d->folder->setObjectName(QStringLiteral("aichat.folder"));
    d->folder->setFont(small);
    d->folder->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto *setDir = new QPushButton(strings::folderSet());
    setDir->setObjectName(QStringLiteral("aichat.setDir"));
    setDir->setFont(small);
    auto *folderRow = new QHBoxLayout;
    folderRow->setContentsMargins(4, 0, 4, 2);
    folderRow->addWidget(d->folder, 1);
    folderRow->addWidget(setDir);
    col->addLayout(folderRow);

    // ---- wiring
    connect(d->sendBtn, &QPushButton::clicked, this, [this]() { send(); });
    connect(d->clearBtn, &QPushButton::clicked, this, [this]() {
        d->codeBlockExpanded.clear();
        m_session->clear();
        renderChat();
    });
    connect(setDir, &QPushButton::clicked, this, [this]() { chooseWorkingDir(); });
    connect(m_session, &ChatSession::entriesChanged, this, [this](bool scroll) {
        d->scrollNext = d->scrollNext || scroll;
        renderChat();
    });
    connect(m_session, &ChatSession::busyChanged, this, [this](bool busy) {
        d->sendBtn->setEnabled(!busy);   // Java sendBtn.setEnabled(false) while a request runs
        renderChat();
    });
    connect(m_session, &ChatSession::thinkingChanged, this, [this](bool) { renderChat(); });
    connect(m_session, &ChatSession::statusChanged, this, [this]() { d->status->setText(m_session->statusText()); });
    connect(m_session, &ChatSession::indexingChanged, this, [this](bool on) { updateIndexingDialog(on); });
    connect(m_session, &ChatSession::notice, this, [this](const QString &t, const QString &m) { showNotice(t, m); });

    d->folderTimer.setInterval(1000);
    connect(&d->folderTimer, &QTimer::timeout, this, [this]() { updateFolderLabel(); });
    d->folderTimer.start();

    d->status->setText(m_session->statusText());
    updateFolderLabel();
    if (m_session->isIndexing()) updateIndexingDialog(true);

    // Copy bundled vendor config examples to the Desktop on first run (Java installConfigToDesktop)
    copyGenericConfigExamples(ConfigPaths::homeDir());

    renderChat();
}

AIChatPanel::~AIChatPanel() = default;

QWebEnginePage *AIChatPanel::webPage() const { return d->page; }

ChatStyle AIChatPanel::currentStyle() const {
    const auto prefs = m_session->preferences();
    ChatStyle s;
    s.dark = d->dark;
    s.fontFamily = prefs->aiFontFamily;
    s.fontSize = prefs->aiFontSize;
    s.codeFontFamily = prefs->aiCodeFontFamily;
    s.codeFontSize = prefs->aiCodeFontSize;
    if (!colorsEmpty(d->hostColors)) {
        s.colors = d->hostColors;
    } else {
        s.colors.userPromptColor = prefs->userPromptColor;
        s.colors.userTextColor = prefs->userTextColor;
        s.colors.aiResponseColor = prefs->aiResponseColor;
        s.colors.aiTextColor = prefs->aiTextColor;
    }
    return s;
}

void AIChatPanel::connectFallback() {
    d->fallback = new FallbackChatView;
    connect(d->fallback, &FallbackChatView::acceptRequested, m_session, &ChatSession::acceptChanges);
    connect(d->fallback, &FallbackChatView::rejectRequested, m_session, &ChatSession::rejectChanges);
    connect(d->fallback, &FallbackChatView::toolDecisionRequested, m_session, &ChatSession::toolDecision);
    connect(d->fallback, &FallbackChatView::cancelRequested, m_session, &ChatSession::cancel);
}

void AIChatPanel::switchToFallback() {
    if (!d->view) return;
    QWebEngineView *view = d->view;
    view->disconnect(this);
    d->page->disconnect(this);
    d->view = nullptr;
    d->page = nullptr;
    d->bridge = nullptr;
    d->channel = nullptr;
    d->loadedShellKey.clear();
    d->renderPending = false;
    const int at = d->col->indexOf(view);
    d->col->removeWidget(view);
    view->hide();
    view->deleteLater();
    connectFallback();
    d->col->insertWidget(at < 0 ? 0 : at, d->fallback, 1);
    m_usesWebView = false;
    m_loaded = true;
    d->scrollNext = true;
    renderChat();
    emit chatPageLoaded();
}

void AIChatPanel::renderChat() {
    const auto prefs = m_session->preferences();
    if (d->fallback) {
        d->fallback->render(m_session->entries(), m_session->isThinking(), makeFont(prefs->aiFontFamily, prefs->aiFontSize),
                            makeFont(prefs->aiCodeFontFamily, prefs->aiCodeFontSize), d->scrollNext);
        d->scrollNext = false;
        return;
    }
    if (!d->view) return;
    const ChatStyle style = currentStyle();
    const QString key = ChatHtmlRenderer::shellKey(style);
    if (key == d->loadedShellKey) {
        if (m_loaded) {
            const QString script = d->renderer.buildSyncScript(style, m_session->entries(), m_session->isThinking(), d->scrollNext,
                                                               d->codeBlockExpanded);
            d->scrollNext = false;
            d->page->runJavaScript(script);
        } else {
            d->renderPending = true;  // applied when the load finishes
        }
        return;
    }
    // New shell (first render, or theme/fonts/colors changed): load the page frame, then sync the rows.
    d->page->setBackgroundColor(style.dark ? QColor(0x1e, 0x1e, 0x1e) : QColor(Qt::white));
    m_loaded = false;
    d->loadedShellKey = key;
    d->renderPending = false;
    d->view->setHtml(d->renderer.buildChatHtml(style, {}, false, d->codeBlockExpanded), QUrl(QStringLiteral("qrc:/aichat/web/")));
}

void AIChatPanel::onPageLoadFinished(bool ok) {
    if (!ok) {
        // The very first load failing means the web view cannot show the chat: use the plain view.
        // A later failed load is a superseded/cancelled one; the next successful load re-syncs.
        if (!d->everLoaded) switchToFallback();
        return;
    }
    d->everLoaded = true;
    m_loaded = true;
    d->renderPending = false;
    const ChatStyle style = currentStyle();
    if (d->loadedShellKey == ChatHtmlRenderer::shellKey(style)) {
        // Always bring the page up to date: messages may have changed while it loaded.
        d->page->runJavaScript(d->renderer.buildSyncScript(style, m_session->entries(), m_session->isThinking(),
                                                           d->scrollNext || !m_session->entries().isEmpty(),
                                                           d->codeBlockExpanded));
        d->scrollNext = false;
    }
    emit chatPageLoaded();
}

void AIChatPanel::send() {
    const QString text = d->input->toPlainText();
    bool any = false;   // Java trim(): everything <= U+0020 is blank
    for (const QChar c : text)
        if (c.unicode() > 0x20) { any = true; break; }
    if (!any) return;
    DocumentEditor *scope = d->pendingScope;
    d->pendingScope = nullptr;
    if (m_session->submit(text, scope)) d->input->clear();
}

bool AIChatPanel::eventFilter(QObject *watched, QEvent *event) {
    if (watched == d->input && event->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
            if (ke->modifiers() & Qt::ShiftModifier)
                d->input->insertPlainText(QStringLiteral("\n"));
            else
                send();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void AIChatPanel::updateFolderLabel() {
    const QString text = m_session->folderText();
    if (d->folder->text() != text) {
        d->folder->setText(text);
        const QString dir = m_session->workingDir();
        d->folder->setToolTip(dir);
    }
}

void AIChatPanel::chooseWorkingDir() {
    const QString dir = QFileDialog::getExistingDirectory(this, strings::folderChoose(), m_session->workingDir());
    if (dir.isEmpty()) return;
    m_session->setWorkingDirOverride(QDir(dir).absolutePath());
    updateFolderLabel();
}

void AIChatPanel::updateIndexingDialog(bool indexing) {
    if (!indexing) {
        if (d->indexDialog) {
            d->indexDialog->hide();
            d->indexDialog->deleteLater();
        }
        d->indexDialog = nullptr;
        return;
    }
    if (d->indexDialog) return;
    auto *dlg = new QDialog(window());
    dlg->setWindowTitle(strings::indexingTitle());
    dlg->setModal(false);
    auto *l = new QVBoxLayout(dlg);
    l->setContentsMargins(30, 20, 30, 20);
    l->addWidget(new QLabel(strings::indexingMsg(m_session->preferences()->llmVendor)));
    auto *bar = new QProgressBar;
    bar->setRange(0, 0);
    l->addWidget(bar);
    dlg->show();
    d->indexDialog = dlg;
}

void AIChatPanel::showNotice(const QString &title, const QString &message) {
    auto *mb = new QMessageBox(QMessageBox::Information, title, message, QMessageBox::Ok, window());
    mb->setAttribute(Qt::WA_DeleteOnClose);
    mb->setWindowModality(Qt::NonModal);
    mb->show();
}

bool AIChatPanel::isChatFocusOwner() const {
    QWidget *f = QApplication::focusWidget();
    return f && (f == this || isAncestorOf(f));
}

bool AIChatPanel::copySelection() {
    QWidget *f = QApplication::focusWidget();
    if (!f || !(f == this || isAncestorOf(f))) return false;
    if (auto *te = qobject_cast<QTextEdit *>(f)) {
        if (!te->textCursor().hasSelection()) return false;
        te->copy();
        return true;
    }
    if (auto *pe = qobject_cast<QPlainTextEdit *>(f)) {
        if (!pe->textCursor().hasSelection()) return false;
        pe->copy();
        return true;
    }
    if (auto *le = qobject_cast<QLineEdit *>(f)) {
        if (!le->hasSelectedText()) return false;
        le->copy();
        return true;
    }
    if (d->view && (f == d->view || d->view->isAncestorOf(f))) {
        if (!d->page->hasSelection()) return false;
        d->page->triggerAction(QWebEnginePage::Copy);
        return true;
    }
    return false;
}

void AIChatPanel::submitPrompt(const QString &prompt, DocumentEditor *scope) {
    if (prompt.trimmed().isEmpty()) return;
    QMetaObject::invokeMethod(
        this,
        [this, prompt, scope]() {
            if (m_session->isBusy() || m_session->isIndexing()) return;  // keep the user's draft; the send would be ignored
            d->pendingScope = scope;
            d->input->setPlainText(prompt);
            send();
        },
        Qt::QueuedConnection);
}

void AIChatPanel::setLlmClient(std::shared_ptr<LLMClient> client) { m_session->setLlmClient(std::move(client)); }

void AIChatPanel::refreshPreferences() {
    m_session->refreshPreferences();
    updateFont();
}

void AIChatPanel::setPromptNagCallback(std::function<void()> callback) { d->nag = std::move(callback); }

void AIChatPanel::setChatColors(const ChatColors &colors) {
    d->hostColors = colors;
    renderChat();
}

void AIChatPanel::setDarkMode(bool dark) {
    d->dark = dark;
    renderChat();
}

void AIChatPanel::updateFont() {
    const auto prefs = m_session->preferences();
    d->input->setFont(makeFont(prefs->aiFontFamily, prefs->aiFontSize));
    renderChat();
}

// ---- bridge handlers

void AIChatPanel::handleSaveImage(const QString &kind, const QString &data, const QString &name) {
    LightboxSaver::save(this, kind, data, name);
}

void AIChatPanel::handleCopyMarkdown(int index) {
    const QString md = m_session->copyText(index);
    if (!md.isNull()) setClipboardText(md);
}

void AIChatPanel::handleCopyText(const QString &text) {
    if (!text.isNull()) setClipboardText(text);
}

void AIChatPanel::handleSetCodeBlockExpanded(const QString &key, bool expanded) {
    static const QRegularExpression keyRe(QStringLiteral("\\A\\d+:\\d+\\z"));
    if (!keyRe.match(key).hasMatch()) return;
    d->codeBlockExpanded.insert(key, expanded);
}

void AIChatPanel::handleOpenLink(const QString &url) {
    const QUrl u(url.trimmed(), QUrl::StrictMode);
    if (!u.isValid()) return;
    const QString scheme = u.scheme().toLower();
    if (scheme == QLatin1String("http") || scheme == QLatin1String("https") || scheme == QLatin1String("mailto"))
        QDesktopServices::openUrl(u);
}

void AIChatPanel::handleToolDecision(int index, const QString &decision) {
    if (decision == QLatin1String("allow"))
        m_session->toolDecision(index, ToolDecision::Allow);
    else if (decision == QLatin1String("always"))
        m_session->toolDecision(index, ToolDecision::Always);
    else if (decision == QLatin1String("deny"))
        m_session->toolDecision(index, ToolDecision::Deny);
}

// ---- ChatBridge

ChatBridge::ChatBridge(AIChatPanel *panel) : QObject(panel), m_panel(panel) {}

QStringList ChatBridge::methodNames() {
    return {QStringLiteral("saveImage"),          QStringLiteral("acceptChanges"), QStringLiteral("rejectChanges"),
            QStringLiteral("copyMarkdown"),       QStringLiteral("copyText"),      QStringLiteral("setCodeBlockExpanded"),
            QStringLiteral("openLink"),           QStringLiteral("toolDecision"),  QStringLiteral("cancelRequest")};
}

void ChatBridge::saveImage(const QString &kind, const QString &data, const QString &suggestedName) {
    QTimer::singleShot(0, this, [p = m_panel, kind, data, suggestedName]() {
        if (p) p->handleSaveImage(kind, data, suggestedName);
    });
}

void ChatBridge::acceptChanges(int index) {
    QTimer::singleShot(0, this, [p = m_panel, index]() {
        if (p) p->session()->acceptChanges(index);
    });
}

void ChatBridge::rejectChanges(int index) {
    QTimer::singleShot(0, this, [p = m_panel, index]() {
        if (p) p->session()->rejectChanges(index);
    });
}

void ChatBridge::copyMarkdown(int index) {
    QTimer::singleShot(0, this, [p = m_panel, index]() {
        if (p) p->handleCopyMarkdown(index);
    });
}

void ChatBridge::copyText(const QString &text) {
    QTimer::singleShot(0, this, [p = m_panel, text]() {
        if (p) p->handleCopyText(text);
    });
}

void ChatBridge::setCodeBlockExpanded(const QString &key, bool expanded) {
    // Java updates the map immediately (no invokeLater).
    if (m_panel) m_panel->handleSetCodeBlockExpanded(key, expanded);
}

void ChatBridge::openLink(const QString &url) {
    QTimer::singleShot(0, this, [p = m_panel, url]() {
        if (p) p->handleOpenLink(url);
    });
}

void ChatBridge::toolDecision(int index, const QString &decision) {
    QTimer::singleShot(0, this, [p = m_panel, index, decision]() {
        if (p) p->handleToolDecision(index, decision);
    });
}

void ChatBridge::cancelRequest() {
    QTimer::singleShot(0, this, [p = m_panel]() {
        if (p) p->session()->cancel();
    });
}

}  // namespace aichat::ui

#include "AIChatPanel.moc"
