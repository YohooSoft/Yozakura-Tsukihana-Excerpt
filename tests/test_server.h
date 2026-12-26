#pragma once
#include <QTcpServer>
#include <QTcpSocket>
#include <QRegularExpression>
#include <functional>

namespace {
const QByteArray answer = R"({"choices":[{"message":{"content":"你好！"}}]})";

QByteArray http(const QByteArray &body, int status = 200, const QByteArray &headers = {})
{
    return "HTTP/1.1 " + QByteArray::number(status) + " Test\r\n" + headers
        + "Content-Type: application/json\r\nConnection: close\r\nContent-Length: "
        + QByteArray::number(body.size()) + "\r\n\r\n" + body;
}

// The fixture never contacts a provider, including in the two-source tests.
class Server : public QTcpServer {
public:
    QList<QByteArray> requests;
    std::function<QByteArray(const QByteArray &)> respond = [](const auto &) { return http(answer); };

    Server()
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            auto *client = nextPendingConnection();
            connect(client, &QTcpSocket::readyRead, this, [this, client] {
                const auto data = client->peek(client->bytesAvailable());
                const auto end = data.indexOf("\r\n\r\n");
                if (end < 0) return;
                static const QRegularExpression length("content-length: ([0-9]+)",
                                                      QRegularExpression::CaseInsensitiveOption);
                const auto size = length.match(QString::fromLatin1(data.left(end))).captured(1).toInt();
                if (data.size() < end + 4 + size) return;
                requests.append(client->readAll());
                const auto reply = respond(requests.last());
                if (!reply.isEmpty()) {
                    client->write(reply);
                    client->disconnectFromHost();
                }
            });
        });
    }

    QString base() const { return QString("http://127.0.0.1:%1").arg(serverPort()); }
};
}
