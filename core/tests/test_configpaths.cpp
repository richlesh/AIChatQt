#include "aichat/ConfigPaths.h"
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

using aichat::ConfigPaths;

// Unix mode bits of a path (Qt reports owner and user flags both, so map back to a plain mode).
[[maybe_unused]] static int ownerBits(const QString& path) {
    const auto p = QFileInfo(path).permissions();
    int m = 0;
    if (p & QFileDevice::ReadOwner) m |= 0400;
    if (p & QFileDevice::WriteOwner) m |= 0200;
    if (p & QFileDevice::ExeOwner) m |= 0100;
    if (p & QFileDevice::ReadGroup) m |= 040;
    if (p & QFileDevice::WriteGroup) m |= 020;
    if (p & QFileDevice::ExeGroup) m |= 010;
    if (p & QFileDevice::ReadOther) m |= 04;
    if (p & QFileDevice::WriteOther) m |= 02;
    if (p & QFileDevice::ExeOther) m |= 01;
    return m;
}

class ConfigPathsTest : public QObject {
    Q_OBJECT
    QTemporaryDir home;

private slots:
    void init() {
        QVERIFY(home.isValid());
        QDir(home.path()).removeRecursively();
        QDir().mkpath(home.path());
        ConfigPaths::setHomeOverride(home.path());
    }
    void cleanupTestCase() { ConfigPaths::setHomeOverride(QString()); }

    void configDirCreated() {
        const QString d = ConfigPaths::configDir();
        QCOMPARE(d, home.path() + "/.config/glowingcat");
        QVERIFY(QFileInfo(d).isDir());
#ifndef Q_OS_WIN
        QCOMPARE(ownerBits(d), 0700);
#endif
    }
    void envOverride() {
        ConfigPaths::setHomeOverride(QString());
        qputenv("AICHAT_HOME", home.path().toUtf8());
        QCOMPARE(ConfigPaths::homeDir(), home.path());
        qunsetenv("AICHAT_HOME");
        ConfigPaths::setHomeOverride(home.path());
    }
    void writeStringIsOwnerOnly() {
        const QString p = ConfigPaths::file("x.json");
        QVERIFY(ConfigPaths::writeString(p, QString::fromUtf8("héllo")));
        QFile f(p);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(f.readAll()), QString::fromUtf8("héllo"));
        f.close();
#ifndef Q_OS_WIN
        QCOMPARE(ownerBits(p), 0600);
        // widened permissions are reset on the next write
        QFile::setPermissions(p, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadOther);
        QVERIFY(ConfigPaths::writeString(p, "y"));
        QCOMPARE(ownerBits(p), 0600);
#endif
        QVERIFY(ConfigPaths::writeString(p, "short"));
        QCOMPARE(QFileInfo(p).size(), qint64(5)); // truncated
    }
    void migratesLegacyFile() {
        const QString legacy = home.path() + "/.legacy.json";
        QFile l(legacy);
        QVERIFY(l.open(QIODevice::WriteOnly));
        l.write("data");
        l.close();
        const QString p = ConfigPaths::file("new.json", ".legacy.json");
        QVERIFY(!QFileInfo::exists(legacy));
        QVERIFY(QFileInfo(p).isFile());
        QFile f(p);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("data"));
    }
    void existingTargetNotOverwrittenByLegacy() {
        const QString p = ConfigPaths::file("new.json");
        QVERIFY(ConfigPaths::writeString(p, "current"));
        QFile l(home.path() + "/.legacy.json");
        QVERIFY(l.open(QIODevice::WriteOnly));
        l.write("old");
        l.close();
        ConfigPaths::file("new.json", ".legacy.json");
        QVERIFY(QFileInfo::exists(home.path() + "/.legacy.json"));
        QFile f(p);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("current"));
    }
    void dirMigrationAndPermissions() {
        QDir().mkpath(home.path() + "/.olddir");
        QFile l(home.path() + "/.olddir/dict.txt");
        QVERIFY(l.open(QIODevice::WriteOnly));
        l.write("w");
        l.close();
        const QString d = ConfigPaths::dir("newdir", ".olddir");
        QVERIFY(QFileInfo(d + "/dict.txt").isFile());
        QVERIFY(!QFileInfo::exists(home.path() + "/.olddir"));
#ifndef Q_OS_WIN
        QCOMPARE(ownerBits(d), 0700);
        QCOMPARE(ownerBits(d + "/dict.txt"), 0600);
#endif
    }
};

QTEST_APPLESS_MAIN(ConfigPathsTest)
#include "test_configpaths.moc"
