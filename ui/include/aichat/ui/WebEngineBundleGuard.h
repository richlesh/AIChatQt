// (c) 2026 Glowing Cat Software
#pragma once
#include <QString>

namespace aichat::ui {

/// Works around a QtWebEngine behavior on macOS that breaks the app's code signature.
///
/// At start-up QtWebEngineProcess resolves its locale before Qt's path overrides apply
/// (WebEngineLibraryInfo::localesPath -> getResolvedLocale -> l10n_util::CheckAndResolveLocale ->
/// ResourceBundle::GetLocaleFilePath). Chromium's default ui::PathProvider then computes DIR_LOCALES
/// as DirName(DIR_ASSETS)/Resources, which is QtWebEngineCore.framework/Versions/Resources, and creates
/// it. That empty directory makes `codesign --verify --deep --strict` fail with "embedded framework
/// contains modified or invalid version". Environment overrides do not help and codesign rejects a
/// symlink there, so the panel removes the directory again: once at start-up (left over from an earlier
/// run or a crash) and when the application quits, so the bundle is intact whenever the app is not
/// running. Only an EMPTY real directory at exactly that path is removed. No-op on other platforms.
class WebEngineBundleGuard {
public:
    /// Removes the stray directory now and once more when the application quits. Safe to call
    /// repeatedly; AIChatPanel calls it from its constructor.
    static void install();

    /// The stray directory path for the loaded QtWebEngineCore framework, or empty if WebEngine is not
    /// loaded from a framework bundle.
    static QString strayDirectory();

    /// Removes the stray directory if it exists and is empty. Returns true if something was removed.
    static bool removeStrayDirectory();
};

}  // namespace aichat::ui
