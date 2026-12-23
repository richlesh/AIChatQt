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

class Bridge : public QObject {
    Q_OBJECT
public:
    explicit Bridge(bool selftest) : m_selftest(selftest) {}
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
        QTextStream(stdout) << QJsonDocument(o).toJson(QJsonDocument::Indented) << Qt::endl;
        if (m_selftest) QCoreApplication::exit(ok ? 0 : 1);
    }
signals:
    void fromCpp(const QString &msg);
private:
    bool m_selftest;
};

int main(int argc, char **argv) {
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication app(argc, argv);
    const bool selftest = app.arguments().contains("--selftest");

    QWebEngineView view;
    Bridge bridge(selftest);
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
