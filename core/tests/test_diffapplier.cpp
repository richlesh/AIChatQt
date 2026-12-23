#include "aichat/DiffApplier.h"
#include <QtTest>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using aichat::DiffApplier;
using aichat::DiffError;

class DiffApplierTest : public QObject {
    Q_OBJECT
private:
    static QJsonArray loadCases()
    {
        QFile f(QFINDTESTDATA("data/text/diff_cases.json"));
        if (!f.open(QIODevice::ReadOnly)) return {};
        return QJsonDocument::fromJson(f.readAll()).array();
    }

private slots:
    void goldenApply()
    {
        const QJsonArray cases = loadCases();
        QVERIFY2(cases.size() >= 40, "fixture missing or too small");
        for (const QJsonValue &v : cases) {
            const QJsonObject c = v.toObject();
            const QString name = c["name"].toString();
            const QJsonObject exp = c["apply"].toObject();
            if (exp.contains("ok")) {
                try {
                    const QString got = DiffApplier::apply(c["original"].toString(), c["diff"].toString());
                    QVERIFY2(got == exp["ok"].toString(), qPrintable(name + ": got [" + got + "] want [" + exp["ok"].toString() + "]"));
                } catch (const DiffError &e) {
                    QFAIL(qPrintable(name + ": unexpected error " + e.message()));
                }
            } else {
                try {
                    DiffApplier::apply(c["original"].toString(), c["diff"].toString());
                    QFAIL(qPrintable(name + ": expected error " + exp["message"].toString()));
                } catch (const DiffError &e) {
                    QCOMPARE(e.message(), exp["message"].toString());
                }
            }
        }
    }

    void goldenPreview()
    {
        const QJsonArray cases = loadCases();
        for (const QJsonValue &v : cases) {
            const QJsonObject c = v.toObject();
            const QString name = c["name"].toString();
            const QJsonObject exp = c["preview"].toObject();
            if (exp.contains("error")) {
                try {
                    DiffApplier::previewReplacements(c["diff"].toString());
                    QFAIL(qPrintable(name + ": expected error"));
                } catch (const DiffError &e) {
                    QCOMPARE(e.message(), exp["message"].toString());
                }
                continue;
            }
            const QJsonArray want = exp["ok"].toArray();
            const auto got = DiffApplier::previewReplacements(c["diff"].toString());
            QVERIFY2(got.size() == want.size(), qPrintable(name + ": preview count"));
            for (int i = 0; i < got.size(); ++i) {
                const QJsonObject w = want[i].toObject();
                QVERIFY2(got[i].replacement == w["replacement"].toString(), qPrintable(name + ": replacement"));
                QVERIFY2(got[i].added == w["added"].toInt() && got[i].removed == w["removed"].toInt(), qPrintable(name + ": counts"));
                const QJsonArray wl = w["lines"].toArray();
                QVERIFY2(got[i].lines.size() == wl.size(), qPrintable(name + ": line count"));
                for (int k = 0; k < wl.size(); ++k) {
                    const QJsonObject l = wl[k].toObject();
                    const bool added = l["kind"].toString() == "ADDED";
                    QVERIFY2((got[i].lines[k].kind == DiffApplier::LineKind::Added) == added, qPrintable(name + ": line kind"));
                    QVERIFY2(got[i].lines[k].text == l["text"].toString(), qPrintable(name + ": line text"));
                }
            }
        }
    }

    void basicReplace()
    {
        QCOMPARE(DiffApplier::apply("a\nb\nc\n", "@@ -2,1 +2,1 @@\n-b\n+B\n"), QString("a\nB\nc\n"));
    }
};

QTEST_APPLESS_MAIN(DiffApplierTest)
#include "test_diffapplier.moc"
