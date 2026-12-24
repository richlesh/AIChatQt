// (c) 2026 Glowing Cat Software
#include "aichat/ui/FallbackChatView.h"

#include "aichat/ChatHtmlRenderer.h"
#include "aichat/ui/UiStrings.h"

#include <QAbstractTextDocumentLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollBar>
#include <QTextBrowser>
#include <QTextDocument>
#include <QVBoxLayout>
#include <cmath>

namespace aichat::ui {

namespace {

/// Read-only wrapped text whose height follows its content.
QTextBrowser *makeText(const QString &text, const QFont &font, const QString &background) {
    auto *tb = new QTextBrowser;
    tb->setObjectName(QStringLiteral("aichat.fallback.text"));
    tb->setFont(font);
    tb->setPlainText(text);
    tb->setFrameShape(QFrame::NoFrame);
    tb->setOpenLinks(false);
    tb->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tb->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tb->setLineWrapMode(QTextEdit::WidgetWidth);
    tb->document()->setDocumentMargin(8);
    tb->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    if (!background.isEmpty())
        tb->setStyleSheet(QStringLiteral("QTextBrowser{background:%1;}").arg(background));
    auto fit = [tb]() {
        const int h = int(std::ceil(tb->document()->size().height())) + 2 * tb->frameWidth();
        tb->setFixedHeight(qMax(h, 24));
    };
    QObject::connect(tb->document()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged, tb, fit);
    fit();
    return tb;
}

QPushButton *makeButton(const QString &text, const QString &color, const QString &objectName) {
    auto *b = new QPushButton(text);
    b->setObjectName(objectName);
    if (!color.isEmpty())
        b->setStyleSheet(QStringLiteral("QPushButton{background:%1;color:white;border:none;padding:4px 10px;}").arg(color));
    return b;
}

QString toolBackground(ToolState s) {
    switch (s) {
    case ToolState::Done: return QStringLiteral("#E3F2FD");
    case ToolState::Denied: return QStringLiteral("#FDE8E8");
    default: return QStringLiteral("#E8F5E9");
    }
}

}  // namespace

FallbackChatView::FallbackChatView(QWidget *parent) : QScrollArea(parent) {
    setObjectName(QStringLiteral("aichat.fallback"));
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);
    verticalScrollBar()->setSingleStep(16);
    m_dotsTimer.setInterval(600);
    connect(&m_dotsTimer, &QTimer::timeout, this, [this]() {
        if (!m_thinkingLabel) return;
        m_dots = (m_dots % 3) + 1;
        QString t = strings::thinking();
        t.replace(QStringLiteral("..."), QString(m_dots, QLatin1Char('.')));
        m_thinkingLabel->setText(t);
    });
}

void FallbackChatView::render(const QList<ChatEntry> &entries, bool thinking, const QFont &chatFont, const QFont &codeFont,
                              bool scrollToBottom) {
    // Keep the reading position unless the caller forces a jump (Java syncChat follows only when near the bottom).
    const int oldValue = verticalScrollBar()->value();
    const bool wasNearBottom = oldValue >= verticalScrollBar()->maximum() - 40;
    const bool hadContent = widget() != nullptr;
    // Replace the whole content. The old widget is deleted later: a button of it may be on the call stack.
    if (QWidget *old = takeWidget()) {
        old->hide();
        old->deleteLater();
    }
    auto *content = new QWidget;
    content->setObjectName(QStringLiteral("aichat.fallback.content"));
    content->setStyleSheet(QStringLiteral("#aichat\\.fallback\\.content{background:white;}"));
    auto *col = new QVBoxLayout(content);
    col->setContentsMargins(4, 4, 4, 4);
    col->setSpacing(4);

    for (int i = 0; i < entries.size(); ++i) {
        const ChatEntry &e = entries.at(i);
        if (e.isTool()) {
            auto *card = new QFrame;
            card->setObjectName(QStringLiteral("aichat.fallback.tool"));
            const QString bg = toolBackground(e.toolState);
            card->setStyleSheet(QStringLiteral("QFrame#aichat\\.fallback\\.tool{background:%1;border:1px solid #888;}").arg(bg));
            auto *cl = new QVBoxLayout(card);
            cl->setContentsMargins(8, 6, 8, 6);
            const QString icon = e.toolState == ToolState::Done     ? QStringLiteral("\u2713 ")
                                 : e.toolState == ToolState::Denied ? QStringLiteral("\u2717 ")
                                                                    : QStringLiteral("\u26A1 ");
            auto *header = new QLabel(icon + e.toolName);
            QFont hf = header->font();
            hf.setBold(true);
            header->setFont(hf);
            cl->addWidget(header);
            QString body = e.argsDisplay;
            if (e.toolState == ToolState::Done && !e.toolResult.isNull()) {
                const QString r = e.toolResult.size() > 3000 ? e.toolResult.left(3000) + QStringLiteral("\n\u2026") : e.toolResult;
                body += QStringLiteral("\n\n") + r;
            } else if (e.toolState == ToolState::Denied) {
                body += QStringLiteral("\n\n") + strings::toolDenied();
            } else if (e.toolState == ToolState::Running) {
                body += QStringLiteral("\n\n") + strings::toolRunning();
            }
            auto *text = makeText(body, codeFont, QStringLiteral("transparent"));
            cl->addWidget(text);
            if (e.toolState == ToolState::Pending) {
                auto *btns = new QHBoxLayout;
                struct Def { QString label; QString color; QString name; ToolDecision d; };
                const Def defs[] = {
                    {strings::toolAllow(), QStringLiteral("#27AE60"), QStringLiteral("aichat.tool.allow"), ToolDecision::Allow},
                    {strings::toolAlways(), QStringLiteral("#2471A3"), QStringLiteral("aichat.tool.always"), ToolDecision::Always},
                    {strings::toolDeny(), QStringLiteral("#C0392B"), QStringLiteral("aichat.tool.deny"), ToolDecision::Deny}};
                for (const Def &d : defs) {
                    QPushButton *b = makeButton(d.label, d.color, d.name);
                    const ToolDecision dec = d.d;
                    connect(b, &QPushButton::clicked, this, [this, i, dec]() { emit toolDecisionRequested(i, dec); });
                    btns->addWidget(b);
                }
                btns->addStretch(1);
                cl->addLayout(btns);
            }
            col->addWidget(card);
            continue;
        }

        QString display = (e.isApproval && e.markdown.isEmpty()) ? strings::proposedChanges() : e.markdown;
        if (e.isApproval && !e.diff.isNull()) display += ChatHtmlRenderer::buildChangePreviewText(e.diff);
        const bool user = e.role == QLatin1String("user");
        auto *row = new QWidget;
        row->setObjectName(QStringLiteral("aichat.fallback.row"));
        auto *rl = new QVBoxLayout(row);
        rl->setContentsMargins(0, 0, 0, 0);
        rl->setSpacing(0);
        rl->addWidget(makeText(display, chatFont, user ? QStringLiteral("#E8F5E9") : QStringLiteral("#E3F2FD")));
        if (e.isApproval && e.accepted) {
            auto *l = new QLabel(strings::changesAccepted());
            l->setStyleSheet(QStringLiteral("color:#2E7D32;"));
            l->setContentsMargins(8, 2, 0, 2);
            rl->addWidget(l);
        } else if (e.isApproval && e.rejected) {
            auto *l = new QLabel(strings::changesRejected());
            l->setStyleSheet(QStringLiteral("color:#C62828;"));
            l->setContentsMargins(8, 2, 0, 2);
            rl->addWidget(l);
        } else if (e.isApproval) {
            auto *btns = new QHBoxLayout;
            QPushButton *acceptBtn = new QPushButton(strings::accept());
            acceptBtn->setObjectName(QStringLiteral("aichat.accept"));
            QPushButton *rejectBtn = new QPushButton(strings::reject());
            rejectBtn->setObjectName(QStringLiteral("aichat.reject"));
            connect(acceptBtn, &QPushButton::clicked, this, [this, i]() { emit acceptRequested(i); });
            connect(rejectBtn, &QPushButton::clicked, this, [this, i]() { emit rejectRequested(i); });
            btns->addWidget(acceptBtn);
            btns->addWidget(rejectBtn);
            btns->addStretch(1);
            rl->addLayout(btns);
        }
        col->addWidget(row);
    }

    m_thinkingLabel = nullptr;
    if (thinking) {
        auto *row = new QWidget;
        row->setObjectName(QStringLiteral("aichat.fallback.thinking"));
        auto *hl = new QHBoxLayout(row);
        hl->setContentsMargins(4, 4, 4, 4);
        auto *label = new QLabel(strings::thinking());
        QFont f = chatFont;
        f.setItalic(true);
        label->setFont(f);
        hl->addWidget(label);
        auto *cancelBtn = new QPushButton(QStringLiteral("\u2715"));
        cancelBtn->setObjectName(QStringLiteral("aichat.cancel"));
        cancelBtn->setToolTip(strings::cancel());
        cancelBtn->setFlat(true);
        cancelBtn->setCursor(Qt::PointingHandCursor);
        cancelBtn->setStyleSheet(QStringLiteral("QPushButton{color:#CC0000;font-weight:bold;font-size:20px;border:none;}"));
        connect(cancelBtn, &QPushButton::clicked, this, [this]() { emit cancelRequested(); });
        hl->addWidget(cancelBtn);
        hl->addStretch(1);
        col->addWidget(row);
        m_thinkingLabel = label;
        m_dots = 3;
        if (!m_dotsTimer.isActive()) m_dotsTimer.start();
    } else {
        m_dotsTimer.stop();
    }
    col->addStretch(1);
    setWidget(content);

    if (scrollToBottom || !hadContent || wasNearBottom) {
        QTimer::singleShot(0, this, [this]() { verticalScrollBar()->setValue(verticalScrollBar()->maximum()); });
    } else {
        QTimer::singleShot(0, this, [this, oldValue]() { verticalScrollBar()->setValue(oldValue); });
    }
}

}  // namespace aichat::ui
