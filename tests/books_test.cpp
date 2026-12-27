#include "books.h"

#include <QtTest>

namespace {
Entry excerpt(const QString &source, const QString &author = {}, const QString &text = "摘录")
{
    return {text, "主题", source, author, "知识笔记", "释义"};
}
} // namespace

class BooksTest : public QObject {
    Q_OBJECT

private slots:
    void sources();
    void source_pages();
    void namesakes();
    void draft();
    void invalid_rows();
    void longDraft();
};

void BooksTest::sources()
{
    QVERIFY(collectBooks({}).isEmpty());
    const QList<Entry> entries{
        excerpt({}, "作者"), excerpt("　 \t"), excerpt("《 》"), excerpt("《》.pdf · 第 1 页"),
        excerpt(".PDF"), excerpt("· 第 2 页"), excerpt(" 红楼梦 "), excerpt("别集"),
        excerpt("《红楼梦》", " 曹雪芹　"), excerpt("红楼梦.pdf · 第 1 页"),
        excerpt("《红楼梦.PDF》 · 第 2 页"), excerpt("《红楼梦》.pDf · 第3页"),
        excerpt("《红楼梦.pdf · 第 4 页》"), excerpt("《 《红楼梦》 》", "曹雪芹"),
        excerpt("别集.pdf"), excerpt("A.B · C.pdf · 第 5 页")};
    const auto original = entries;
    const auto books = collectBooks(entries);
    QCOMPARE(books.size(), 3);
    QCOMPARE(books[0].title, "《红楼梦》");
    QCOMPARE(books[0].author, "曹雪芹");
    QVERIFY(!books[0].namesake);
    QCOMPARE(books[0].label(), "《红楼梦》");
    QCOMPARE(books[0].rows, QList<int>({6, 8, 9, 10, 11, 12, 13}));
    QCOMPARE(books[1].label(), "《别集》");
    QVERIFY(books[1].author.isEmpty());
    QCOMPARE(books[1].rows, QList<int>({7, 14}));
    QCOMPARE(books[2].label(), "《A.B · C》");
    QCOMPARE(entries, original);
}

void BooksTest::source_pages()
{
    const QList<Entry> entries{excerpt("红楼梦.pdf·第8页", {}, "甲"),
                               excerpt("《红楼梦.PDF》　·　第　9　页", {}, "乙"),
                               excerpt("《红楼梦·第10页》", {}, "丙"),
                               excerpt("《红楼梦》第十一页", {}, "丁"),
                               excerpt("红楼梦.pdf　第１２页", {}, "戊"),
                               excerpt("《红楼梦·第一百零八页》", {}, "己"),
                               excerpt("红楼梦·第8页补记", {}, "丁")};
    const auto books = collectBooks(entries);
    QCOMPARE(books.size(), 2);
    QCOMPARE(books.first().label(), "《红楼梦》");
    QCOMPARE(books.first().rows, QList<int>({0, 1, 2, 3, 4, 5}));
    QCOMPARE(books.last().label(), "《红楼梦·第8页补记》");
    const auto draft = bookDraft(books.first(), entries);
    QVERIFY(draft.endsWith("[1] 第 8 页\n甲\n\n[2] 第 9 页\n乙\n\n[3] 第 10 页\n丙"
                           "\n\n[4] 第 11 页\n丁\n\n[5] 第 12 页\n戊\n\n[6] 第 108 页\n己"));
}

void BooksTest::namesakes()
{
    const QList<Entry> entries{
        excerpt("同名", {}, "待确认"), excerpt("《同名》", "乙", "第二人"),
        excerpt("另一部", "甲"), excerpt("同名.pdf · 第 5 页", "甲", "第一人"),
        excerpt("同名", "　"), excerpt("同名", " 乙 ")};
    const auto books = collectBooks(entries);
    QCOMPARE(books.size(), 4);
    QCOMPARE(books[0].rows, QList<int>({0, 4}));
    QCOMPARE(books[1].rows, QList<int>({1, 5}));
    QCOMPARE(books[2].rows, QList<int>({2}));
    QCOMPARE(books[3].rows, QList<int>({3}));
    for (int index : {0, 1, 3}) {
        QVERIFY(books[index].namesake);
        QVERIFY(books[index].label().contains("《同名》"));
    }
    QVERIFY(books[0].label().contains("作者未填"));
    QVERIFY(books[1].label().contains("乙"));
    QCOMPARE(books[2].label(), "《另一部》");
    QVERIFY(books[3].label().contains("甲"));
    const auto draft = bookDraft(books[0], entries);
    QVERIFY(draft.startsWith("这本书有哪些值得细读的地方？\n《同名》"));
    QVERIFY(draft.contains("待确认"));
    QVERIFY(!draft.contains("第一人") && !draft.contains("第二人"));
}

void BooksTest::draft()
{
    const QList<Entry> entries{
        {"春天\n秋天", "主题", "《四季.pdf》 · 第 8 页", " 李 ", "句子", "释义",
         " 小明 ", {"标签"}, "译文", "英语"},
        excerpt("他书", "李", "无关正文"), excerpt("四季.PDF · 第 14 页", {}, "冬天")};
    const auto original = entries;
    const auto books = collectBooks(entries);
    QCOMPARE(books.size(), 2);
    int included = -1;
    const auto draft = bookDraft(books.first(), entries, &included);
    QCOMPARE(included, 2);
    QVERIFY(draft.startsWith("这本书有哪些值得细读的地方？"));
    QVERIFY(draft.section('\n', 1, 1).contains("李《四季》"));
    QVERIFY(draft.contains("2 条摘录"));
    QVERIFY(draft.contains("第 8 页") && draft.contains("第 14 页"));
    QVERIFY(draft.contains("小明"));
    QVERIFY(draft.contains("春天\n秋天"));
    QVERIFY(draft.indexOf("冬天") > draft.indexOf("秋天"));
    for (auto field : {"主题", "释义", "标签", "译文", "英语", "句子", "他书", "无关正文", "全书"})
        QVERIFY(!draft.contains(field));
    QCOMPARE(entries, original);
}

void BooksTest::invalid_rows()
{
    const QList<Entry> entries{excerpt("书", "王", "可用"), excerpt("另一本", "王", "其他"),
                               excerpt("书", "李", "同名"), excerpt("书", {}, "不确定")};
    Book book{"《书》", "王", {-1, 3, 0, 1, 2, 4}, true};
    int included = -1;
    const auto draft = bookDraft(book, entries, &included);
    QCOMPARE(included, 1);
    QVERIFY(draft.contains("可用"));
    QVERIFY(!draft.contains("其他") && !draft.contains("同名") && !draft.contains("不确定"));
    book.rows = {-1, 4};
    QVERIFY(bookDraft(book, entries, &included).isEmpty());
    QCOMPARE(included, 0);
    QVERIFY(bookDraft({}, entries).isEmpty());
}

void BooksTest::longDraft()
{
    const QString prefix(11998, u'甲');
    QList<Entry> entries{excerpt("书", {}, prefix), excerpt("书", {}, "放不下"),
                         excerpt("书", {}, "😀"), excerpt("书", {}, "多")};
    const auto books = collectBooks(entries);
    QCOMPARE(books.size(), 1);
    int included = -1;
    auto draft = bookDraft(books.first(), entries, &included);
    const QString start = "这本书有哪些值得细读的地方？\n《书》 · 4 条摘录\n\n[1]\n";
    const QString rest = "\n\n[2]\n放不下\n\n[3]\n😀\n\n[4]\n多";
    QCOMPARE(included, 4);
    QCOMPARE(draft, start + prefix + rest);

    entries[0].text = prefix + "😀尾";
    draft = bookDraft(books.first(), entries, &included);
    QCOMPARE(included, 4);
    QVERIFY(draft.isValidUtf16());
    QCOMPARE(draft, start + prefix + "😀尾" + rest);
    QCOMPARE(entries[0].text, prefix + "😀尾");
}

QTEST_GUILESS_MAIN(BooksTest)
#include "books_test.moc"
