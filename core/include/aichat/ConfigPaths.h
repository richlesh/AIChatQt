// (c) 2026 Glowing Cat Software
#pragma once
#include <QString>
#include <memory>

class QFile;

namespace aichat {

/**
 * Location and permissions of Glowing Cat configuration files.
 *
 * All settings live in <home>/.config/glowingcat/. The directory is created owner-only (700)
 * and every config file is written owner-only (600), since some of them hold API keys. On
 * Windows the same effect is achieved with a protected owner-only DACL. Files from older
 * versions that sat directly in the home directory are moved here the first time they are
 * asked for. Thread-safe.
 *
 * <home> is, in order: setHomeOverride(), the AICHAT_HOME environment variable, the user's home.
 */
class ConfigPaths {
public:
    /** Overrides the home directory (tests). An empty string clears the override. */
    static void setHomeOverride(const QString& home);
    /** The home directory in effect. */
    static QString homeDir();

    /** <home>/.config/glowingcat, created (700) if missing. */
    static QString configDir();

    /**
     * Path of a config file in configDir(). If it does not exist yet but <home>/legacyName does,
     * the legacy file is moved there first. legacyName may be empty.
     */
    static QString file(const QString& name, const QString& legacyName = QString());

    /**
     * Path of a config subdirectory in configDir(), created (700) if missing. If it does not
     * exist yet but <home>/legacyName does, the legacy directory is moved there. Files directly
     * inside are made owner-only.
     */
    static QString dir(const QString& name, const QString& legacyName = QString());

    /** Writes UTF-8 text to a config file so that it is owner-only from the moment it exists. */
    static bool writeString(const QString& path, const QString& content);

    /** Opens (non-null on success) a file for writing, creating it owner-only and truncating it. */
    static std::unique_ptr<QFile> newWriter(const QString& path);

    /** Creates the file with 600 permissions if missing, and resets them to 600 if it exists. */
    static bool createRestricted(const QString& path);
};

} // namespace aichat
