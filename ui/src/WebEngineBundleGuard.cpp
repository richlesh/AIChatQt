// (c) 2026 Glowing Cat Software
#include "aichat/ui/WebEngineBundleGuard.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QtWebEngineCore/qtwebenginecoreglobal.h>

#ifdef Q_OS_MACOS
#include <dlfcn.h>
#endif

namespace aichat::ui {

QString WebEngineBundleGuard::strayDirectory() {
#ifdef Q_OS_MACOS
    // Locate the QtWebEngineCore image that is actually loaded (deployed bundle or a Qt install).
    // qWebEngineVersion() is a plain exported function of QtWebEngineCore.
    Dl_info info{};
    if (!dladdr(reinterpret_cast<const void *>(&qWebEngineVersion), &info) || !info.dli_fname) return {};
    // .../QtWebEngineCore.framework/Versions/A/QtWebEngineCore -> .../QtWebEngineCore.framework/Versions
    const QFileInfo image(QString::fromLocal8Bit(info.dli_fname));
    QDir versions = image.absoluteDir();  // Versions/A
    if (!versions.cdUp() || versions.dirName() != QLatin1String("Versions")) return {};
    QDir framework = versions;
    if (!framework.cdUp() || !framework.dirName().endsWith(QLatin1String(".framework"))) return {};
    return versions.absoluteFilePath(QStringLiteral("Resources"));
#else
    return {};
#endif
}

bool WebEngineBundleGuard::removeStrayDirectory() {
    const QString path = strayDirectory();
    if (path.isEmpty()) return false;
    const QFileInfo fi(path);
    if (!fi.exists() || fi.isSymLink() || !fi.isDir()) return false;
    QDir dir(path);
    if (!dir.isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System)) return false;
    return QDir().rmdir(path);
}

void WebEngineBundleGuard::install() {
    static bool connected = false;
    removeStrayDirectory();
    if (connected || !QCoreApplication::instance() || strayDirectory().isEmpty()) return;
    connected = true;
    QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit,
                     [] { removeStrayDirectory(); });
}

}  // namespace aichat::ui
