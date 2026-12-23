#include "aichat/SymbolReplacer.h"
#include <QtTest>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>

using aichat::SymbolReplacer;

class SymbolReplacerTest : public QObject {
    Q_OBJECT
private:
    QJsonObject m_root;
    QMap<char32_t, SymbolReplacer::GlyphOutline> m_outlines;
    QMap<char32_t, QString> m_svg;

private slots:
    void initTestCase()
    {
        QFile f(QFINDTESTDATA("data/text/symbol_cases.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        m_root = QJsonDocument::fromJson(f.readAll()).object();
        for (const QJsonValue &gv : m_root["glyphs"].toArray()) {
            const QJsonObject g = gv.toObject();
            SymbolReplacer::GlyphOutline o;
            o.emSize = g["emSize"].toDouble();
            for (const QJsonValue &sv : g["segments"].toArray()) {
                const QJsonArray a = sv.toArray();
                SymbolReplacer::GlyphSegment s;
                s.type = static_cast<SymbolReplacer::GlyphSegment::Type>(a[0].toInt());
                for (int i = 1; i < a.size(); ++i) s.c[i - 1] = a[i].toDouble();
                o.segments.append(s);
            }
            const char32_t cp = static_cast<char32_t>(g["cp"].toInt());
            m_outlines.insert(cp, o);
            m_svg.insert(cp, g["svg"].isNull() ? QString() : g["svg"].toString());
        }
        QVERIFY(m_outlines.size() >= 20);
    }

    void buildSvgMatchesJava()
    {
        for (auto it = m_outlines.begin(); it != m_outlines.end(); ++it) {
            const QString got = SymbolReplacer::buildSvg(it.key(), it.value());
            QVERIFY2(got == m_svg[it.key()], qPrintable(QString("U+%1\n got  %2\n want %3")
                     .arg(uint(it.key()), 4, 16).arg(got, m_svg[it.key()])));
        }
    }

    void replaceSymbolsMatchesJava()
    {
        SymbolReplacer::setGlyphProvider([this](char32_t cp) -> std::optional<SymbolReplacer::GlyphOutline> {
            auto it = m_outlines.constFind(cp);
            if (it == m_outlines.constEnd()) return std::nullopt;
            return *it;
        });
        for (const QJsonValue &v : m_root["cases"].toArray()) {
            const QJsonObject c = v.toObject();
            const QString got = SymbolReplacer::replaceSymbols(c["input"].toString());
            QVERIFY2(got == c["output"].toString(), qPrintable("input [" + c["input"].toString() + "]"));
        }
        SymbolReplacer::setGlyphProvider({});
    }

    void withoutProviderTextIsUnchanged()
    {
        SymbolReplacer::setGlyphProvider({});
        QCOMPARE(SymbolReplacer::replaceSymbols(QString::fromUtf8("\xE2\x8C\x98" "C")), QString::fromUtf8("\xE2\x8C\x98" "C"));
    }

    void css()
    {
        QCOMPARE(SymbolReplacer::symbolCss(), m_root["css"].toString());
    }
};

QTEST_APPLESS_MAIN(SymbolReplacerTest)
#include "test_symbolreplacer.moc"
