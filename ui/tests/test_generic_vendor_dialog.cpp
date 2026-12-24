// (c) 2026 Glowing Cat Software
// GenericVendorDialog: Reset / OK / Cancel round trip against generic.yml in a temp home.
#include "aichat/ConfigPaths.h"
#include "aichat/GenericVendorConfig.h"
#include "aichat/ui/GenericVendorDialog.h"

#include <QApplication>
#include <QFile>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTest>
#include <memory>

using namespace aichat;
using namespace aichat::ui;

class GenericVendorDialogTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_home;
    std::unique_ptr<QApplication> m_app;

private slots:
    void initTestCase() {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        QVERIFY(m_home.isValid());
        ConfigPaths::setHomeOverride(m_home.path());
        static int argc = 1;
        static char arg0[] = "test_generic_vendor_dialog";
        static char *argv[] = {arg0, nullptr};
        m_app = std::make_unique<QApplication>(argc, argv);
    }
    void cleanupTestCase() { m_app.reset(); }

    void showsDefaultThenResetOkCancelRoundTrip() {
        GenericVendorDialog d;
        QCOMPARE(d.windowTitle(), QStringLiteral("Generic Vendor Configuration"));
        QCOMPARE(d.yamlText(), GenericVendorConfig::defaultYaml());  // nothing saved yet
        auto *edit = d.findChild<QPlainTextEdit *>(QStringLiteral("aichat.genericYaml"));
        QVERIFY(edit);

        // Cancel: nothing is written
        d.setYamlText(QStringLiteral("Name: edited\n"));
        d.reject();
        QVERIFY(!d.isConfirmed());
        QCOMPARE(GenericVendorConfig::loadYamlString(), GenericVendorConfig::defaultYaml());

        // OK: saved as typed (Java does not validate)
        GenericVendorDialog d2;
        d2.setYamlText(QStringLiteral("not: [valid yaml for the vendor\n"));
        d2.accept();
        QVERIFY(d2.isConfirmed());
        QCOMPARE(d2.result(), static_cast<int>(QDialog::Accepted));
        QCOMPARE(GenericVendorConfig::loadYamlString(), QStringLiteral("not: [valid yaml for the vendor\n"));

        // A new dialog shows the saved text; Reset loads the default template again
        GenericVendorDialog d3;
        QCOMPARE(d3.yamlText(), QStringLiteral("not: [valid yaml for the vendor\n"));
        d3.resetToDefaults();
        QCOMPARE(d3.yamlText(), GenericVendorConfig::defaultYaml());
        QCOMPARE(GenericVendorConfig::loadYamlString(), QStringLiteral("not: [valid yaml for the vendor\n"));  // not saved yet
        d3.accept();
        QCOMPARE(GenericVendorConfig::loadYamlString(), GenericVendorConfig::defaultYaml());
    }

    void buttonsExist() {
        GenericVendorDialog d;
        QVERIFY(d.findChild<QPushButton *>(QStringLiteral("aichat.genericReset")));
        auto *ok = d.findChild<QPushButton *>(QStringLiteral("aichat.genericOk"));
        auto *cancel = d.findChild<QPushButton *>(QStringLiteral("aichat.genericCancel"));
        QVERIFY(ok && cancel);
        QTest::mouseClick(cancel, Qt::LeftButton);
        QCOMPARE(d.result(), static_cast<int>(QDialog::Rejected));
    }
};

QTEST_APPLESS_MAIN(GenericVendorDialogTest)
#include "test_generic_vendor_dialog.moc"
