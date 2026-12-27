#include "test_server.h"
#include "research.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>
#include <functional>

namespace {
const QJsonArray messages{QJsonObject{{"role", "user"}, {"content", "摘录\n第二行"}}};
} // namespace

class ResearchTest : public QObject {
    Q_OBJECT

private slots:
    void endpoints();
    void chat();
    void failures();
    void cancelAndTimeout();
    void searx();
    void publicSources();
};

void ResearchTest::endpoints()
{
    for (const auto &url : {"http://localhost:1234/v1", "http://[::1]/v1", "http://127.0.0.2"})
        QVERIFY(Research::validate({url, "model", {}}).isEmpty());
    QVERIFY(Research::validate({"https://ai.example/v1", "model", "token"}).isEmpty());
    for (const auto &url : {"", "localhost", "file:///v1", "http://localhost.example",
                            "http://192.168.1.5", "https://user:password@ai.example",
                            "https://ai.example?token=secret", "https://ai.example#foo", "https://:0/"})
        QVERIFY(!Research::validate({url, "model", "token"}).isEmpty());
    QVERIFY(!Research::validate({"https://ai.example", "model", {}}).isEmpty());
    QVERIFY(!Research::validate({"http://localhost", " ", {}}).isEmpty());
    QVERIFY(!Research::validate({"http://localhost", "model", "a\r\nX: b"}).isEmpty());

    Research client;
    QSignalSpy spy(&client, &Research::finished);
    client.chat({}, messages);
    client.chat({"http://localhost", "model", {}}, {});
    client.search("   ", {});
    client.search("test", "http://localhost.example");
    QCOMPARE(spy.size(), 4);
    for (const auto &result : spy) {
        QVERIFY(result.at(0).toString().isEmpty());
        QVERIFY(!result.at(1).toString().isEmpty());
    }
}

void ResearchTest::chat()
{
    Server server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    Research client;
    QSignalSpy spy(&client, &Research::finished);
    client.chat({server.base() + "/v1/", "本地模型", "my-test-key"}, messages);
    QTRY_COMPARE(spy.size(), 1);
    QCOMPARE(spy[0][0].toString(), "你好！");
    QVERIFY(spy[0][1].toString().isEmpty());
    QCOMPARE(server.requests.size(), 1);
    const auto request = server.requests.first();
    QVERIFY(request.startsWith("POST /v1/chat/completions HTTP/"));
    QVERIFY(request.contains("\r\nAuthorization: Bearer my-test-key\r\n"));
    const auto body = request.mid(request.indexOf("\r\n\r\n") + 4);
    QVERIFY(!body.contains("my-test-key"));
    const auto json = QJsonDocument::fromJson(body).object();
    QCOMPARE(json.value("model").toString(), "本地模型");
    QCOMPARE(json.value("messages").toArray(), messages);
    QCOMPARE(json.value("stream").toBool(true), false);

    client.chat({server.base() + "/v1/chat/completions/", "local", {}}, messages);
    QTRY_COMPARE(spy.size(), 2);
    QCOMPARE(spy[1][0].toString(), "你好！");
    QVERIFY(server.requests.last().startsWith("POST /v1/chat/completions HTTP/"));
    QVERIFY(!server.requests.last().toLower().contains("authorization:"));
}

void ResearchTest::failures()
{
    Server server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    Research client;
    QSignalSpy spy(&client, &Research::finished);
    const AiConfig config{server.base(), "model", "my-test-key"};
    const auto redirect = "Location: " + server.base().toLatin1() + "/elsewhere\r\n";
    const QList<QByteArray> replies{
        http("my-test-key", 307, redirect), http("my-test-key", 401), http("{}", 429),
        http("{bad json"), http(R"({"error":{"message":"my-test-key"}})"), http("{}"),
        http(R"({"choices":[{"finish_reason":"length","message":{"content":"不完整"}}]})"),
        http(R"({"choices":[{"finish_reason":"content_filter","message":{"content":"不完整"}}]})"),
        "HTTP/1.1 200 OK\r\nContent-Length: 99999999\r\n\r\n",
        "HTTP/1.1 200 OK\r\nConnection: close\r\n\r\n" + QByteArray(2097153, 'z')
    };
    for (const auto &reply : replies) {
        server.respond = [&reply](const auto &) { return reply; };
        client.chat(config, messages);
        QTRY_COMPARE(spy.size(), 1);
        const auto result = spy.takeFirst();
        QVERIFY(result[0].toString().isEmpty());
        QVERIFY(!result[1].toString().isEmpty());
        QVERIFY(!result[1].toString().contains("my-test-key"));
        if (reply.size() > 2097152 || reply.contains("99999999"))
            QVERIFY(result[1].toString().contains("过大"));
    }
    QCOMPARE(server.requests.size(), replies.size());
    server.respond = [](const auto &) {
        return http(R"({"choices":[{"message":{"content":"echo my-test-key"}}]})");
    };
    client.chat(config, messages);
    QTRY_COMPARE(spy.size(), 1);
    QVERIFY(!spy[0][0].toString().contains("my-test-key"));
}

void ResearchTest::cancelAndTimeout()
{
    Server server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    server.respond = [](const auto &) { return QByteArray(); };
    Research client;
    QSignalSpy spy(&client, &Research::finished);
    const AiConfig config{server.base(), "local", {}};
    client.chat(config, messages);
    QTRY_COMPARE(server.requests.size(), 1);
    client.cancel();
    client.cancel();
    QCOMPARE(spy.size(), 1);
    QVERIFY(spy[0][1].toString().contains("取消"));
    client.chat(config, messages);
    QTRY_COMPARE(server.requests.size(), 2);
    client.deadline_.start(1);
    QTRY_COMPARE(spy.size(), 2);
    QVERIFY(spy[1][1].toString().contains("超时"));
    server.respond = [](const auto &) { return http(answer); };
    client.chat(config, messages);
    QTRY_COMPARE(spy.size(), 3);
    QCOMPARE(spy[2][0].toString(), "你好！");
}

void ResearchTest::searx()
{
    Server server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    Research client;
    QSignalSpy spy(&client, &Research::finished);
    server.respond = [](const auto &) {
        return http(answer, 200, "Set-Cookie: sid=secret; Path=/\r\n");
    };
    client.chat({server.base(), "model", "my-test-key"}, messages);
    QTRY_COMPARE(spy.size(), 1);
    server.respond = [](const auto &) {
        return http(R"({"results":[
            {"url":"file:///etc/passwd","title":"bad"},
            {"url":"https://secret@site.example","title":"bad"},
            {"url":"https://site.example/x","title":"搜索","content":"<b>中文</b> &amp; C++"},
            {"url":"http://site.example/y","title":"第二项"}]})");
    };
    client.search(" C++ &%中文 ", server.base() + "/foo/search/");
    QTRY_COMPARE(spy.size(), 2);
    const auto request = server.requests.last();
    QVERIFY2(request.startsWith("GET /foo/search?q=C%2B%2B%20%26%25%E4%B8%AD%E6%96%87&format=json HTTP/"),
             request.constData());
    QVERIFY(!request.toLower().contains("authorization:"));
    QVERIFY(!request.toLower().contains("cookie:"));
    QVERIFY(!request.contains("my-test-key"));
    const auto result = spy[1][0].toString();
    QVERIFY(result.startsWith("[1] 搜索"));
    QVERIFY(result.contains("中文 & C++"));
    QVERIFY(result.contains("https://site.example/x"));
    QVERIFY(result.contains("[2] 第二项"));
    QVERIFY(!result.contains("bad"));
    QVERIFY(spy[1][1].toString().isEmpty());

    server.respond = [](const auto &) { return http(R"({"results":[]})"); };
    client.search("empty", server.base());
    QTRY_COMPARE(spy.size(), 3);
    QVERIFY(server.requests.last().startsWith("GET /search?q=empty&format=json HTTP/"));
    QVERIFY(spy[2][0].toString().isEmpty());
    QVERIFY(!spy[2][1].toString().isEmpty());
}

void ResearchTest::publicSources()
{
    Server server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    const QUrl wiki(server.base() + "/wiki");
    const QUrl crossref(server.base() + "/works");
    const auto wikipedia = http(R"({"query":{"search":[
        {"pageid":23,"title":"百科","snippet":"<span>词条</span>"}]}})");
    QByteArray papers = http(R"({"message":{"items":[{"title":["论文"],"DOI":"10.123/a",
                              "abstract":"<jats:p>摘要</jats:p>"}]}})");
    server.respond = [&](const auto &request) {
        return request.startsWith("GET /wiki?") ? wikipedia : papers;
    };
    Research client;
    QSignalSpy spy(&client, &Research::finished);
    client.searchBoth("C++", wiki, crossref);
    QTRY_COMPARE(spy.size(), 1);
    QCOMPARE(server.requests.size(), 2);
    for (const auto &request : std::as_const(server.requests)) {
        QVERIFY(request.contains("=C%2B%2B"));
        QVERIFY(!request.toLower().contains("authorization:"));
    }
    const auto result = spy[0][0].toString();
    QVERIFY(result.contains("[1] 百科"));
    QVERIFY(result.contains("词条\nhttps://zh.wikipedia.org/?curid=23"));
    QVERIFY(result.contains("[2] 论文"));
    QVERIFY(result.contains("摘要\nhttps://doi.org/10.123/a"));
    QVERIFY(spy[0][1].toString().isEmpty());
    papers = http("bad", 503);
    client.searchBoth("test", wiki, crossref);
    QTRY_COMPARE(spy.size(), 2);
    QVERIFY(spy[1][0].toString().contains("[1] 百科"));
    QVERIFY(spy[1][0].toString().contains("503"));
    QVERIFY(!spy[1][0].toString().contains("[2]"));
    QVERIFY(spy[1][1].toString().isEmpty());
    papers.clear();
    client.searchBoth("test", wiki, crossref);
    QTRY_COMPARE(client.pending_.size(), 1);
    client.deadline_.start(1);
    QTRY_COMPARE(spy.size(), 3);
    QVERIFY(spy[2][0].toString().contains("[1] 百科"));
    QVERIFY(spy[2][0].toString().contains("超时"));
}

QTEST_GUILESS_MAIN(ResearchTest)
#include "research_test.moc"
