// (c) 2026 Glowing Cat Software
// WebEngineBundleGuard: finds QtWebEngineCore.framework/Versions/Resources for the loaded framework and
// removes it only when it is an empty real directory. macOS only; other platforms expect no-ops.
#include "aichat/ui/WebEngineBundleGuard.h"

#include <QDir>
#include <QFileInfo>
#include <QTest>

using aichat::ui::WebEngineBundleGuard;

class WebEngineBundleGuardTest : public QObject {
    Q_OBJECT
private slots:
    void locatesStrayDirectory() {
        const QString path = WebEngineBundleGuard::strayDirectory();
#ifdef Q_OS_MACOS
        QVERIFY2(!path.isEmpty(), "QtWebEngineCore is not loaded from a framework bundle");
        QVERIFY(path.endsWith(QLatin1String("QtWebEngineCore.framework/Versions/Resources")));
        QVERIFY(QFileInfo(QFileInfo(path).absolutePath()).isDir());  // .../Versions exists
#else
        QVERIFY(path.isEmpty());
#endif
    }

    void removesOnlyEmptyRealDirectory() {
#ifndef Q_OS_MACOS
        QVERIFY(!WebEngineBundleGuard::removeStrayDirectory());
#else
        const QString path = WebEngineBundleGuard::strayDirectory();
        // The same directory QtWebEngineProcess creates on every start, so making it here is harmless.
        if (!QFileInfo::exists(path) && !QDir().mkdir(path))
            QSKIP("framework directory is not writable here");
        QVERIFY(WebEngineBundleGuard::removeStrayDirectory());
        QVERIFY(!QFileInfo::exists(path));
        QVERIFY(!WebEngineBundleGuard::removeStrayDirectory());  // nothing left to remove
#endif
    }
};

QTEST_GUILESS_MAIN(WebEngineBundleGuardTest)
#include "test_webengine_bundle_guard.moc"
