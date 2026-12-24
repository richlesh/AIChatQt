// (c) 2026 Glowing Cat Software
#include "aichat/ui/AIChatPreferencesDialog.h"

#include "aichat/GenericVendorConfig.h"
#include "aichat/HttpClient.h"
#include "aichat/I18n.h"
#include "aichat/LLMClientFactory.h"
#include "aichat/VendorRegistry.h"
#include "aichat/ui/ColorSwatchButton.h"
#include "aichat/ui/GenericVendorDialog.h"
#include "aichat/ui/UiStrings.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QFontDatabase>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMetaObject>
#include <QPushButton>
#include <QRegularExpression>
#include <QUrl>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

namespace aichat::ui {

namespace {

const int kFontSizes[] = {8, 9, 10, 11, 12, 13, 14, 16, 18, 20, 22, 24, 28, 32, 36};

QColor parseColor(const QString &hex) {
    const QColor c(hex);
    return c.isValid() ? c : QColor(QStringLiteral("#808080"));
}

void fillSizes(QComboBox *combo, int current) {
    for (int s : kFontSizes) combo->addItem(QString::number(s), s);
    int idx = combo->findData(current);
    if (idx < 0) {  // a size outside the list (hand-edited file): keep it selectable
        int pos = 0;
        while (pos < combo->count() && combo->itemData(pos).toInt() < current) ++pos;
        combo->insertItem(pos, QString::number(current), current);
        idx = pos;
    }
    combo->setCurrentIndex(idx);
}

void selectFamily(QComboBox *combo, const QString &family) {
    if (family.isEmpty()) return;
    int idx = combo->findText(family, Qt::MatchFixedString);
    if (idx < 0) {
        combo->insertItem(0, family);
        idx = 0;
    }
    combo->setCurrentIndex(idx);
}

QLabel *boldLabel(const QString &text) {
    auto *l = new QLabel(text);
    QFont f = l->font();
    f.setBold(true);
    l->setFont(f);
    return l;
}

QFrame *separator() {
    auto *f = new QFrame;
    f->setFrameShape(QFrame::HLine);
    f->setFrameShadow(QFrame::Sunken);
    return f;
}

QLabel *linkLabel(const QString &text, const QString &name) {
    auto *l = new QLabel(QStringLiteral("<a href=\"#\">%1</a>").arg(text.toHtmlEscaped()));
    l->setObjectName(name);
    l->setTextFormat(Qt::RichText);
    l->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
    l->setCursor(Qt::PointingHandCursor);
    return l;
}

QStringList sortedCaseInsensitive(QStringList list) {
    std::stable_sort(list.begin(), list.end(), [](const QString &a, const QString &b) {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });
    return list;
}

/// Default model fetch, as AIChatPreferencesDialog.java does it: GenericVendorConfig for
/// "Generic"; otherwise GET <baseUrl>/models (Perplexity: /v1/models, ids with a "vendor/"
/// prefix are shortened), Anthropic auth headers or a Bearer key, and every "id" in the body.
QStringList defaultFetch(const Preferences &prefs) {
    try {
        const QString vendor = prefs.llmVendor;
        if (vendor == QLatin1String(VendorRegistry::kGeneric)) {
            GenericVendorConfig config;
            return config.fetchModels(prefs.llmApiKey);
        }
        const auto info = VendorRegistry::vendor(vendor);
        QString baseUrl = info ? info->baseUrl : QString();
        if (vendor == QLatin1String(VendorRegistry::kGenericOpenAI)) {
            baseUrl = prefs.llmEndpoint.trimmed();
            if (baseUrl.endsWith(QLatin1Char('/'))) baseUrl.chop(1);
        }
        if (baseUrl.isEmpty()) return {};
        const bool perplexity = vendor == QLatin1String("Perplexity");
        HttpRequest req;
        req.method = QStringLiteral("GET");
        req.url = QUrl(baseUrl + (perplexity ? QStringLiteral("/v1/models") : QStringLiteral("/models")));
        req.timeoutMs = 30000;
        req.headers.append(qMakePair(QByteArray("Content-Type"), QByteArray("application/json")));
        const QString key = prefs.llmApiKey;
        if (vendor == QLatin1String("Anthropic")) {
            req.headers.append(qMakePair(QByteArray("x-api-key"), QByteArray(key.toUtf8())));
            req.headers.append(qMakePair(QByteArray("anthropic-version"), QByteArray("2023-06-01")));
        } else if (!key.isEmpty()) {
            req.headers.append(qMakePair(QByteArray("Authorization"), QByteArray("Bearer " + key.toUtf8())));
        }
        const HttpResponse resp = makeDefaultHttpClient()->send(req);
        if (!resp.error.isEmpty()) return {};  // Java: leave the combo empty on failure
        QStringList models;
        static const QRegularExpression idRe(QStringLiteral("\"id\"\\s*:\\s*\"([^\"]+)\""));
        auto it = idRe.globalMatch(QString::fromUtf8(resp.body));
        while (it.hasNext()) {
            QString id = it.next().captured(1);
            if (perplexity && id.contains(QLatin1Char('/'))) id = id.mid(id.indexOf(QLatin1Char('/')) + 1);
            models << id;
        }
        return models;
    } catch (...) {
        return {};
    }
}

AIChatPreferencesDialog::ModelFetcher &defaultFetcherOverride() {
    static AIChatPreferencesDialog::ModelFetcher f;
    return f;
}

}  // namespace

void AIChatPreferencesDialog::setDefaultModelFetcher(ModelFetcher fetcher) {
    defaultFetcherOverride() = std::move(fetcher);
}

/// Lets a worker thread hand its result back safely even when the dialog is already gone.
struct AIChatPreferencesDialog::State {
    AIChatPreferencesDialog *dialog = nullptr;  // GUI thread only
};

AIChatPreferencesDialog::AIChatPreferencesDialog(const Preferences &prefs, const ChatColors *colors,
                                                 QWidget *parent)
    : QDialog(parent), m_prefs(prefs), m_hostColors(colors != nullptr), m_fetcher(defaultFetcherOverride() ? defaultFetcherOverride() : ModelFetcher(defaultFetch)),
      m_state(std::make_shared<State>()) {
    I18n::installDefaultOnce();
    m_state->dialog = this;
    setWindowTitle(strings::prefsTitle());
    setObjectName(QStringLiteral("aichat.prefsDialog"));
    setModal(true);

    m_debounce = new QTimer(this);
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(500);
    connect(m_debounce, &QTimer::timeout, this, [this]() { onConnectionEdited(); });

    buildUi(colors);
}

AIChatPreferencesDialog::~AIChatPreferencesDialog() { m_state->dialog = nullptr; }

void AIChatPreferencesDialog::setDebounceInterval(int ms) { m_debounce->setInterval(ms); }

void AIChatPreferencesDialog::buildUi(const ChatColors *colors) {
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(12, 12, 12, 12);
    outer->setSizeConstraint(QLayout::SetFixedSize);  // Java: setResizable(false)

    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(8);
    grid->setColumnStretch(1, 1);
    outer->addLayout(grid);
    int row = 0;

    // --- LLM connection ---
    grid->addWidget(boldLabel(strings::prefsLlmConnection()), row++, 0, 1, 2);

    m_vendor = new QComboBox;
    m_vendor->setObjectName(QStringLiteral("aichat.prefs.vendor"));
    m_vendor->addItems(VendorRegistry::vendorNames());
    if (!m_prefs.llmVendor.isNull()) {
        const int vi = m_vendor->findText(m_prefs.llmVendor, Qt::MatchExactly);
        if (vi >= 0) m_vendor->setCurrentIndex(vi);
    }
    grid->addWidget(new QLabel(strings::prefsVendor()), row, 0);
    grid->addWidget(m_vendor, row++, 1);

    m_model = new QComboBox;
    m_model->setObjectName(QStringLiteral("aichat.prefs.model"));
    m_model->setEditable(true);
    m_model->setInsertPolicy(QComboBox::NoInsert);
    m_model->setMinimumWidth(200);
    grid->addWidget(new QLabel(strings::prefsModel()), row, 0);
    grid->addWidget(m_model, row++, 1);

    m_apiKey = new QLineEdit(m_prefs.llmApiKey);
    m_apiKey->setObjectName(QStringLiteral("aichat.prefs.apiKey"));
    m_apiKey->setEchoMode(QLineEdit::Password);
    m_apiKey->setMinimumWidth(240);
    grid->addWidget(new QLabel(strings::prefsApiKey()), row, 0);
    grid->addWidget(m_apiKey, row++, 1);

    m_endpointLabel = new QLabel(strings::prefsEndpoint());
    m_endpointLabel->setObjectName(QStringLiteral("aichat.prefs.endpointLabel"));
    m_endpoint = new QLineEdit(m_prefs.llmEndpoint);
    m_endpoint->setObjectName(QStringLiteral("aichat.prefs.endpoint"));
    grid->addWidget(m_endpointLabel, row, 0);
    grid->addWidget(m_endpoint, row++, 1);

    m_apiKeyLink = linkLabel(strings::prefsGetApiKey(), QStringLiteral("aichat.prefs.apiKeyLink"));
    m_configureLink = linkLabel(strings::prefsConfigure(), QStringLiteral("aichat.prefs.configureLink"));
    grid->addWidget(m_apiKeyLink, row, 1, Qt::AlignLeft);
    grid->addWidget(m_configureLink, row++, 1, Qt::AlignLeft);
    connect(m_apiKeyLink, &QLabel::linkActivated, this, [this]() { openVendorKeyUrl(); });
    connect(m_configureLink, &QLabel::linkActivated, this, [this]() { configureGeneric(); });
    updateVendorVisibility();

    grid->addWidget(separator(), row++, 0, 1, 2);

    // --- Web search (only when ai_vendors.yml lists providers) ---
    const auto providers = VendorRegistry::searchProviders();
    m_searchProvider = new QComboBox;
    m_searchProvider->setObjectName(QStringLiteral("aichat.prefs.searchProvider"));
    m_searchKey = new QLineEdit;
    m_searchKey->setObjectName(QStringLiteral("aichat.prefs.searchKey"));
    m_searchKey->setEchoMode(QLineEdit::Password);
    for (const auto &p : providers) {
        m_searchProvider->addItem(p.name);
        const QString k = m_prefs.webSearchApiKey(p.name);
        if (!k.isNull()) m_searchKeys.insert(p.name, k);
    }
    if (!m_prefs.webSearchProvider.isNull() && VendorRegistry::searchProvider(m_prefs.webSearchProvider)) {
        m_searchProvider->setCurrentText(m_prefs.webSearchProvider);
    }
    m_shownSearchProvider = m_searchProvider->currentText();
    m_searchKey->setText(m_searchKeys.value(m_shownSearchProvider));
    connect(m_searchProvider, &QComboBox::currentIndexChanged, this, [this]() { onSearchProviderChanged(); });
    if (m_searchProvider->count() > 0) {
        grid->addWidget(boldLabel(strings::prefsWebSearch()), row++, 0, 1, 2);
        grid->addWidget(new QLabel(strings::prefsSearchProvider()), row, 0);
        grid->addWidget(m_searchProvider, row++, 1);
        grid->addWidget(new QLabel(strings::prefsApiKey()), row, 0);
        grid->addWidget(m_searchKey, row++, 1);
        auto *searchLink = linkLabel(strings::prefsGetApiKey(), QStringLiteral("aichat.prefs.searchKeyLink"));
        connect(searchLink, &QLabel::linkActivated, this, [this]() { openSearchKeyUrl(); });
        grid->addWidget(searchLink, row++, 1, Qt::AlignLeft);
        auto *hint = new QLabel(strings::prefsWebSearchHint());
        QFont hf = hint->font();
        hf.setPointSizeF(hf.pointSizeF() - 1);
        hint->setFont(hf);
        hint->setEnabled(false);  // disabled-foreground look, like Label.disabledForeground
        grid->addWidget(hint, row++, 1);
        grid->addWidget(separator(), row++, 0, 1, 2);
    } else {
        m_searchProvider->setParent(this);
        m_searchProvider->hide();
        m_searchKey->setParent(this);
        m_searchKey->hide();
    }

    // --- Appearance ---
    grid->addWidget(boldLabel(strings::prefsAppearance()), row++, 0, 1, 2);

    const QStringList families = QFontDatabase::families();
    QStringList mono;
    for (const QString &f : families) {
        if (QFontDatabase::isFixedPitch(f)) mono << f;
    }
    m_font = new QComboBox;
    m_font->setObjectName(QStringLiteral("aichat.prefs.font"));
    m_font->addItems(families);
    selectFamily(m_font, m_prefs.aiFontFamily);
    m_fontSize = new QComboBox;
    m_fontSize->setObjectName(QStringLiteral("aichat.prefs.fontSize"));
    fillSizes(m_fontSize, m_prefs.aiFontSize);
    m_codeFont = new QComboBox;
    m_codeFont->setObjectName(QStringLiteral("aichat.prefs.codeFont"));
    m_codeFont->addItems(mono);
    selectFamily(m_codeFont, m_prefs.aiCodeFontFamily);
    m_codeFontSize = new QComboBox;
    m_codeFontSize->setObjectName(QStringLiteral("aichat.prefs.codeFontSize"));
    fillSizes(m_codeFontSize, m_prefs.aiCodeFontSize);
    grid->addWidget(new QLabel(strings::prefsFont()), row, 0);
    grid->addWidget(m_font, row++, 1);
    grid->addWidget(new QLabel(strings::prefsSize()), row, 0);
    grid->addWidget(m_fontSize, row++, 1);
    grid->addWidget(new QLabel(strings::prefsCodeFont()), row, 0);
    grid->addWidget(m_codeFont, row++, 1);
    grid->addWidget(new QLabel(strings::prefsCodeSize()), row, 0);
    grid->addWidget(m_codeFontSize, row++, 1);

    // Host colors win over the preferences (Java: ChatColors constructor argument)
    const QColor userBg = parseColor(colors ? colors->userPromptColor : m_prefs.userPromptColor);
    const QColor userFg = parseColor(colors ? colors->userTextColor : m_prefs.userTextColor);
    const QColor aiBg = parseColor(colors ? colors->aiResponseColor : m_prefs.aiResponseColor);
    const QColor aiFg = parseColor(colors ? colors->aiTextColor : m_prefs.aiTextColor);
    m_userBubble = new ColorSwatchButton(userBg, strings::prefsUserBubble());
    m_userBubble->setObjectName(QStringLiteral("aichat.prefs.userBubble"));
    m_userText = new ColorSwatchButton(userFg, strings::prefsUserText());
    m_userText->setObjectName(QStringLiteral("aichat.prefs.userText"));
    m_aiBubble = new ColorSwatchButton(aiBg, strings::prefsAiBubble());
    m_aiBubble->setObjectName(QStringLiteral("aichat.prefs.aiBubble"));
    m_aiText = new ColorSwatchButton(aiFg, strings::prefsAiText());
    m_aiText->setObjectName(QStringLiteral("aichat.prefs.aiText"));

    auto addColorRow = [&](const QString &label, ColorSwatchButton *bubble, ColorSwatchButton *text) {
        auto *box = new QHBoxLayout;
        box->setContentsMargins(0, 0, 0, 0);
        box->setSpacing(4);
        box->addWidget(bubble);
        box->addWidget(new QLabel(strings::prefsText()));
        box->addWidget(text);
        box->addStretch(1);
        grid->addWidget(new QLabel(label), row, 0);
        grid->addLayout(box, row++, 1);
    };
    addColorRow(strings::prefsUserBubble(), m_userBubble, m_userText);
    addColorRow(strings::prefsAiBubble(), m_aiBubble, m_aiText);

    // --- Buttons ---
    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    auto *ok = new QPushButton(strings::prefsOk());
    ok->setObjectName(QStringLiteral("aichat.prefs.ok"));
    ok->setDefault(true);
    auto *cancel = new QPushButton(strings::prefsCancel());
    cancel->setObjectName(QStringLiteral("aichat.prefs.cancel"));
    cancel->setAutoDefault(false);
    buttons->addWidget(ok);
    buttons->addWidget(cancel);
    outer->addLayout(buttons);
    connect(ok, &QPushButton::clicked, this, [this]() { accept(); });
    connect(cancel, &QPushButton::clicked, this, [this]() { reject(); });

    // --- Model list wiring (after the widgets hold their initial values) ---
    if (!m_prefs.llmModel.isNull()) {
        m_model->addItem(m_prefs.llmModel);
        m_model->setCurrentText(m_prefs.llmModel);
    }
    m_preserveModel = true;
    startFetch();
    connect(m_vendor, &QComboBox::currentIndexChanged, this, [this]() { onVendorChanged(); });
    connect(m_apiKey, &QLineEdit::textChanged, this, [this]() { scheduleFetch(); });
    connect(m_endpoint, &QLineEdit::textChanged, this, [this]() { scheduleFetch(); });
}

QString AIChatPreferencesDialog::currentVendor() const { return m_vendor->currentText(); }

QString AIChatPreferencesDialog::apiKeyText() const { return m_apiKey->text().trimmed(); }

void AIChatPreferencesDialog::updateVendorVisibility() {
    const QString v = currentVendor();
    const bool genericOpenAI = v == QLatin1String(VendorRegistry::kGenericOpenAI);
    const bool genericYaml = v == QLatin1String(VendorRegistry::kGeneric);
    m_endpointLabel->setVisible(genericOpenAI);
    m_endpoint->setVisible(genericOpenAI);
    m_apiKeyLink->setVisible(!genericOpenAI && !genericYaml);
    m_configureLink->setVisible(genericYaml);
}

void AIChatPreferencesDialog::onVendorChanged() {
    updateVendorVisibility();
    // Java: the key typed for the old vendor is not carried over (and, since OK saves the field,
    // the saved key of the old vendor is dropped); the model list is cleared and re-fetched.
    m_debounce->stop();
    {
        const QSignalBlocker blocker(m_apiKey);
        m_apiKey->clear();
    }
    clearModels();
    m_preserveModel = false;
    startFetch();
}

void AIChatPreferencesDialog::onConnectionEdited() {
    clearModels();
    m_preserveModel = false;
    startFetch();
}

void AIChatPreferencesDialog::scheduleFetch() { m_debounce->start(); }

void AIChatPreferencesDialog::clearModels() {
    m_model->clear();
    m_model->setCurrentText(QString());
}

void AIChatPreferencesDialog::startFetch() {
    ++m_generation;  // anything still in flight is now stale
    clearModels();
    if (m_preserveModel && !m_prefs.llmModel.isNull()) {
        m_model->addItem(m_prefs.llmModel);
        m_model->setCurrentText(m_prefs.llmModel);
    }

    const QString vendor = currentVendor();
    const QString key = apiKeyText();
    Preferences p = m_prefs;
    p.llmVendor = vendor;
    p.llmApiKey = key.isEmpty() ? QString() : key;
    p.llmModel = m_model->currentText();

    if (vendor == QLatin1String(VendorRegistry::kGenericOpenAI)) {
        QString url = m_endpoint->text().trimmed();
        if (url.isEmpty()) return;
        if (url.endsWith(QLatin1Char('/'))) url.chop(1);
        p.llmEndpoint = url;
    } else if (vendor != QLatin1String(VendorRegistry::kGeneric)) {
        if (key.isEmpty() && vendor != QLatin1String("Ollama")) return;
    }

    ++m_fetchCount;
    const quint64 generation = m_generation;
    const ModelFetcher fetcher = m_fetcher;
    const std::shared_ptr<State> state = m_state;
    QThread *thread = QThread::create([p, fetcher, generation, state]() {
        QStringList models;
        try {
            if (fetcher) models = fetcher(p);
        } catch (...) {
            models.clear();
        }
        models = sortedCaseInsensitive(models);
        QCoreApplication *app = QCoreApplication::instance();
        if (!app) return;
        QMetaObject::invokeMethod(
            app,
            [state, generation, models]() {
                if (state->dialog) state->dialog->applyFetched(generation, models);
            },
            Qt::QueuedConnection);
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

void AIChatPreferencesDialog::applyFetched(quint64 generation, const QStringList &models) {
    if (generation != m_generation) {
        emit fetchFinished(false);
        return;
    }
    m_model->clear();
    m_model->addItems(models);
    // Java: re-select the saved model (an editable combo keeps it even if the list lacks it);
    // after any edit of the connection the selection is cleared.
    if (m_preserveModel && !m_prefs.llmModel.isNull()) {
        m_model->setCurrentText(m_prefs.llmModel);
    } else {
        m_model->setCurrentText(QString());
    }
    emit fetchFinished(true);
}

void AIChatPreferencesDialog::rememberSearchKey() {
    if (m_shownSearchProvider.isEmpty()) return;
    const QString key = m_searchKey->text().trimmed();
    if (key.isEmpty()) m_searchKeys.remove(m_shownSearchProvider);
    else m_searchKeys.insert(m_shownSearchProvider, key);
}

void AIChatPreferencesDialog::onSearchProviderChanged() {
    rememberSearchKey();
    m_shownSearchProvider = m_searchProvider->currentText();
    m_searchKey->setText(m_searchKeys.value(m_shownSearchProvider));
}

void AIChatPreferencesDialog::openVendorKeyUrl() {
    const auto info = VendorRegistry::vendor(currentVendor());
    if (!info || info->apiKeyUrl.isEmpty()) return;
    const QUrl url(info->apiKeyUrl);
    if (m_openUrl) m_openUrl(url);
    else QDesktopServices::openUrl(url);
}

void AIChatPreferencesDialog::openSearchKeyUrl() {
    const auto info = VendorRegistry::searchProvider(m_searchProvider->currentText());
    if (!info || info->apiKeyUrl.isEmpty()) return;
    const QUrl url(info->apiKeyUrl);
    if (m_openUrl) m_openUrl(url);
    else QDesktopServices::openUrl(url);
}

void AIChatPreferencesDialog::configureGeneric() {
    bool confirmed = false;
    if (m_configure) {
        confirmed = m_configure(this);
    } else {
        GenericVendorDialog dlg(this);
        dlg.exec();
        confirmed = dlg.isConfirmed();
    }
    if (confirmed) {  // Java: re-run the model fetch with the new YAML
        startFetch();
    }
}

ChatColors AIChatPreferencesDialog::chatColors() const {
    ChatColors c;
    c.userPromptColor = m_userBubble->hex();
    c.userTextColor = m_userText->hex();
    c.aiResponseColor = m_aiBubble->hex();
    c.aiTextColor = m_aiText->hex();
    return c;
}

void AIChatPreferencesDialog::applyTo(Preferences &prefs) const {
    prefs.llmVendor = currentVendor();
    const QString model = m_model->currentText();
    prefs.llmModel = model.isEmpty() ? QString() : model;
    const QString key = apiKeyText();
    prefs.llmApiKey = key.isEmpty() ? QString() : key;
    const QString endpoint = m_endpoint->text().trimmed();
    prefs.llmEndpoint = endpoint.isEmpty() ? QString() : endpoint;

    if (m_searchProvider->count() > 0) {
        // Same as rememberSearchKey(), without mutating the dialog
        QMap<QString, QString> keys = m_searchKeys;
        if (!m_shownSearchProvider.isEmpty()) {
            const QString shown = m_searchKey->text().trimmed();
            if (shown.isEmpty()) keys.remove(m_shownSearchProvider);
            else keys.insert(m_shownSearchProvider, shown);
        }
        prefs.webSearchProvider = m_searchProvider->currentText();
        for (const auto &p : VendorRegistry::searchProviders()) {
            prefs.setWebSearchApiKey(p.name, keys.value(p.name));
        }
    }

    prefs.aiFontFamily = m_font->currentText();
    prefs.aiFontSize = m_fontSize->currentData().toInt();
    prefs.aiCodeFontFamily = m_codeFont->currentText();
    prefs.aiCodeFontSize = m_codeFontSize->currentData().toInt();

    if (!m_hostColors) {
        prefs.userPromptColor = m_userBubble->hex();
        prefs.userTextColor = m_userText->hex();
        prefs.aiResponseColor = m_aiBubble->hex();
        prefs.aiTextColor = m_aiText->hex();
    }
}

void AIChatPreferencesDialog::accept() {
    Preferences p = m_prefs;
    applyTo(p);
    if (!p.save()) {
        QMessageBox::warning(this, strings::prefsTitle(), strings::prefsSaveFailed());
        return;
    }
    m_prefs = p;
    m_confirmed = true;
    QDialog::accept();
}

}  // namespace aichat::ui
