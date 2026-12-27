#include "conversations.h"

#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

class ConversationsTest : public QObject {
    Q_OBJECT
private slots:
    void roundTrip();
    void unavailable();
    void context();
};

void ConversationsTest::roundTrip()
{
    QTemporaryDir dir;
    const auto path = dir.filePath("data.cau");
    Conversations archive(path);
    QVERIFY(archive.list().isEmpty());
    QVERIFY(!QFile::exists(path + ".conversations"));
    Conversation chat{{}, "http://localhost:8123/v1", {{"问题\n下一行","回答😀"}}};
    QVERIFY(archive.save(chat).isEmpty());
    QCOMPARE(archive.list(), QStringList{chat.id});
    QVERIFY(!QFile::exists(path));
    QVERIFY(Conversations(dir.filePath("other.cau")).list().isEmpty());
    const auto file = path + ".conversations/" + chat.id + ".json";
#ifdef Q_OS_UNIX
    QVERIFY(!(QFile::permissions(file) & (QFile::ReadOther | QFile::ReadGroup)));
#endif
    auto reopened = Conversations(path).read(chat.id);
    QVERIFY(reopened);
    QCOMPARE(reopened->endpoint, chat.endpoint);
    QCOMPARE(reopened->transcript(), chat.transcript());
    reopened->turns.append(Turn{"继续", "第二次答复"});
    QVERIFY(archive.save(*reopened).isEmpty());
    QVERIFY(!archive.save(chat).isEmpty());
    QCOMPARE(archive.read(chat.id)->turns.size(), 2);
    QVERIFY(!archive.remove("../data.cau"));
    QVERIFY(!archive.remove("../" + chat.id));
    QVERIFY(archive.remove(chat.id));
    QVERIFY(!archive.read(chat.id));
    QVERIFY(!archive.save(*reopened).isEmpty());
    QVERIFY(archive.list().isEmpty());
}

void ConversationsTest::unavailable()
{
    QTemporaryDir dir;
    auto path = dir.filePath("book.cau");
    Conversations archive(path);
    Conversation chat{{}, "https://service.example/v1?key=invalid", {{"问题", "回答"}}};
    QVERIFY(!archive.save(chat).isEmpty());
    chat.endpoint = "https://service.example/v1";
    QFile file(path + ".conversations");
    QVERIFY(file.open(QFile::WriteOnly));
    file.close();
    QVERIFY(!archive.save(chat).isEmpty());
    QVERIFY(chat.id.isEmpty());
    QVERIFY(file.remove());
    QVERIFY(archive.save(chat).isEmpty());
    file.setFileName(path + ".conversations/" + chat.id + ".json");
    QVERIFY(file.open(QFile::WriteOnly));
    file.write("{bad json");
    file.close();
    QVERIFY(!archive.read(chat.id));
    QVERIFY(!archive.save(chat).isEmpty());
    QCOMPARE(file.size(), 9);
    QVERIFY(archive.remove(chat.id));
}

void ConversationsTest::context()
{
    Conversation chat;
    const QString longText = QString("读完了吗？\n王《故事》 · 2 条摘录\n") + QString(17000, u'甲') + "最后一行";
    chat.turns.append(Turn{longText,"汇总回答",true});
    QCOMPARE(chat.title(), "王《故事》 · 2 条摘录");
    QVERIFY(chat.transcript().contains("最后一行"));
    auto recent = chat.recent(3000);
    QCOMPARE(recent.size(), 2);
    QVERIFY(recent.first().toObject()["content"].toString().contains("读完了吗"));
    QVERIFY(!recent.first().toObject()["content"].toString().contains("甲"));
    QCOMPARE(recent.last().toObject()["content"].toString(), "汇总回答");
    chat.turns.append(Turn{"新的问题", QString("😀").repeated(3200)});
    recent = chat.recent(3000);
    QCOMPARE(recent.size(), 2);
    const auto reply = recent.last().toObject()["content"].toString();
    QVERIFY(reply.isValidUtf16());
    QVERIFY(reply.endsWith("…"));
    QVERIFY(reply.size() + 4 <= 3000);
}

QTEST_GUILESS_MAIN(ConversationsTest)
#include "conversations_test.moc"
