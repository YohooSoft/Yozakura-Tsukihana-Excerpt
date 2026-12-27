#include "library.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>
#include <filesystem>

using ExcerptUi::Files;

namespace {
const Entry first{"乙", {}, {}, {}, "词语", {}};
const Entry second{"丙", {}, {}, {}, "词语", {}};
const QByteArray firstLine("乙||||词语|\n");
const QByteArray nextLine("丙||||词语|\n");

QByteArray readFile(const QString &path)
{
    QByteArray data;
    QString error;
    if (!Files::readBytes(path, data, &error)) QTest::qFail(qPrintable(error), __FILE__, __LINE__);
    return data;
}
} // namespace

class LibraryTest : public QObject {
    Q_OBJECT

private slots:
    void damaged();
    void capture_rows();
    void filter_rows();
    void source_and_speaker();
    void source_pages();
    void page_numerals();
    void speaker_format();
    void tags_and_translation();
    void annotated_format();
    void translation_only();
    void malformed_annotations();
    void migrate();
    void multiline();
    void safe_io();
    void progress();
    void random_round();
};

void LibraryTest::damaged()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("broken.cau");
    const auto source = dir.filePath("valid.cau");
    QVERIFY(Files::writeBytes({source}, nextLine));
    for (const auto &tail : {QByteArray("残缺|行"), QByteArray("\xe4\xb8"), QByteArray("\n"),
                             QByteArray("甲||||句子|\r")}) {
        const auto damaged = firstLine + tail;
        QVERIFY(Files::writeBytes({path, true}, damaged));
        Library lib(path);
        QVERIFY(!lib.load().isEmpty());
        QVERIFY(!lib.add(first).isEmpty());
        int count = 10;
        QVERIFY(!lib.importFile(source, {}, count).isEmpty());
        QCOMPARE(count, 0);
        QVERIFY(lib.entries().isEmpty());
        QCOMPARE(readFile(path), damaged);
    }
}

void LibraryTest::capture_rows()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("new/zhailu.cau");
    Library lib(path);
    QVERIFY(lib.load().isEmpty());
    Entry row{"甲 乙", "春", "书", "李", "知识笔记", "义"};
    for (const auto &invalid : QList<Entry>{
             {" \t　", {}, {}, {}, "句子", {}},
             {"甲", "|", {}, {}, "词语", {}},
             {"甲", {}, "书\r", {}, "词语", {}},
             {"甲", {}, {}, "李\n", "词语", {}},
             {"甲", {}, {}, {}, "其他", {}},
             {"甲", {}, {}, {}, "句子", "|"},
             {"甲", {}, {}, {}, "句子", {}, "李|王"},
             {"甲", {}, {}, {}, "句子", {}, "李\n王"},
             {"甲", {}, {}, {}, "句子", {}, "李\r王"},
             {"甲", {}, {}, {}, "句子", {}, {}, {""}},
             {"甲", {}, {}, {}, "句子", {}, {}, {"标签 "}},
             {"甲", {}, {}, {}, "句子", {}, {}, {"C++", "c++"}},
             {"甲", {}, {}, {}, "句子", {}, {}, {"a,b"}},
             {"甲", {}, {}, {}, "句子", {}, {}, {"a #b"}},
             {"甲", {}, {}, {}, "句子", {}, {}, {"a|b"}},
             {"甲", {}, {}, {}, "句子", {}, {}, {"a\nb"}},
             {"甲", {}, {}, {}, "句子", {}, {}, {QString(QChar(0xd800))}},
             {"甲", {}, {}, {}, "句子", {}, {}, {}, "a|b"},
             {"甲", {}, {}, {}, "句子", {}, {}, {}, "a\rb"},
             {"甲", {}, {}, {}, "句子", {}, {}, {}, QString(QChar(0xd800))},
             {"甲", {}, {}, {}, "句子", {}, {}, {}, "a", "en\nUS"},
             {"甲", {}, {}, {}, "句子", {}, {}, {}, "a", "en|US"},
             {"甲", {}, {}, {}, "句子", {}, {}, {}, {}, "en"},
             {"甲", {}, {}, {}, "句子", {}, QString(QChar(0xd800))}}) {
        QVERIFY(!lib.add(invalid).isEmpty());
        QVERIFY(lib.entries().isEmpty());
        QVERIFY(!QFileInfo::exists(path));
    }
    QVERIFY(lib.add(row).isEmpty());
    QVERIFY(lib.add(row).contains("重复"));
    QCOMPARE(lib.entries().size(), 1);
    row.author = "王";
    QVERIFY(lib.add(row).isEmpty());

    Library again(path);
    QVERIFY(again.load().isEmpty());
    QCOMPARE(again.entries().size(), 2);
    QCOMPARE(again.entries()[0].text, "甲 乙");
    QCOMPARE(again.entries()[0].author, "李");
    QCOMPARE(again.entries()[1].author, "王");
    QCOMPARE(readFile(path), QByteArray("甲 乙|春|书|李|知识笔记|义\n甲 乙|春|书|王|知识笔记|义\n"));
}

void LibraryTest::filter_rows()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Library lib(dir.filePath("db.cau"));
    QVERIFY(lib.load().isEmpty());
    const Entry target{"春雨", "春", "书", "李", "词语", "义"};
    for (const auto &row : QList<Entry>{
             {"夏", "春", "书", "李", "词语", "义"},
             {"春雨", "春天", "书", "李", "词语", "义"},
             {"春雨", "春", "书二", "李", "词语", "义"},
             {"春雨", "春", "书", "李二", "词语", "义"},
             {"春雨", "春", "书", "李", "句子", "义"}, target})
        QVERIFY(lib.add(row).isEmpty());
    Entry filter{"雨", "春", "书", "李", "词语", {}};
    QCOMPARE(lib.search(filter), QList<int>{5});
    QCOMPARE(lib.entries()[5].meaning, target.meaning);
    filter.meaning = "别义";
    QVERIFY(lib.search(filter).isEmpty());
    filter.meaning.clear();
    filter.text = "雪";
    QVERIFY(lib.search(filter).isEmpty());
    QCOMPARE(lib.search({}), QList<int>({0, 1, 2, 3, 4, 5}));
}

void LibraryTest::source_and_speaker()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Library lib(dir.filePath("db.cau"));
    QVERIFY(lib.load().isEmpty());
    Entry row{"句", {}, {}, "作者", "句子", {}, "甲乙"};
    QVERIFY(row.displaySource().isEmpty());
    for (const auto *title : {"书", "《书》"}) {
        row.source = title;
        QCOMPARE(row.displaySource(), "《书》");
        QVERIFY(lib.add(row).isEmpty());
    }
    row.speaker = "甲";
    QVERIFY(lib.add(row).isEmpty());
    QVERIFY(!lib.add(row).isEmpty());
    row.source = "摘录 样本.pdf · 第 1 页";
    QCOMPARE(row.displaySource(), "《摘录 样本.pdf》 · 第 1 页");
    QVERIFY(lib.add(row).isEmpty());
    QCOMPARE(lib.entries()[0].source, "书");
    QCOMPARE(lib.entries()[1].source, "《书》");
    QCOMPARE(lib.entries()[3].source, "摘录 样本.pdf · 第 1 页");

    Entry filter;
    filter.speaker = "甲";
    QCOMPARE(lib.search(filter), QList<int>({2, 3}));
    filter.author = "甲";
    QVERIFY(lib.search(filter).isEmpty());
    filter.author = "作者";
    filter.source = "书";
    QCOMPARE(lib.search(filter), QList<int>{2});
    filter.speaker.clear();
    filter.source = "《书》";
    QCOMPARE(lib.search(filter), QList<int>({0, 1, 2}));
    filter.source = "《摘录 样本.pdf》 · 第 1 页";
    QCOMPARE(filter.displaySource(), filter.source);
    QCOMPARE(lib.search(filter), QList<int>{3});
    filter.source = "摘录 样本.pdf · 第 2 页";
    QVERIFY(lib.search(filter).isEmpty());
}

void LibraryTest::source_pages()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("db.cau");
    Library lib(path);
    QVERIFY(lib.load().isEmpty());
    const QString display = "《红楼梦.pdf》 · 第 8 页";
    const QStringList sources{"红楼梦.pdf·第8页", display, " 《 红楼梦.pdf　·　第　8　页 》 ",
                              "《红楼梦.pdf》·\t第 8页", "红楼梦.pdf·第八页", "《红楼梦.pdf》第８页",
                              "《红楼梦.pdf　第　八　页》", "红楼梦.pdf 第８页", "红楼梦.pdf·第9页"};
    Entry row{"句", {}, {}, "曹雪芹", "句子", {}};
    for (const auto &source : sources) {
        row.source = source;
        QVERIFY(lib.add(row).isEmpty());
        QVERIFY(!lib.add(row).isEmpty());
    }
    const auto bytes = readFile(path);
    QVERIFY(lib.load().isEmpty());
    QCOMPARE(lib.entries().size(), sources.size());
    for (int i = 0; i < sources.size(); ++i)
        QCOMPARE(lib.entries().at(i).source, sources.at(i));
    const QList<int> eighthPage{0, 1, 2, 3, 4, 5, 6, 7};
    for (int i : eighthPage) {
        const auto &entry = lib.entries().at(i);
        QCOMPARE(entry.displaySource(), display);
        QCOMPARE(entry.citation(), "曹雪芹" + display);
        Entry filter;
        filter.source = entry.source;
        QCOMPARE(lib.search(filter), eighthPage);
    }
    QCOMPARE(readFile(path), bytes);
    QCOMPARE(formatSource("书·第8页补记"), "《书·第8页补记》");
    QCOMPARE(formatSource("《书》 · 上卷"), "《书》 · 上卷");
    QCOMPARE(formatSource("第8页"), "《第8页》");
}

void LibraryTest::page_numerals()
{
    QCOMPARE(formatSource("《书》第八页"), "《书》 · 第 8 页");
    QCOMPARE(formatSource("书 · 第８页"), "《书》 · 第 8 页");
    QCOMPARE(formatSource("书 第1２３页"), "《书》 · 第 123 页");
    QCOMPARE(formatSource("书·第００８页"), "《书》 · 第 008 页");
    QCOMPARE(formatSource("书·第二〇八页"), "《书》 · 第 208 页");
    QCOMPARE(formatSource("《书 第十页》"), "《书》 · 第 10 页");
    QCOMPARE(formatSource("书·第十二页"), "《书》 · 第 12 页");
    QCOMPARE(formatSource("书·第二十一页"), "《书》 · 第 21 页");
    QCOMPARE(formatSource("书·第一百零八页"), "《书》 · 第 108 页");
    QCOMPARE(formatSource("书·第两千〇七页"), "《书》 · 第 2007 页");
    QCOMPARE(formatSource("书·第一万零八页"), "《书》 · 第 10008 页");
    QCOMPARE(formatSource("书·第两万页"), "《书》 · 第 20000 页");
    QCOMPARE(formatSource("书·第十二万三千四百五十六页"), "《书》 · 第 123456 页");
    QCOMPARE(formatSource("《第八页》"), "《第八页》");
    QCOMPARE(formatSource("《书》第八页附记"), "《书》第八页附记");
    for (const QString &title : QStringList{"第８页", "第八页", "书第八页", "书·第８页补记",
             "书·第八十十页", "书·第十百页", "书·第一百零页", "书·第一百二页", "书·第两十页",
             "书·第万页", "书·第一万万页", "书·第８十页", "书·第-8页", "书·第八.五页",
             "书·第一万零一千页", "书·第零十页", "书·第两百零零一页", "书·第八八页"})
        QCOMPARE(formatSource(title), "《" + title + "》");
}

void LibraryTest::speaker_format()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("db.cau");
    const auto output = dir.filePath("export.cau");
    const QByteArray original = "甲\\n乙||书|作者|句子|\n";
    QVERIFY(Files::writeBytes({path}, original));
    Library lib(path);
    QVERIFY(lib.load().isEmpty());
    auto row = lib.entries().first();
    QVERIFY(row.speaker.isEmpty());
    row.speaker = "李\\n";
    QVERIFY(lib.add(row).isEmpty());
    const QByteArray single = "#!Excerpt-cau-v3\n甲\\\\n乙||书|作者|句子||\n"
                              "甲\\\\n乙||书|作者|句子||李\\n\n";
    QCOMPARE(readFile(path), single);
    row.text = "甲\n乙";
    QVERIFY(lib.add(row).isEmpty());
    const auto mixed = single + "甲\\n乙||书|作者|句子||李\\n\n";
    QVERIFY(lib.exportFile({output}).isEmpty());
    QCOMPARE(readFile(output), mixed);
    Library reopened(path);
    QVERIFY(reopened.load().isEmpty());
    QCOMPARE(reopened.entries(), lib.entries());

    const auto copyPath = dir.filePath("copy.cau");
    QVERIFY(Files::writeBytes({copyPath}, original));
    Library copy(copyPath);
    QVERIFY(copy.load().isEmpty());
    int count = -1;
    QVERIFY(copy.importFile(output, {}, count).isEmpty());
    QCOMPARE(count, 2);
    QCOMPARE(copy.entries(), lib.entries());
    QVERIFY(copy.importFile(output, {}, count).isEmpty());
    QCOMPARE(count, 0);
    for (const auto *bad : {"甲||||句子||张\n", "#!Excerpt-cau-v2\n甲||||句子||张\n",
                            "#!Excerpt-cau-v3\n", "#!Excerpt-cau-v3\n甲||||句子|\n",
                            "#!Excerpt-cau-v3\n甲||||句子||李\n乙||||句子||张|王\n",
                            "#!Excerpt-cau-v3\n甲\\q||||句子||张\n"}) {
        QVERIFY(Files::writeBytes({output, true}, bad));
        QVERIFY(!copy.importFile(output, {}, count).isEmpty());
        QCOMPARE(count, 0);
        QCOMPARE(copy.entries(), lib.entries());
        QCOMPARE(readFile(copyPath), mixed);
    }
}

void LibraryTest::tags_and_translation()
{
    QCOMPARE(parseTags(" #历史 #阅读，New York、C++； #C# ;c# ,new york, #历史; "),
             QStringList({"历史", "阅读", "New York", "C++", "C#"}));
    QVERIFY(parseTags("  ，、; # ,； ").isEmpty());
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Library lib(dir.filePath("db.cau"));
    QVERIFY(lib.load().isEmpty());
    const Entry row{"春雨", "天气", "书", "李", "词语", "意思", "甲",
                    {"Rain", "春天"}, "spring\nrain", "英语"};
    QVERIFY(lib.add(row).isEmpty());
    auto other = row;
    other.tags = {"Rainfall", "春天"};
    QVERIFY(lib.add(other).isEmpty());
    other.tags = {"Rain"};
    other.translation = "rain in spring";
    QVERIFY(lib.add(other).isEmpty());

    Entry filter;
    filter.text = "rain";
    QVERIFY(lib.search(filter).isEmpty());
    filter.text = "雨";
    filter.tags = parseTags("#RAIN");
    QCOMPARE(lib.search(filter), QList<int>({0, 2}));
    filter.tags = parseTags("春天, rain");
    QCOMPARE(lib.search(filter), QList<int>{0});
    filter.theme = "春天";
    QVERIFY(lib.search(filter).isEmpty());
    filter = {};
    filter.translation = "ing\nra";
    QCOMPARE(lib.search(filter), QList<int>({0, 1}));
    filter.tags = {"rainfall"};
    QCOMPARE(lib.search(filter), QList<int>{1});
    filter.meaning = "spring\nrain";
    QVERIFY(lib.search(filter).isEmpty());
}

void LibraryTest::annotated_format()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("db.cau");
    const auto output = dir.filePath("export.cau");
    const QByteArray original = "#!Excerpt-cau-v3\n甲\\n乙|#春,秋|书|李|句子|\\n|王\n";
    QVERIFY(Files::writeBytes({path}, original));
    Library lib(path);
    QVERIFY(lib.load().isEmpty());
    const Entry plain{"甲\n乙", "#春,秋", "书", "李", "句子", "\\n", "王"};
    QCOMPARE(lib.entries(), QList<Entry>{plain});
    auto row = plain;
    row.tags = {"C#", "New York", "词\\n"};
    QVERIFY(lib.add(row).isEmpty());
    const QByteArray tagged = "#!Excerpt-cau-v4\n甲\\n乙|#春,秋|书|李|句子|\\n|王|||\n"
                              "甲\\n乙|#春,秋|书|李|句子|\\n|王|C#,New York,词\\n||\n";
    QCOMPARE(readFile(path), tagged);
    row.translation = "one\\n\n\n二😀\\";
    QVERIFY(lib.add(row).isEmpty());
    row.translationLanguage = "英语";
    QVERIFY(lib.add(row).isEmpty());
    QVERIFY(lib.add(row).contains("重复"));
    const QByteArray full = tagged +
        "甲\\n乙|#春,秋|书|李|句子|\\n|王|C#,New York,词\\n|one\\\\n\\n\\n二😀\\\\|\n"
        "甲\\n乙|#春,秋|书|李|句子|\\n|王|C#,New York,词\\n|one\\\\n\\n\\n二😀\\\\|英语\n";
    QCOMPARE(readFile(path), full);
    Library reopened(path);
    QVERIFY(reopened.load().isEmpty());
    QCOMPARE(reopened.entries(), lib.entries());
    QVERIFY(reopened.exportFile({output}).isEmpty());
    QCOMPARE(readFile(output), full);

    Library copy(dir.filePath("copy.cau"));
    QVERIFY(copy.load().isEmpty());
    QVERIFY(copy.add(plain).isEmpty());
    int count = -1;
    QVERIFY(copy.importFile(output, {}, count).isEmpty());
    QCOMPARE(count, 3);
    QCOMPARE(copy.entries(), lib.entries());
    QVERIFY(copy.importFile(output, {}, count).isEmpty());
    QCOMPARE(count, 0);
}

void LibraryTest::translation_only()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("db.cau");
    const QByteArray old = "#!Excerpt-cau-v4|#标签|书|李|句子|\\n\n";
    QVERIFY(Files::writeBytes({path}, old));
    Library lib(path);
    QVERIFY(lib.load().isEmpty());
    const Entry literal{"#!Excerpt-cau-v4", "#标签", "书", "李", "句子", "\\n"};
    QCOMPARE(lib.entries(), QList<Entry>{literal});
    auto row = first;
    row.translation = "second";
    QVERIFY(lib.add(row).isEmpty());
    QCOMPARE(readFile(path), QByteArray("#!Excerpt-cau-v4\n#!Excerpt-cau-v4|#标签|书|李|句子|\\n||||\n"
                                        "乙||||词语||||second|\n"));
    Library reopened(path);
    QVERIFY(reopened.load().isEmpty());
    QCOMPARE(reopened.entries(), lib.entries());
}

void LibraryTest::malformed_annotations()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("db.cau");
    const auto input = dir.filePath("input.cau");
    Library lib(path);
    QVERIFY(lib.load().isEmpty());
    QVERIFY(lib.add(first).isEmpty());
    const QByteArray header = "#!Excerpt-cau-v4\n";
    const QByteArray line = "甲||||句子|||标签|text|英语\n";
    const auto prefix = header + line;
    for (const auto &bad : QList<QByteArray>{
             line, "#!Excerpt-cau-v2\n" + line, "#!Excerpt-cau-v3\n" + line, header,
             prefix + "甲||||句子|||标签|text\n", prefix + "甲||||句子|||标签|text|英语|\n",
             prefix + "甲||||句子|||a,,b||\n", prefix + "甲||||句子|||a；b||\n",
             prefix + "甲||||句子|||a,A||\n", prefix + "甲||||句子|||a|\\q|英语\n",
             prefix + "甲||||句子|||a|尾\\|英语\n", prefix + "甲\\q||||句子|||||\n"}) {
        QVERIFY(Files::writeBytes({input, true}, bad));
        Library broken(input);
        QVERIFY(!broken.load().isEmpty());
        int count = -1;
        QVERIFY(!lib.importFile(input, {}, count).isEmpty());
        QCOMPARE(count, 0);
        QCOMPARE(lib.entries(), QList<Entry>{first});
        QCOMPARE(readFile(path), firstLine);
    }
    const auto legacy = dir.filePath("old.file");
    QVERIFY(Files::writeBytes({legacy}, prefix));
    int count = -1;
    QVERIFY(!lib.importFile(legacy, {}, count).isEmpty());
    QCOMPARE(count, 0);
}

void LibraryTest::multiline()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("db.cau");
    const auto output = dir.filePath("export.cau");
    const QByteArray original = "甲\\n乙|春|书|李|句子|\\n\n";
    QVERIFY(Files::writeBytes({path}, original));
    Library lib(path);
    QVERIFY(lib.load().isEmpty());
    QCOMPARE(lib.entries().first().text, "甲\\n乙");
    QVERIFY(lib.exportFile({output}).isEmpty());
    QCOMPARE(readFile(output), original);

    Entry entry{"甲\n乙", "春", "书", "李", "句子", "\\n"};
    QVERIFY(lib.add(entry).isEmpty());
    QVERIFY(!lib.add(entry).isEmpty());
    entry.text = "\n上句\\\n\n下句😀\\n\n";
    QVERIFY(lib.add(entry).isEmpty());
    QVERIFY(lib.exportFile({output, true}).isEmpty());
    const auto bytes = readFile(output);
    QCOMPARE(bytes, readFile(path));
    QVERIFY(bytes.startsWith("#!Excerpt-cau-v2\n"));
    Library reopened(path);
    QVERIFY(reopened.load().isEmpty());
    QCOMPARE(reopened.entries().size(), 3);
    QCOMPARE(reopened.entries()[0].text, "甲\\n乙");
    QCOMPARE(reopened.entries()[1].text, "甲\n乙");
    QCOMPARE(reopened.entries()[2].text, entry.text);
    QCOMPARE(reopened.entries()[2].meaning, "\\n");

    auto crlf = bytes.trimmed();
    crlf.replace("\n", "\r\n");
    QVERIFY(Files::writeBytes({output, true}, crlf));
    Library imported(dir.filePath("copy.cau"));
    QVERIFY(imported.load().isEmpty());
    int added = 0;
    QVERIFY(imported.importFile(output, {}, added).isEmpty());
    QCOMPARE(added, 3);
    QCOMPARE(imported.entries().last().text, entry.text);
    QVERIFY(imported.importFile(output, {}, added).isEmpty());
    QCOMPARE(added, 0);
    for (auto bad : {"\\q", "尾部\\"}) {
        const auto broken = QByteArray("#!Excerpt-cau-v2\n新||||句子|\n") + bad + "||||句子|\n";
        QVERIFY(Files::writeBytes({output, true}, broken));
        QVERIFY(!lib.importFile(output, {}, added).isEmpty());
        QCOMPARE(added, 0);
        QCOMPARE(lib.entries().size(), 3);
        QCOMPARE(readFile(path), bytes);
    }
}

void LibraryTest::migrate()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Library lib(dir.filePath("db.cau"));
    QVERIFY(lib.load().isEmpty());
    QVERIFY(lib.add(first).isEmpty());
    const auto source = dir.filePath("旧摘录.file");
    const QByteArray ten("𠮷二三四五六七八九十");
    const QByteArray shortRow = ten + "|春||李";
    const QByteArray longRow = ten + "一|||";
    const QByteArray bytes = "\xef\xbb\xbf" + shortRow + "\r\n" + longRow + "\n" + shortRow;
    QVERIFY(Files::writeBytes({source}, bytes));
    int count = -1;
    QVERIFY(lib.importFile(source, {}, count).isEmpty());
    QCOMPARE(count, 2);
    QCOMPARE(lib.entries()[1].type, "词语");
    QCOMPARE(lib.entries()[2].type, "句子");
    QVERIFY(lib.entries()[2].meaning.isEmpty());
    QVERIFY(lib.importFile(source, "词语", count).isEmpty());
    QCOMPARE(count, 0);
    QVERIFY(lib.importFile(source, "句子", count).isEmpty());
    QCOMPARE(count, 1);
    QCOMPARE(readFile(source), bytes);

    const auto six = dir.filePath("new.cau");
    const auto extra = ten + "|秋||李|词语| 义 ";
    QVERIFY(Files::writeBytes({six}, extra));
    QVERIFY(lib.importFile(six, {}, count).isEmpty());
    QCOMPARE(count, 1);
    QCOMPARE(readFile(six), extra);
    const auto out = dir.filePath("out.cau");
    QVERIFY(lib.exportFile({out}).isEmpty());
    const auto expected = firstLine + shortRow + "|词语|\n" + longRow + "|句子|\n"
        + shortRow + "|句子|\n" + extra + "\n";
    QCOMPARE(readFile(out), expected);
    Library roundTrip(dir.filePath("round.cau"));
    QVERIFY(roundTrip.load().isEmpty());
    QVERIFY(roundTrip.importFile(out, {}, count).isEmpty());
    QCOMPARE(count, 5);
    QCOMPARE(readFile(dir.filePath("round.cau")), expected);

    // Duplicate-only imports must not normalize a pre-existing file's line endings.
    const auto existing = dir.filePath("existing.cau");
    const auto original = QByteArray("乙||||词语|\r\n丙||||词语|");
    QVERIFY(Files::writeBytes({existing}, original));
    Library unchanged(existing);
    QVERIFY(unchanged.load().isEmpty());
    QVERIFY(Files::writeBytes({six, true}, firstLine + nextLine));
    QVERIFY(unchanged.importFile(six, {}, count).isEmpty());
    QCOMPARE(count, 0);
    QCOMPARE(readFile(existing), original);

    const QByteArray repeated = firstLine + firstLine + nextLine;
    QVERIFY(Files::writeBytes({existing, true}, repeated));
    QVERIFY(unchanged.load().isEmpty());
    QCOMPARE(unchanged.initialCount(), 2);
    QCOMPARE(unchanged.entries().size(), 2);
    QCOMPARE(unchanged.review().size(), 2);
    QCOMPARE(unchanged.entries()[1].text, second.text);
    QCOMPARE(readFile(existing), repeated);
}

void LibraryTest::safe_io()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("db.cau");
    const auto source = dir.filePath("input.cau");
    int count = 5;
    Library lib(path);
    QVERIFY(lib.load().isEmpty());
    QVERIFY(!lib.exportFile({dir.filePath("./db.cau"), true}).isEmpty());
    QVERIFY(!QFileInfo::exists(path));
    QVERIFY(Files::writeBytes({source}, nextLine));
    // A file appears after startup. Both first-save attempts must be create-only.
    QVERIFY(Files::writeBytes({path}, "foreign"));
    QVERIFY(!lib.add(first).isEmpty());
    QVERIFY(!lib.importFile(source, {}, count).isEmpty());
    QCOMPARE(count, 0);
    QVERIFY(lib.entries().isEmpty());
    QCOMPARE(readFile(path), QByteArray("foreign"));
    QVERIFY(QFile::remove(path));
    QVERIFY(lib.add(first).isEmpty());

    for (const auto &bad : {QByteArray("甲|缺列"), QByteArray("甲||||非法|"),
                            QByteArray("甲||||句子|\xff"), QByteArray("甲||||句子|\xe5"),
                            QByteArray("甲||\r||句子|"), QByteArray("  ||||句子|")}) {
        QVERIFY(Files::writeBytes({source, true}, nextLine + bad));
        count = -1;
        QVERIFY(!lib.importFile(source, {}, count).isEmpty());
        QCOMPARE(count, 0);
        QCOMPARE(lib.entries().size(), 1);
        QCOMPARE(lib.initialCount(), 0);
        QCOMPARE(readFile(path), firstLine);
    }
    count = -1;
    QVERIFY(lib.importFile({}, {}, count).isEmpty());
    QCOMPARE(count, 0);
    QVERIFY(lib.exportFile({}).isEmpty());
    QVERIFY(!lib.importFile(path, {}, count).isEmpty());
    QVERIFY(!lib.exportFile({dir.filePath("./db.cau"), true}).isEmpty());
    const auto alias = dir.filePath("alias.cau");
    std::error_code error;
    std::filesystem::create_hard_link(QFileInfo(path).filesystemFilePath(),
                                      QFileInfo(alias).filesystemFilePath(), error);
    if (!error) {
        QVERIFY(!lib.importFile(alias, {}, count).isEmpty());
        QVERIFY(!lib.exportFile({alias, true}).isEmpty());
    }
    QVERIFY(Files::writeBytes({source, true}, nextLine));
    QVERIFY(!lib.exportFile({source}).isEmpty());
    QCOMPARE(readFile(source), nextLine);

#ifdef Q_OS_UNIX
    // Keep contents readable and unchanged but prevent staging a replacement.
    for (bool importing : {false, true}) {
        QTemporaryDir folder;
        const QString destination = folder.filePath("store.cau");
        QVERIFY(Files::writeBytes({destination}, firstLine));
        Library store(destination);
        QVERIFY(store.load().isEmpty());
        const auto permissions = QFile::permissions(folder.path());
        auto restore = qScopeGuard([&] { QFile::setPermissions(folder.path(), permissions); });
        QVERIFY(QFile::setPermissions(folder.path(), QFile::ReadOwner | QFile::ExeOwner));
        if (QFileInfo(folder.path()).isWritable()) {
            // A privileged test process may ignore mode bits. A symlink to
            // identical bytes passes the snapshot check but not SDK publish.
            QVERIFY(QFile::setPermissions(folder.path(), permissions));
            QVERIFY(QFile::rename(destination, destination + ".saved"));
            QVERIFY(QFile::link(destination + ".saved", destination));
        }
        count = 0;
        auto write = [&] { return importing ? store.importFile(source, {}, count) : store.add(second); };
        QVERIFY(!write().isEmpty());
        QCOMPARE(count, 0);
        QCOMPARE(store.entries().size(), 1);
        QCOMPARE(store.initialCount(), 1);
        QCOMPARE(readFile(destination), firstLine);
        QVERIFY(QFile::setPermissions(folder.path(), permissions));
        if (QFileInfo(destination).isSymLink()) {
            QVERIFY(QFile::remove(destination));
            QVERIFY(QFile::rename(destination + ".saved", destination));
        }
        QVERIFY(write().isEmpty());
        QCOMPARE(store.entries().size(), 2);
        QCOMPARE(store.initialCount(), 1);
        QCOMPARE(readFile(destination), firstLine + nextLine);
    }
#endif

    // A concurrent edit remains intact and neither operation publishes a partial result.
    QVERIFY(Files::writeBytes({path, true}, firstLine + nextLine));
    QVERIFY(!lib.importFile(source, {}, count).isEmpty());
    QCOMPARE(count, 0);
    QVERIFY(!lib.add(second).isEmpty());
    QCOMPARE(lib.entries().size(), 1);
    QCOMPARE(readFile(path), firstLine + nextLine);
    QVERIFY(Files::writeBytes({path, true}, firstLine));
    QVERIFY(lib.importFile(source, {}, count).isEmpty());
    QCOMPARE(count, 1);
    QCOMPARE(lib.entries().size(), 2);
    QCOMPARE(readFile(path), firstLine + nextLine);
    QVERIFY(lib.exportFile({source, true}).isEmpty());
    QCOMPARE(readFile(source), firstLine + nextLine);
}

void LibraryTest::progress()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("db.cau");
    Library lib(path);
    QVERIFY(lib.load().isEmpty());
    QVERIFY(lib.add(first).isEmpty());
    QCOMPARE(lib.initialCount(), 0);
    QCOMPARE(lib.entries().size(), 1);
    Library again(path);
    QVERIFY(again.load().isEmpty());
    const auto source = dir.filePath("source.cau");
    QVERIFY(Files::writeBytes({source}, firstLine + nextLine));
    int count = -1;
    QVERIFY(again.importFile(source, {}, count).isEmpty());
    QCOMPARE(count, 1);
    QCOMPARE(again.search({}).size(), 2);
    QCOMPARE(again.review().size(), 2);
    QCOMPARE(again.initialCount(), 1);
    QCOMPARE(again.entries().size() - again.initialCount(), 1);
}

void LibraryTest::random_round()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Library lib(dir.filePath("db.cau"));
    QVERIFY(lib.load().isEmpty());
    for (const int size : {0, 1, 9, 10, 11}) {
        while (lib.entries().size() < size)
            QVERIFY(lib.add({QString::number(lib.entries().size()), {}, {}, {}, "词语", {}}).isEmpty());
        for (int i = 0; i < 20; ++i) {
            const auto order = lib.review();
            QCOMPARE(order.size(), std::min(size, 10));
            QCOMPARE(QSet<int>(order.begin(), order.end()).size(), order.size());
            for (int index : order) QVERIFY(index >= 0 && index < size);
        }
        for (int i = 0; i < size; ++i) QCOMPARE(lib.entries()[i].text, QString::number(i));
    }
}

QTEST_GUILESS_MAIN(LibraryTest)
#include "library_test.moc"
