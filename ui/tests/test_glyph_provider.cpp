// (c) 2026 Glowing Cat Software
// QtGlyphProvider: QRawFont outlines feed SymbolReplacer so keyboard-symbol SVGs work.
#include "aichat/SymbolReplacer.h"
#include "aichat/ui/QtGlyphProvider.h"

#include <QGuiApplication>
#include <QTest>
#include <QUrl>

using namespace aichat;
using namespace aichat::ui;

class GlyphProviderTest : public QObject {
    Q_OBJECT
    std::unique_ptr<QGuiApplication> m_app;

private slots:
    void initTestCase() {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        static int argc = 1;
        static char arg0[] = "test_glyph_provider";
        static char *argv[] = {arg0, nullptr};
        m_app = std::make_unique<QGuiApplication>(argc, argv);
    }
    void cleanupTestCase() { SymbolReplacer::setGlyphProvider({}); }

    void arrowHasAnOutline() {
        const auto o = QtGlyphProvider::outline(0x2192);
        QVERIFY(o.has_value());
        QVERIFY(!o->segments.isEmpty());
        QCOMPARE(o->emSize, 100.0);
        QCOMPARE(o->segments.first().type, SymbolReplacer::GlyphSegment::MoveTo);
        QCOMPARE(o->segments.last().type, SymbolReplacer::GlyphSegment::Close);
    }
    void unmappedCodePointHasNone() { QVERIFY(!QtGlyphProvider::outline(0x10FFFE).has_value()); }

    void symbolReplacerEmitsAPath() {
        QtGlyphProvider::install();
        const QString html = SymbolReplacer::replaceSymbols(QStringLiteral("press \u2192 now"));
        QVERIFY2(html.contains(QStringLiteral("<img")), qPrintable(html));
        // The SVG sits in a data URI, either percent-encoded or base64.
        const int at = int(html.indexOf(QStringLiteral("data:image/svg+xml")));
        QVERIFY(at >= 0);
        const int q = int(html.indexOf(QLatin1Char('"'), at));
        QString uri = html.mid(at, q - at);
        QString svg;
        if (uri.contains(QStringLiteral(";base64,")))
            svg = QString::fromUtf8(QByteArray::fromBase64(uri.mid(uri.indexOf(QLatin1Char(',')) + 1).toUtf8()));
        else
            svg = QUrl::fromPercentEncoding(uri.mid(uri.indexOf(QLatin1Char(',')) + 1).toUtf8());
        QVERIFY2(svg.contains(QStringLiteral("<path")), qPrintable(svg));
    }
};

QTEST_APPLESS_MAIN(GlyphProviderTest)
#include "test_glyph_provider.moc"
