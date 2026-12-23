// Stage 0 platform proof: QtWebEngine + QWebChannel + the chat's JS assets (highlight.js,
// MathJax, Mermaid). `webengine-proof --selftest` prints a JSON report and exits 0 only if
// every check passes. Without --selftest it shows the page in a window.
#include <QApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSslSocket>
#include <QTimer>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineView>
#include <QSysInfo>
#include <QTextStream>
#include <QFile>

class Bridge : public QObject {
    Q_OBJECT
public:
    Bridge(bool selftest, QString reportPath) : m_selftest(selftest), m_reportPath(std::move(reportPath)) {}
    Q_INVOKABLE QString echo(const QString &s) { return "echo:" + s; }
    Q_INVOKABLE void report(const QString &json) {
        QJsonObject o = QJsonDocument::fromJson(json.toUtf8()).object();
        o["qtVersion"] = QString::fromLatin1(qVersion());
        o["os"] = QSysInfo::prettyProductName();
        o["cpu"] = QSysInfo::currentCpuArchitecture();
        o["buildCpu"] = QSysInfo::buildCpuArchitecture();
        o["sslSupported"] = QSslSocket::supportsSsl();
        o["sslBackend"] = QSslSocket::activeBackend();
        bool ok = true;
        const QJsonObject checks = o["checks"].toObject();
        for (auto it = checks.begin(); it != checks.end(); ++it)
            ok = ok && it.value().toBool();
        o["ok"] = ok;
        const QByteArray out = QJsonDocument(o).toJson(QJsonDocument::Indented);
        if (!m_reportPath.isEmpty()) {
            QFile f(m_reportPath);
            if (f.open(QIODevice::WriteOnly)) f.write(out);
        } else {
            QTextStream(stdout) << out << Qt::endl;
        }
        if (m_selftest) QCoreApplication::exit(ok ? 0 : 1);
    }
signals:
    void fromCpp(const QString &msg);
private:
    bool m_selftest;
    QString m_reportPath;
};

int main(int argc, char **argv) {
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication app(argc, argv);
    const bool selftest = app.arguments().contains("--selftest");

    QWebEngineView view;
    // --report <file> writes the JSON there (Qt/Chromium log noise goes to stdout otherwise).
    QString reportPath;
    const QStringList args = app.arguments();
    const int ri = args.indexOf("--report");
    if (ri >= 0 && ri + 1 < args.size()) reportPath = args.at(ri + 1);
    Bridge bridge(selftest, reportPath);
    QWebChannel channel;
    channel.registerObject("bridge", &bridge);
    view.page()->setWebChannel(&channel);
    view.resize(900, 700);
    view.load(QUrl("qrc:/web/web/proof.html"));
    if (!selftest) view.show();

    if (selftest) {
        QObject::connect(&view, &QWebEngineView::loadFinished, [](bool ok) {
            if (!ok) { QTextStream(stderr) << "page load failed\n"; QCoreApplication::exit(2); }
        });
        QTimer::singleShot(60000, [] {
            QTextStream(stderr) << "timeout: no report from page\n";
            QCoreApplication::exit(3);
        });
    }
    return app.exec();
}

#include "proof_main.moc"
