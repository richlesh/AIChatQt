// (c) 2026 Glowing Cat Software
#pragma once
// Port of AIChatPreferencesDialog.java ("AI Settings"). The dialog edits a copy of the
// Preferences; OK writes them with Preferences::save() and returns Accepted, Cancel discards.
#include "aichat/ChatModel.h"
#include "aichat/Preferences.h"

#include <QDialog>
#include <QMap>
#include <QStringList>
#include <QUrl>
#include <functional>
#include <memory>

class QComboBox;
class QLabel;
class QLineEdit;
class QTimer;

namespace aichat::ui {

class ColorSwatchButton;

class AIChatPreferencesDialog : public QDialog {
    Q_OBJECT
public:
    /// Lists models for the dialog's current (unsaved) values: `prefs` holds the vendor, model, API
    /// key and endpoint now shown. Runs on a worker thread; returns an empty list on failure.
    using ModelFetcher = std::function<QStringList(const Preferences &prefs)>;

    /// `colors`: when the host manages the bubble colors, pass them here. The swatches then start
    /// from these colors and applyTo()/accept() leave the colors in the Preferences untouched; the
    /// host reads chatColors() after OK (Java: getSelectedUserPromptColor() etc.).
    explicit AIChatPreferencesDialog(const Preferences &prefs, const ChatColors *colors = nullptr,
                                     QWidget *parent = nullptr);
    ~AIChatPreferencesDialog() override;

    /// Copies the edited values into `prefs` (Java applyTo(); also the colors unless host-managed).
    void applyTo(Preferences &prefs) const;
    /// The preferences as edited and saved by OK (the constructor's copy until then).
    const Preferences &preferences() const { return m_prefs; }
    bool colorsManagedByHost() const { return m_hostColors; }
    /// The four selected bubble colors as "#RRGGBB".
    ChatColors chatColors() const;
    bool isConfirmed() const { return m_confirmed; }

    /// Fetcher given to dialogs constructed afterwards (tests; an empty function restores the default).
    static void setDefaultModelFetcher(ModelFetcher fetcher);

    // Test and host hooks
    void setModelFetcher(ModelFetcher fetcher) { m_fetcher = std::move(fetcher); }
    void setUrlOpener(std::function<void(const QUrl &)> opener) { m_openUrl = std::move(opener); }
    /// Replaces opening the GenericVendorDialog; returns true when it was confirmed.
    void setGenericConfigurator(std::function<bool(QWidget *)> configurator) {
        m_configure = std::move(configurator);
    }
    void setDebounceInterval(int ms);
    /// Number of model-list fetches started so far.
    int fetchCount() const { return m_fetchCount; }

    void accept() override;

signals:
    /// A fetch finished. `applied` is false when its result was stale and thrown away.
    void fetchFinished(bool applied);

private:
    struct State;
    void buildUi(const ChatColors *colors);
    void updateVendorVisibility();
    void onVendorChanged();
    void onConnectionEdited();
    void clearModels();
    void scheduleFetch();
    void startFetch();
    void applyFetched(quint64 generation, const QStringList &models);
    QString currentVendor() const;
    QString apiKeyText() const;
    void rememberSearchKey();
    void onSearchProviderChanged();
    void openVendorKeyUrl();
    void openSearchKeyUrl();
    void configureGeneric();

    Preferences m_prefs;
    bool m_hostColors = false;
    bool m_confirmed = false;

    QComboBox *m_vendor = nullptr;
    QComboBox *m_model = nullptr;
    QLineEdit *m_apiKey = nullptr;
    QLabel *m_endpointLabel = nullptr;
    QLineEdit *m_endpoint = nullptr;
    QLabel *m_apiKeyLink = nullptr;
    QLabel *m_configureLink = nullptr;
    QComboBox *m_searchProvider = nullptr;
    QLineEdit *m_searchKey = nullptr;
    QMap<QString, QString> m_searchKeys;  ///< edited search keys by provider
    QString m_shownSearchProvider;
    QComboBox *m_font = nullptr;
    QComboBox *m_fontSize = nullptr;
    QComboBox *m_codeFont = nullptr;
    QComboBox *m_codeFontSize = nullptr;
    ColorSwatchButton *m_userBubble = nullptr;
    ColorSwatchButton *m_userText = nullptr;
    ColorSwatchButton *m_aiBubble = nullptr;
    ColorSwatchButton *m_aiText = nullptr;

    QTimer *m_debounce = nullptr;
    bool m_preserveModel = true;  ///< re-select the saved model after a fetch (Java preserveModelSelection)
    quint64 m_generation = 0;
    int m_fetchCount = 0;
    ModelFetcher m_fetcher;
    std::function<void(const QUrl &)> m_openUrl;
    std::function<bool(QWidget *)> m_configure;
    std::shared_ptr<State> m_state;
};

}  // namespace aichat::ui
