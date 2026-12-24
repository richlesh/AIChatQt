// (c) 2026 Glowing Cat Software
// AI Settings dialog: visibility rules, clearing, model-list fetch (fake fetcher, no network),
// OK/Cancel persistence.
#include "aichat/ConfigPaths.h"
#include "aichat/Preferences.h"
#include "aichat/VendorRegistry.h"
#include "aichat/ui/AIChatPreferencesDialog.h"
#include "aichat/ui/ColorSwatchButton.h"

#include <QApplication>
#include <QComboBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QMutex>
#include <QPushButton>
#include <QSemaphore>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <atomic>
#include <memory>

using namespace aichat;
using namespace aichat::ui;

namespace {

struct FakeFetch {
    QMutex mutex;
    QList<Preferences> calls;
    QStringList models{QStringLiteral("zeta"), QStringLiteral("Alpha"), QStringLiteral("beta")};
    QSemaphore *gate = nullptr;  // when set, the first call waits on it
    std::atomic<int> count{0};

    QStringList run(const Preferences &p) {
        QSemaphore *g = nullptr;
        QStringList result;
        {
            QMutexLocker lock(&mutex);
            calls.append(p);
            g = gate;
            gate = nullptr;
            result = models;
        }
        if (g) {
            g->acquire();
            result = {QStringLiteral("stale-model")};
        }
        ++count;
        return result;
    }
    int callCount() {
        QMutexLocker lock(&mutex);
        return calls.size();
    }
    Preferences lastCall() {
        QMutexLocker lock(&mutex);
        return calls.last();
    }
};

FakeFetch *g_fake = nullptr;

template <typename T>
T *child(QWidget *w, const char *name) {
    T *c = w->findChild<T *>(QString::fromLatin1(name));
    return c;
}

QByteArray readSettings() {
    QFile f(Preferences::settingsPath());
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

}  // namespace

class PreferencesDialogTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_home;
    std::unique_ptr<QApplication> m_app;
    FakeFetch m_fake;

    Preferences basePrefs() {
        Preferences p;
        p.llmVendor = QStringLiteral("OpenAI");
        p.llmModel = QStringLiteral("gpt-4o");
        p.llmApiKey = QStringLiteral("sk-old");
        return p;
    }

    std::unique_ptr<AIChatPreferencesDialog> make(const Preferences &p, const ChatColors *colors = nullptr) {
        auto d = std::make_unique<AIChatPreferencesDialog>(p, colors);
        d->setDebounceInterval(60);
        return d;
    }

private slots:
    void initTestCase() {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        QVERIFY(m_home.isValid());
        ConfigPaths::setHomeOverride(m_home.path());
        static int argc = 1;
        static char arg0[] = "test_preferences_dialog";
        static char *argv[] = {arg0, nullptr};
        m_app = std::make_unique<QApplication>(argc, argv);
        g_fake = &m_fake;
        AIChatPreferencesDialog::setDefaultModelFetcher([](const Preferences &p) { return g_fake->run(p); });
    }
    void cleanupTestCase() {
        AIChatPreferencesDialog::setDefaultModelFetcher({});
        m_app.reset();
    }
    void init() {
        QFile::remove(Preferences::settingsPath());
        m_fake.calls.clear();
        m_fake.count = 0;
        m_fake.gate = nullptr;
    }

    void vendorListIsRegistryOrder() {
        auto d = make(basePrefs());
        auto *vendor = child<QComboBox>(d.get(), "aichat.prefs.vendor");
        QVERIFY(vendor);
        QCOMPARE(vendor->count(), VendorRegistry::vendorNames().size());
        QCOMPARE(vendor->itemText(0), VendorRegistry::vendorNames().first());
        QCOMPARE(vendor->currentText(), QStringLiteral("OpenAI"));
        QCOMPARE(d->windowTitle(), QStringLiteral("AI Settings"));
    }

    void visibilityRules() {
        Preferences p = basePrefs();
        p.llmApiKey = QString();  // no initial fetch
        auto d = make(p);
        d->show();
        auto *vendor = child<QComboBox>(d.get(), "aichat.prefs.vendor");
        auto *endpoint = child<QLineEdit>(d.get(), "aichat.prefs.endpoint");
        auto *endpointLabel = child<QLabel>(d.get(), "aichat.prefs.endpointLabel");
        auto *keyLink = child<QLabel>(d.get(), "aichat.prefs.apiKeyLink");
        auto *configure = child<QLabel>(d.get(), "aichat.prefs.configureLink");

        QVERIFY(!endpoint->isVisibleTo(d.get()));
        QVERIFY(!endpointLabel->isVisibleTo(d.get()));
        QVERIFY(keyLink->isVisibleTo(d.get()));
        QVERIFY(!configure->isVisibleTo(d.get()));

        vendor->setCurrentText(QStringLiteral("Generic OpenAI API"));
        QVERIFY(endpoint->isVisibleTo(d.get()));
        QVERIFY(endpointLabel->isVisibleTo(d.get()));
        QVERIFY(!keyLink->isVisibleTo(d.get()));
        QVERIFY(!configure->isVisibleTo(d.get()));

        vendor->setCurrentText(QStringLiteral("Generic"));
        QVERIFY(!endpoint->isVisibleTo(d.get()));
        QVERIFY(!keyLink->isVisibleTo(d.get()));
        QVERIFY(configure->isVisibleTo(d.get()));

        vendor->setCurrentText(QStringLiteral("Anthropic"));
        QVERIFY(keyLink->isVisibleTo(d.get()));
        QVERIFY(!configure->isVisibleTo(d.get()));
    }

    void linksOpenVendorUrlAndConfigureDialog() {
        Preferences p = basePrefs();
        p.llmApiKey = QString();
        auto d = make(p);
        QUrl opened;
        d->setUrlOpener([&](const QUrl &u) { opened = u; });
        auto *vendor = child<QComboBox>(d.get(), "aichat.prefs.vendor");
        vendor->setCurrentText(QStringLiteral("Anthropic"));
        QMetaObject::invokeMethod(child<QLabel>(d.get(), "aichat.prefs.apiKeyLink"), "linkActivated",
                                  Q_ARG(QString, QStringLiteral("#")));
        QCOMPARE(opened, QUrl(VendorRegistry::vendor(QStringLiteral("Anthropic"))->apiKeyUrl));

        int configured = 0;
        d->setGenericConfigurator([&](QWidget *) {
            ++configured;
            return true;
        });
        vendor->setCurrentText(QStringLiteral("Generic"));
        const int before = d->fetchCount();
        QMetaObject::invokeMethod(child<QLabel>(d.get(), "aichat.prefs.configureLink"), "linkActivated",
                                  Q_ARG(QString, QStringLiteral("#")));
        QCOMPARE(configured, 1);
        QVERIFY(d->fetchCount() > before);  // confirmed: the model list is fetched again
        QTest::qWait(100);
    }

    void initialFetchFillsSortedListAndKeepsSavedModel() {
        auto d = make(basePrefs());
        QSignalSpy spy(d.get(), &AIChatPreferencesDialog::fetchFinished);
        QVERIFY(spy.wait(3000));
        auto *model = child<QComboBox>(d.get(), "aichat.prefs.model");
        QStringList items;
        for (int i = 0; i < model->count(); ++i) items << model->itemText(i);
        QCOMPARE(items, (QStringList{QStringLiteral("Alpha"), QStringLiteral("beta"), QStringLiteral("zeta")}));
        QCOMPARE(model->currentText(), QStringLiteral("gpt-4o"));  // saved model kept though not in the list
        QCOMPARE(m_fake.lastCall().llmApiKey, QStringLiteral("sk-old"));
        QCOMPARE(m_fake.lastCall().llmVendor, QStringLiteral("OpenAI"));
    }

    void noKeyNoFetchExceptOllamaAndGenericOpenAI() {
        Preferences p = basePrefs();
        p.llmApiKey = QString();
        auto d = make(p);
        QCOMPARE(d->fetchCount(), 0);
        QCOMPARE(child<QComboBox>(d.get(), "aichat.prefs.model")->currentText(), QStringLiteral("gpt-4o"));

        auto *vendor = child<QComboBox>(d.get(), "aichat.prefs.vendor");
        vendor->setCurrentText(QStringLiteral("Anthropic"));
        QCOMPARE(d->fetchCount(), 0);

        QSignalSpy spy(d.get(), &AIChatPreferencesDialog::fetchFinished);
        vendor->setCurrentText(QStringLiteral("Ollama"));
        QCOMPARE(d->fetchCount(), 1);
        QVERIFY(spy.wait(3000));
        QCOMPARE(m_fake.lastCall().llmVendor, QStringLiteral("Ollama"));
        QVERIFY(m_fake.lastCall().llmApiKey.isEmpty());
        QCOMPARE(child<QComboBox>(d.get(), "aichat.prefs.model")->count(), 3);

        // Generic OpenAI API: needs an endpoint, not a key
        vendor->setCurrentText(QStringLiteral("Generic OpenAI API"));
        QCOMPARE(d->fetchCount(), 1);
        spy.clear();
        child<QLineEdit>(d.get(), "aichat.prefs.endpoint")->setText(QStringLiteral(" http://localhost:1234/v1/ "));
        QVERIFY(spy.wait(3000));
        QCOMPARE(d->fetchCount(), 2);
        QCOMPARE(m_fake.lastCall().llmEndpoint, QStringLiteral("http://localhost:1234/v1"));
    }

    void vendorChangeClearsKeyAndModels() {
        auto d = make(basePrefs());
        QSignalSpy spy(d.get(), &AIChatPreferencesDialog::fetchFinished);
        QVERIFY(spy.wait(3000));
        auto *key = child<QLineEdit>(d.get(), "aichat.prefs.apiKey");
        auto *model = child<QComboBox>(d.get(), "aichat.prefs.model");
        QCOMPARE(key->text(), QStringLiteral("sk-old"));
        QCOMPARE(model->count(), 3);

        child<QComboBox>(d.get(), "aichat.prefs.vendor")->setCurrentText(QStringLiteral("Anthropic"));
        QVERIFY(key->text().isEmpty());
        QCOMPARE(model->count(), 0);
        QVERIFY(model->currentText().isEmpty());
        QTest::qWait(200);  // no key: no fetch, no debounce re-fetch
        QCOMPARE(d->fetchCount(), 1);

        // OK stores the cleared key for the vendor (Java: the old vendor's key is lost)
        d->accept();
        const Preferences saved = Preferences::load();
        QCOMPARE(saved.llmVendor, QStringLiteral("Anthropic"));
        QVERIFY(saved.llmApiKey.isNull());
        const QByteArray json = readSettings();  // null fields are omitted from the file
        QVERIFY(!json.contains("llmApiKey"));
        QVERIFY(!json.contains("llmModel"));
    }

    void debounceFiresOnceAfterRapidTyping() {
        Preferences p = basePrefs();
        p.llmApiKey = QString();
        auto d = make(p);
        QCOMPARE(d->fetchCount(), 0);
        auto *key = child<QLineEdit>(d.get(), "aichat.prefs.apiKey");
        QSignalSpy spy(d.get(), &AIChatPreferencesDialog::fetchFinished);
        for (const QString &s : {QStringLiteral("s"), QStringLiteral("sk"), QStringLiteral("sk-"), QStringLiteral("sk-n")}) {
            key->setText(s);
            QTest::qWait(10);
        }
        QCOMPARE(d->fetchCount(), 0);  // still debouncing
        QVERIFY(spy.wait(3000));
        QTest::qWait(250);
        QCOMPARE(d->fetchCount(), 1);
        QCOMPARE(m_fake.callCount(), 1);
        QCOMPARE(m_fake.lastCall().llmApiKey, QStringLiteral("sk-n"));
        // Editing the key clears the model selection (Java preserveModelSelection=false)
        QVERIFY(child<QComboBox>(d.get(), "aichat.prefs.model")->currentText().isEmpty());
    }

    void staleResultIsIgnored() {
        Preferences p = basePrefs();
        p.llmApiKey = QString();
        auto d = make(p);
        auto *key = child<QLineEdit>(d.get(), "aichat.prefs.apiKey");
        QSemaphore gate;
        m_fake.gate = &gate;  // the next fetch blocks
        QSignalSpy spy(d.get(), &AIChatPreferencesDialog::fetchFinished);
        key->setText(QStringLiteral("first"));
        QTRY_COMPARE(d->fetchCount(), 1);
        QTRY_COMPARE(m_fake.callCount(), 1);
        key->setText(QStringLiteral("second"));
        QTRY_COMPARE(d->fetchCount(), 2);
        QTRY_VERIFY(spy.count() >= 1);  // the second (fast) fetch applied
        QCOMPARE(spy.last().at(0).toBool(), true);
        auto *model = child<QComboBox>(d.get(), "aichat.prefs.model");
        QCOMPARE(model->count(), 3);
        gate.release();  // let the first one finish late
        QTRY_COMPARE(spy.count(), 2);
        QCOMPARE(spy.last().at(0).toBool(), false);
        QCOMPARE(model->count(), 3);
        QCOMPARE(model->findText(QStringLiteral("stale-model")), -1);
    }

    void okWritesEditedValues() {
        Preferences p = basePrefs();
        p.llmApiKey = QString();
        auto d = make(p);
        child<QComboBox>(d.get(), "aichat.prefs.vendor")->setCurrentText(QStringLiteral("Ollama"));
        QSignalSpy spy(d.get(), &AIChatPreferencesDialog::fetchFinished);
        QVERIFY(spy.wait(3000));
        child<QComboBox>(d.get(), "aichat.prefs.model")->setCurrentText(QStringLiteral("llama3"));
        child<QLineEdit>(d.get(), "aichat.prefs.apiKey")->setText(QStringLiteral("  secret  "));
        child<QComboBox>(d.get(), "aichat.prefs.fontSize")->setCurrentText(QStringLiteral("20"));
        child<QComboBox>(d.get(), "aichat.prefs.codeFontSize")->setCurrentText(QStringLiteral("9"));
        child<QComboBox>(d.get(), "aichat.prefs.searchProvider")->setCurrentText(QStringLiteral("Tavily"));
        child<QLineEdit>(d.get(), "aichat.prefs.searchKey")->setText(QStringLiteral("tv-key"));

        ColorSwatchButton::setPicker([](const QColor &, QWidget *, const QString &) { return QColor("#123abc"); });
        child<ColorSwatchButton>(d.get(), "aichat.prefs.userBubble")->choose();
        ColorSwatchButton::setPicker({});

        d->accept();
        QCOMPARE(d->result(), static_cast<int>(QDialog::Accepted));
        QVERIFY(d->isConfirmed());
        const Preferences s = Preferences::load();
        QCOMPARE(s.llmVendor, QStringLiteral("Ollama"));
        QCOMPARE(s.llmModel, QStringLiteral("llama3"));
        QCOMPARE(s.llmApiKey, QStringLiteral("secret"));
        QCOMPARE(s.aiFontSize, 20);
        QCOMPARE(s.aiCodeFontSize, 9);
        QCOMPARE(s.webSearchProvider, QStringLiteral("Tavily"));
        QCOMPARE(s.webSearchApiKey(QStringLiteral("Tavily")), QStringLiteral("tv-key"));
        QCOMPARE(s.userPromptColor, QStringLiteral("#123ABC"));
        QCOMPARE(s.aiResponseColor, QStringLiteral("#33BB00"));
        QCOMPARE(s.aiTextColor, QStringLiteral("#DDFFDD"));
    }

    void cancelLeavesFileUntouched() {
        Preferences p = basePrefs();
        QVERIFY(p.save());
        const QByteArray before = readSettings();
        QVERIFY(!before.isEmpty());
        auto d = make(p);
        child<QLineEdit>(d.get(), "aichat.prefs.apiKey")->setText(QStringLiteral("changed"));
        child<QComboBox>(d.get(), "aichat.prefs.vendor")->setCurrentText(QStringLiteral("Google"));
        d->reject();
        QCOMPARE(d->result(), static_cast<int>(QDialog::Rejected));
        QVERIFY(!d->isConfirmed());
        QCOMPARE(readSettings(), before);
    }

    void okButtonAccepts() {
        auto d = make(basePrefs());
        d->show();
        QTest::mouseClick(child<QPushButton>(d.get(), "aichat.prefs.ok"), Qt::LeftButton);
        QCOMPARE(d->result(), static_cast<int>(QDialog::Accepted));
        QVERIFY(QFile::exists(Preferences::settingsPath()));
    }

    void searchProviderKeySwitching() {
        Preferences p = basePrefs();
        p.llmApiKey = QString();
        p.webSearchProvider = QStringLiteral("Brave Search");
        p.setWebSearchApiKey(QStringLiteral("Brave Search"), QStringLiteral("brave-1"));
        p.setWebSearchApiKey(QStringLiteral("Tavily"), QStringLiteral("tav-1"));
        auto d = make(p);
        auto *prov = child<QComboBox>(d.get(), "aichat.prefs.searchProvider");
        auto *key = child<QLineEdit>(d.get(), "aichat.prefs.searchKey");
        QCOMPARE(prov->currentText(), QStringLiteral("Brave Search"));
        QCOMPARE(key->text(), QStringLiteral("brave-1"));
        key->setText(QStringLiteral("brave-2"));
        prov->setCurrentText(QStringLiteral("Tavily"));
        QCOMPARE(key->text(), QStringLiteral("tav-1"));
        key->clear();
        prov->setCurrentText(QStringLiteral("Brave Search"));
        QCOMPARE(key->text(), QStringLiteral("brave-2"));
        d->accept();
        const Preferences s = Preferences::load();
        QCOMPARE(s.webSearchProvider, QStringLiteral("Brave Search"));
        QCOMPARE(s.webSearchApiKey(QStringLiteral("Brave Search")), QStringLiteral("brave-2"));
        QVERIFY(s.webSearchApiKey(QStringLiteral("Tavily")).isNull());  // blank removes the key

        // the search key link opens the provider's page
        QUrl opened;
        d->setUrlOpener([&](const QUrl &u) { opened = u; });
        QMetaObject::invokeMethod(child<QLabel>(d.get(), "aichat.prefs.searchKeyLink"), "linkActivated",
                                  Q_ARG(QString, QStringLiteral("#")));
        QCOMPARE(opened, QUrl(VendorRegistry::searchProvider(QStringLiteral("Brave Search"))->apiKeyUrl));
    }

    void hostManagedColors() {
        Preferences p = basePrefs();
        p.llmApiKey = QString();
        ChatColors host{QStringLiteral("#111111"), QStringLiteral("#222222"), QStringLiteral("#333333"),
                        QStringLiteral("#444444")};
        auto d = make(p, &host);
        QVERIFY(d->colorsManagedByHost());
        const ChatColors shown = d->chatColors();
        QCOMPARE(shown.userPromptColor, QStringLiteral("#111111"));
        QCOMPARE(shown.aiTextColor, QStringLiteral("#444444"));
        d->accept();
        const Preferences s = Preferences::load();
        QCOMPARE(s.userPromptColor, Preferences().userPromptColor);  // untouched: the host owns colors
        QCOMPARE(s.aiTextColor, Preferences().aiTextColor);
    }

    void colorPickerCancelKeepsColor() {
        Preferences p = basePrefs();
        p.llmApiKey = QString();
        auto d = make(p);
        auto *sw = child<ColorSwatchButton>(d.get(), "aichat.prefs.aiText");
        const QColor before = sw->color();
        ColorSwatchButton::setPicker([](const QColor &, QWidget *, const QString &) { return QColor(); });
        sw->choose();
        ColorSwatchButton::setPicker({});
        QCOMPARE(sw->color(), before);
    }
};

QTEST_APPLESS_MAIN(PreferencesDialogTest)
#include "test_preferences_dialog.moc"
