#pragma once
// (c) 2026 Glowing Cat Software
// Header-only localhost HTTP mock for tests. Lives on the thread that creates it, so tests drive it
// from the same event loop that HttpClient::send() spins while it blocks.
#include <QByteArray>
#include <QHostAddress>
#include <QList>
#include <QMap>
#include <QPair>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <functional>
#include <memory>

struct MockRequest {
    QByteArray method, path, body;
    QMap<QByteArray, QByteArray> headers;   // lower-cased names
};

struct MockReply {
    int status = 200;
    QByteArray body;
    QList<QPair<QByteArray, QByteArray>> headers;
    int delayMs = 0;
    bool hang = false;    // never answer
};

class MockHttpServer : public QObject {
public:
    using Handler = std::function<MockReply(const MockRequest &)>;

    explicit MockHttpServer(QObject *parent = nullptr) : QObject(parent) {
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *s = m_server.nextPendingConnection()) {
                s->setParent(this);
                connect(s, &QTcpSocket::readyRead, this, [this, s] { onReadyRead(s); });
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            }
        });
        m_listening = m_server.listen(QHostAddress::LocalHost, 0);
    }

    bool isListening() const { return m_listening; }
    quint16 port() const { return m_server.serverPort(); }
    QString baseUrl() const { return QString("http://127.0.0.1:%1").arg(port()); }
    void setHandler(Handler h) { m_handler = std::move(h); }
    const QList<MockRequest> &requests() const { return m_requests; }

private:
    void onReadyRead(QTcpSocket *s) {
        QByteArray &buf = m_buffers[s];
        buf += s->readAll();
        const int hdrEnd = buf.indexOf("\r\n\r\n");
        if (hdrEnd < 0) return;
        const QList<QByteArray> lines = buf.left(hdrEnd).split('\n');
        MockRequest req;
        const QList<QByteArray> first = lines.value(0).trimmed().split(' ');
        req.method = first.value(0);
        req.path = first.value(1);
        for (int i = 1; i < lines.size(); i++) {
            const QByteArray l = lines[i].trimmed();
            const int c = l.indexOf(':');
            if (c > 0) req.headers.insert(l.left(c).trimmed().toLower(), l.mid(c + 1).trimmed());
        }
        const int len = req.headers.value("content-length", "0").toInt();
        if (buf.size() < hdrEnd + 4 + len) return;
        req.body = buf.mid(hdrEnd + 4, len);
        m_buffers.remove(s);
        m_requests.append(req);

        MockReply r = m_handler ? m_handler(req) : MockReply{404, "no handler", {}, 0, false};
        if (r.hang) return;
        auto respond = [s, r] {
            QByteArray out = "HTTP/1.1 " + QByteArray::number(r.status) + " X\r\n";
            for (const auto &h : r.headers) out += h.first + ": " + h.second + "\r\n";
            out += "Content-Length: " + QByteArray::number(r.body.size()) + "\r\nConnection: close\r\n\r\n" + r.body;
            s->write(out);
            s->disconnectFromHost();
        };
        if (r.delayMs > 0) QTimer::singleShot(r.delayMs, s, respond);
        else respond();
    }

    QTcpServer m_server;
    bool m_listening = false;
    Handler m_handler;
    QList<MockRequest> m_requests;
    QMap<QTcpSocket *, QByteArray> m_buffers;
};
