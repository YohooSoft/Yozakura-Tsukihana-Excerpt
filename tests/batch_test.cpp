#include "library.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using tsukihana::windows::Files;

namespace {
const Entry first{"甲", {}, {}, {}, "词语", {}};
const Entry next{"乙", {}, {}, {}, "词语", {}};
const Entry last{"丙", {}, {}, {}, "词语", {}};
const QByteArray original("甲||||词语|\r\n乙||||词语|\r\n丙||||词语|");

QByteArray readFile(const QString &path)
{
    QByteArray bytes;
    QString error;
    if (!Files::readBytes(path, bytes, &error)) QTest::qFail(qPrintable(error), __FILE__, __LINE__);
    return bytes;
}

void checkCounts(const BatchResult &result, int added, int updated, int merged)
{
    QCOMPARE(result.added, added);
    QCOMPARE(result.updated, updated);
    QCOMPARE(result.merged, merged);
}
} // namespace

class BatchTest : public QObject {
    Q_OBJECT

private slots:
    void preview_and_roundtrip();
    void speaker_edits();
    void annotation_edits();
    void merge_into_unselected();
    void simultaneous_edits();
    void invalid_changes();
    void disk_conflicts();
    void retry_failed_save();
    void no_rewrite();
};

void BatchTest::preview_and_roundtrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("new/db.cau");
    Library lib(path);
    BatchResult result{1, 1, 1};
    const Entry row{"甲\n\n乙\\n😀", "春", "书 · 第1页", "李", "句子", "意思"};
    QList<BatchChange> changes{{-1, {}, row}, {-1, {}, row}};
    QList<Entry> expected{row};
    for (auto field : {&Entry::text, &Entry::theme, &Entry::source, &Entry::author,
                       &Entry::type, &Entry::meaning}) {
        auto variation = row;
        variation.*field = "知识笔记";
        QVERIFY(!(variation == row));
        changes.append({-1, {}, variation});
        expected.append(variation);
    }
    QVERIFY(!lib.batch(changes, result, true).isEmpty());
    checkCounts(result, 0, 0, 0);
    QVERIFY(lib.load().isEmpty());
    QVERIFY(lib.batch(changes, result, false).isEmpty());
    checkCounts(result, 7, 0, 1);
    QVERIFY(lib.entries().isEmpty());
    QVERIFY(!QFileInfo::exists(dir.filePath("new")));

    QVERIFY(lib.batch(changes, result, true).isEmpty());
    checkCounts(result, 7, 0, 1);
    QCOMPARE(lib.entries(), expected);
    QCOMPARE(lib.initialCount(), 0);
    QVERIFY(readFile(path).startsWith("#!Excerpt-cau-v2\n"));
    Library reopened(path);
    QVERIFY(reopened.load().isEmpty());
    QCOMPARE(reopened.entries(), expected);
}

void BatchTest::speaker_edits()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("db.cau");
    Library lib(path);
    QVERIFY(lib.load().isEmpty());
    auto spoken = first;
    spoken.speaker = "李";
    auto other = spoken;
    other.speaker = "王";
    BatchResult result;
    QVERIFY(lib.batch({{-1, {}, first}, {-1, {}, spoken}, {-1, {}, spoken},
                       {-1, {}, other}}, result, true).isEmpty());
    checkCounts(result, 3, 0, 1);
    QCOMPARE(lib.entries(), QList<Entry>({first, spoken, other}));
    QVERIFY(!lib.batch({{1, other, first}}, result, true).isEmpty());
    auto changed = other;
    changed.speaker = "张";
    const QList<BatchChange> edits{{1, spoken, changed}, {2, other, changed}};
    QVERIFY(lib.batch(edits, result, false).isEmpty());
    checkCounts(result, 0, 1, 1);
    QCOMPARE(lib.entries(), QList<Entry>({first, spoken, other}));
    QVERIFY(lib.batch(edits, result, true).isEmpty());
    checkCounts(result, 0, 1, 1);
    QCOMPARE(lib.entries(), QList<Entry>({first, changed}));
    QVERIFY(lib.batch({{1, changed, first}}, result, true).isEmpty());
    checkCounts(result, 0, 0, 1);
    QCOMPARE(readFile(path), QByteArray("甲||||词语|\n"));
}

void BatchTest::annotation_edits()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("db.cau");
    Library lib(path);
    QVERIFY(lib.load().isEmpty());
    QVERIFY(lib.add(first).isEmpty());
    auto tagged = first;
    tagged.tags = {"甲", "天干"};
    auto translated = tagged;
    translated.translation = "first\n甲";
    auto localized = translated;
    localized.translationLanguage = "英语";
    BatchResult result;
    const QList<BatchChange> changes{{0, first, tagged}, {-1, {}, translated},
                                     {-1, {}, localized}, {-1, {}, tagged}};
    QVERIFY(lib.batch(changes, result, false).isEmpty());
    checkCounts(result, 2, 1, 1);
    QCOMPARE(lib.entries(), QList<Entry>{first});
    QVERIFY(lib.batch(changes, result, true).isEmpty());
    checkCounts(result, 2, 1, 1);
    QCOMPARE(lib.entries(), QList<Entry>({tagged, translated, localized}));
    QVERIFY(readFile(path).startsWith("#!Excerpt-cau-v4\n"));
    Library reopened(path);
    QVERIFY(reopened.load().isEmpty());
    QCOMPARE(reopened.entries(), lib.entries());
    for (const auto &stale : QList<BatchChange>{{0, first, next}, {1, tagged, next},
                                                {2, translated, next}}) {
        QVERIFY(!lib.batch({stale}, result, true).isEmpty());
        checkCounts(result, 0, 0, 0);
    }
    QVERIFY(lib.batch({{0, tagged, first}, {1, translated, first}, {2, localized, first}},
                      result, true).isEmpty());
    checkCounts(result, 0, 1, 2);
    QCOMPARE(readFile(path), QByteArray("甲||||词语|\n"));
}

void BatchTest::merge_into_unselected()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("db.cau");
    QVERIFY(Files::writeBytes({path}, original));
    Library lib(path);
    QVERIFY(lib.load().isEmpty());
    const QList<BatchChange> changes{{0, first, last}};
    BatchResult result;
    QVERIFY(lib.batch(changes, result, false).isEmpty());
    checkCounts(result, 0, 0, 1);
    QCOMPARE(lib.entries(), QList<Entry>({first, next, last}));
    QCOMPARE(readFile(path), original);

    QVERIFY(lib.batch(changes, result, true).isEmpty());
    checkCounts(result, 0, 0, 1);
    QCOMPARE(lib.entries(), QList<Entry>({next, last}));
    QCOMPARE(lib.initialCount(), 3);
    QCOMPARE(readFile(path), QByteArray("乙||||词语|\n丙||||词语|\n"));
    QVERIFY(!lib.batch(changes, result, true).isEmpty());
    checkCounts(result, 0, 0, 0);
}

void BatchTest::simultaneous_edits()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("db.cau");
    QVERIFY(Files::writeBytes({path}, original));
    Library lib(path);
    QVERIFY(lib.load().isEmpty());
    BatchResult result;
    const QList<BatchChange> swap{{1, next, first}, {0, first, next}};
    QVERIFY(lib.batch(swap, result, true).isEmpty());
    checkCounts(result, 0, 2, 0);
    QCOMPARE(lib.entries(), QList<Entry>({next, first, last}));

    const Entry changed{"上\n下", "主题", "页码", {}, "句子", {}};
    const QList<BatchChange> mixed{{-1, {}, changed}, {2, last, changed}, {-1, {}, last},
                                   {0, next, changed}, {1, first, first}, {-1, {}, next}};
    QVERIFY(lib.batch(mixed, result, false).isEmpty());
    checkCounts(result, 2, 1, 2);
    QVERIFY(lib.batch(mixed, result, true).isEmpty());
    checkCounts(result, 2, 1, 2);
    QCOMPARE(lib.entries(), QList<Entry>({changed, first, last, next}));
    Library reopened(path);
    QVERIFY(reopened.load().isEmpty());
    QCOMPARE(reopened.entries(), lib.entries());
}

void BatchTest::invalid_changes()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("db.cau");
    QVERIFY(Files::writeBytes({path}, original));
    Library lib(path);
    QVERIFY(lib.load().isEmpty());
    const Entry changed{"正文", "春", "书", "李", "句子", "意思"};
    auto stale = next;
    stale.meaning = "有差异";
    for (const auto &bad : QList<BatchChange>{
             {-2, {}, changed}, {3, last, changed}, {1, stale, changed}, {0, first, first},
             {1, next, {" \n", {}, {}, {}, "句子", {}}},
             {1, next, {"文", "|", {}, {}, "词语", {}}},
             {-1, {}, {"文", {}, "书\n", {}, "词语", {}}},
             {-1, {}, {"文", {}, {}, "\r", "词语", {}}},
             {-1, {}, {"文", {}, {}, {}, "未知", {}}},
             {-1, {}, {"文", {}, {}, {}, "句子", {}, "张\n李"}},
             {1, next, {"文", {}, {}, {}, "句子", {}, {}, {"标签、二"}}},
             {1, next, {"文", {}, {}, {}, "句子", {}, {}, {}, "a|b"}},
             {-1, {}, {"文", {}, {}, {}, "句子", QString(QChar(0xd800))}}}) {
        const QList<BatchChange> changes{{0, first, changed}, {-1, {}, first}, bad};
        for (bool apply : {false, true}) {
            BatchResult result{1, 1, 1};
            QVERIFY(lib.batch(changes, result, apply).contains("第 3 条"));
            checkCounts(result, 0, 0, 0);
            QCOMPARE(lib.entries(), QList<Entry>({first, next, last}));
            QCOMPARE(readFile(path), original);
        }
    }
}

void BatchTest::disk_conflicts()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("db.cau");
    Library lib(path);
    QVERIFY(lib.load().isEmpty());
    BatchResult result;
    QList<BatchChange> changes{{-1, {}, first}};
    QVERIFY(lib.batch(changes, result, false).isEmpty());
    QVERIFY(Files::writeBytes({path}, original));
    QVERIFY(!lib.batch(changes, result, true).isEmpty());
    checkCounts(result, 0, 0, 0);
    QVERIFY(lib.entries().isEmpty());
    QCOMPARE(readFile(path), original);

    QVERIFY(lib.load().isEmpty());
    changes = {{0, first, next}, {-1, {}, first}};
    QVERIFY(lib.batch(changes, result, false).isEmpty());
    const QByteArray foreign("外部变更||||句子|\n");
    QVERIFY(Files::writeBytes({path, true}, foreign));
    for (bool apply : {true, false}) {
        QVERIFY(!lib.batch(changes, result, apply).isEmpty());
        checkCounts(result, 0, 0, 0);
        QCOMPARE(lib.entries(), QList<Entry>({first, next, last}));
        QCOMPARE(readFile(path), foreign);
    }
    QVERIFY(Files::writeBytes({path, true}, original));
    QVERIFY(lib.batch(changes, result, true).isEmpty());
    QCOMPARE(lib.entries(), QList<Entry>({next, last, first}));
}

void BatchTest::retry_failed_save()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto parent = dir.filePath("new");
    const auto path = dir.filePath("new/db.cau");
    Library lib(path);
    QVERIFY(lib.load().isEmpty());
    const QList<BatchChange> changes{{-1, {}, first}, {-1, {}, next}, {-1, {}, first}};
    BatchResult result;
    QVERIFY(lib.batch(changes, result, false).isEmpty());
    checkCounts(result, 2, 0, 1);
    QVERIFY(Files::writeBytes({parent}, "occupied"));
    QVERIFY(!lib.batch(changes, result, true).isEmpty());
    checkCounts(result, 0, 0, 0);
    QVERIFY(lib.entries().isEmpty());
    QCOMPARE(readFile(parent), QByteArray("occupied"));
    QVERIFY(QFile::remove(parent));
    QVERIFY(lib.batch(changes, result, true).isEmpty());
    checkCounts(result, 2, 0, 1);
    QCOMPARE(lib.entries(), QList<Entry>({first, next}));
    QCOMPARE(readFile(path), QByteArray("甲||||词语|\n乙||||词语|\n"));
}

void BatchTest::no_rewrite()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("db.cau");
    QVERIFY(Files::writeBytes({path}, original));
    Library lib(path);
    QVERIFY(lib.load().isEmpty());
    BatchResult result{1, 1, 1};
    QVERIFY(lib.batch({}, result, true).isEmpty());
    checkCounts(result, 0, 0, 0);
    QVERIFY(lib.batch({{-1, {}, next}, {0, first, first}}, result, true).isEmpty());
    checkCounts(result, 0, 0, 1);
    QCOMPARE(readFile(path), original);
}

QTEST_GUILESS_MAIN(BatchTest)
#include "batch_test.moc"
