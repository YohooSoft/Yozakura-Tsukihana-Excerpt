#include "sample_pdf.h"
#include "test_server.h"
#include <QSettings>
#include "ui_session.h"
#include <QProcess>
#include <QScopeGuard>

namespace {
bool closeWith(WorkspaceWindow &window, const QString &choice)
{
    return answerSheets(window, [&] { window.close(); }, [&](QDialog *dialog) {
        auto *button = dialog->findChild<QPushButton *>(choice);
        if (!button || !button->isVisible()) return false;
        button->click();
        return true;
    });
}

bool selectExport(WorkspaceWindow &window, QPushButton *button, const QString &path, bool cancel,
                  const QString &replacement = {})
{
    return answerSheets(window, [&] { button->click(); }, [&](QDialog *dialog) {
        auto *picker = qobject_cast<FileDialog *>(dialog);
        if (!picker) {
            if (replacement.isEmpty()) return false;
            auto *choice = dialog->findChild<QPushButton *>(replacement);
            if (!choice || !choice->isVisible() || !choice->isEnabled()) return false;
            choice->click();
            // Cancelling the SDK confirmation returns to the original save dialog.
            if (replacement == "dialogCancel") {
                if (auto *parent = qobject_cast<FileDialog *>(dialog->parentWidget()))
                    QTimer::singleShot(0, parent, &QDialog::reject);
            }
            return true;
        }
#ifdef EXCERPT_USE_SDK
        const QFileInfo info(path);
        if (!picker->setDirectory(info.absolutePath())) return false;
        picker->setFileName(info.fileName());
        auto *action = picker->findChild<QPushButton *>(cancel ? "dialogCancel" : "dialogAccept");
        if (!action || !action->isEnabled()) return false;
        // Accepting a file can open a second modal dialog before click() returns.
        QTimer::singleShot(0, action, &QPushButton::click);
#else
        if (picker->acceptMode() != QFileDialog::AcceptSave) return false;
        // Qt keeps an actively edited file name when selectFile() is called.
        picker->setFocus();
        picker->selectFile(path);
        if (picker->selectedFiles().value(0) != path) return false;
        if (cancel) dialog->reject();
        else dialog->accept();
#endif
        return true;
    }, replacement.isEmpty() ? 1 : 2);
}

} // namespace

class UiTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, config.path());
    }
    void launch();
    void shortcuts();
    void replaceExport();
    void speaker();
    void pdfBatch();
    void assistant();
    void bookPicker();
    void bookDraftGuard();
    void bookRefresh();
    void bookMode_data();
    void bookMode();
    void bookUndo_data();
    void bookUndo();
    void assistantSafety();
    void classification();
    void guard();
    void capture_rows();
    void multiline();
    void filter_rows();
    void exchange();
    void progress();
    void random_round_data();
    void random_round();
private:
    QTemporaryDir config;
};

void UiTest::launch()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Session session(dir);
    QVERIFY(session.library.load().isEmpty());
    session.show();
    auto &window = session.window;
    auto *sidebar = window.findChild<QListWidget *>("tsukihanaSidebar");
    auto *results = window.findChild<QListWidget *>("results");
    QVERIFY(sidebar && results);
    QCOMPARE(results->count(), 0);
    const QStringList ids{"library", "capture", "assistant", "batch", "review", "progress"};
    QCOMPARE(window.pageIds(), ids);
    QCOMPARE(sidebar->count(), ids.size());
    for (bool compact : {false, true}) {
        window.resize(compact ? QSize(480, 500) : QSize(1130, 760));
        QTRY_COMPARE(window.isCompact(), compact);
        for (int row = 0; row < ids.size(); ++row) {
            if (!window.sidebarAction()->isChecked()) window.sidebarAction()->trigger();
            QTRY_VERIFY(sidebar->isVisible());
            const auto point = sidebar->visualItemRect(sidebar->item(row)).center();
            QVERIFY(sidebar->viewport()->rect().contains(point));
            QTest::mouseClick(sidebar->viewport(), Qt::LeftButton, {}, point);
            QTRY_COMPARE(window.currentPageId(), ids.at(row));
            QVERIFY(window.page(ids.at(row))->isVisible());
        }
    }
    QVERIFY(window.close());

    const QString legacy = dir.filePath("zhailu.cau");
    const QByteArray original("旧库|春|书|李|句子|义\r\n");
    QVERIFY(writeFile(legacy, original));
    auto env = QProcessEnvironment::systemEnvironment();
    for (const QString key : {"HOME", "XDG_DATA_HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME",
                              "XDG_RUNTIME_DIR", "XDG_STATE_HOME"}) {
        const auto subdir = dir.filePath(key);
        QVERIFY(QDir().mkdir(subdir));
        QVERIFY(QFile::setPermissions(subdir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        env.insert(key, subdir);
    }
    env.insert("QT_QPA_PLATFORM", "offscreen");
    env.insert("QT_LOGGING_RULES", "excerpt.startup.debug=true");
    env.insert("QT_MESSAGE_PATTERN", "%{message}");
    env.insert("PATH", dir.path());
    QProcess first, second;
    const auto cleanup = qScopeGuard([&] {
        for (auto *process : {&second, &first}) {
            if (process->state() == QProcess::NotRunning) continue;
            process->kill();
            process->waitForFinished(3000);
        }
    });
    for (auto *process : {&first, &second}) {
        process->setProgram(QCoreApplication::applicationDirPath() + "/Excerpt");
        process->setProcessEnvironment(env);
        process->setWorkingDirectory(dir.path());
        process->setProcessChannelMode(QProcess::MergedChannels);
    }
    first.start();
    QVERIFY2(first.waitForStarted(), qPrintable(first.errorString()));
    QByteArray output;
    QVERIFY2(QTest::qWaitFor([&] {
        output += first.readAll();
        return output.contains("excerpt-ready") || first.state() == QProcess::NotRunning;
    }, 8000), output.constData());
    QVERIFY2(output.contains("excerpt-ready 0"), output.constData());
#ifdef Q_OS_LINUX
    const auto db = env.value("XDG_DATA_HOME") + "/org.yohoosoft/org.yohoosoft.Excerpt/zhailu.cau";
    QVERIFY(QFileInfo(db).absoluteDir().exists());
    QVERIFY(!QFileInfo::exists(db));
#endif
    second.start();
    QVERIFY2(second.waitForFinished(5000), qPrintable(second.errorString()));
    QCOMPARE(second.exitStatus(), QProcess::NormalExit);
    QCOMPARE(second.exitCode(), 0);
    QVERIFY(!second.readAll().contains("excerpt-ready"));
    QCoreApplication::processEvents();
    QCOMPARE(first.state(), QProcess::Running);
    QFile file(legacy);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), original);
#ifdef Q_OS_LINUX
    first.kill();
    QVERIFY(first.waitForFinished(3000));
    const QByteArray stored = original + original + "旧库|春|书|李|句子|另一义\n";
    QVERIFY(writeFile(db, stored));
    for (const QString &target : {db, dir.filePath("existing.png")}) {
        if (target != db) QVERIFY(writeFile(target, stored));
        second.setArguments({"--preview", target});
        second.start();
        QVERIFY(second.waitForFinished(5000));
        QCOMPARE(second.exitStatus(), QProcess::NormalExit);
        QVERIFY(second.exitCode() != 0);
        QFile check(target);
        QVERIFY(check.open(QIODevice::ReadOnly));
        QCOMPARE(check.readAll(), stored);
    }
    first.start();
    QVERIFY(first.waitForStarted());
    output.clear();
    QVERIFY2(QTest::qWaitFor([&] {
        output += first.readAll();
        return output.contains("excerpt-ready 2");
    }, 8000), output.constData());
    first.kill();
    QVERIFY(first.waitForFinished(3000));
    const QByteArray damaged("甲|缺列");
    QVERIFY(writeFile(db, damaged));
    first.start();
    QVERIFY(first.waitForFinished(5000));
    QCOMPARE(first.exitStatus(), QProcess::NormalExit);
    QVERIFY(first.exitCode() != 0);
    output = first.readAll();
    QVERIFY(output.contains("无法读取摘录库"));
    QVERIFY(!output.contains("excerpt-ready"));
    QFile broken(db);
    QVERIFY(broken.open(QIODevice::ReadOnly));
    QCOMPARE(broken.readAll(), damaged);
#endif
}

void UiTest::guard()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Session session(dir);
    QVERIFY(session.library.load().isEmpty());
    session.show();
    auto &window = session.window;
    QVERIFY(window.setCurrentPage("capture"));
    auto *text = session.body();
    auto *theme = session.edit("theme");
    auto *save = session.button("save");
    auto *status = session.label("captureStatus");
    QVERIFY(text && theme && save && status);
    text->setPlainText("   ");
    save->click();
    QVERIFY(session.library.entries().isEmpty());
    QCOMPARE(text->toPlainText(), "   ");
    text->setPlainText("草稿");
    for (const QString value : {"春|雨", "春\r雨", "春\n雨"}) {
        theme->setText(value);
        save->click();
        QVERIFY(!status->text().isEmpty());
        QVERIFY(session.library.entries().isEmpty());
        QCOMPARE(theme->text(), value);
    }
    theme->setText("春");
    QVERIFY(window.setCurrentPage("library"));
    QVERIFY(closeWith(window, "dialogCancel"));
    QVERIFY(window.isVisible());
    QCOMPARE(text->toPlainText(), "草稿");
    QCOMPARE(theme->text(), "春");
    QVERIFY(session.library.entries().isEmpty());

    // Introduce a conflicting destination after load. This fails even as root.
    const auto path = dir.filePath("zhailu.cau");
    QVERIFY(QDir().mkdir(path));
    QVERIFY(closeWith(window, "dialogAccept"));
    QVERIFY(window.isVisible());
    QVERIFY(!status->text().isEmpty());
    QCOMPARE(text->toPlainText(), "草稿");
    QCOMPARE(theme->text(), "春");
    QVERIFY(session.library.entries().isEmpty());
    QVERIFY(QDir().rmdir(path));
    QVERIFY(closeWith(window, "dialogAccept"));
    QVERIFY(!window.isVisible());
    QCOMPARE(session.library.entries().size(), 1);

    Session next(dir);
    QVERIFY(next.library.load().isEmpty());
    QCOMPARE(next.library.entries().size(), 1);
    QCOMPARE(next.library.entries().first().text, "草稿");
    next.show();
    QVERIFY(next.window.setCurrentPage("capture"));
    QVERIFY(next.body());
    next.body()->setPlainText("放弃此条");
    QVERIFY(closeWith(next.window, "dialogDiscard"));
    QVERIFY(!next.window.isVisible());
    QCOMPARE(next.library.entries().size(), 1);
    Library reopened(path);
    QVERIFY(reopened.load().isEmpty());
    QCOMPARE(reopened.entries().size(), 1);
    QCOMPARE(reopened.entries().first().text, "草稿");
}

void UiTest::capture_rows()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Session session(dir);
    QVERIFY(session.library.load().isEmpty());
    session.show();
    QVERIFY(session.window.setCurrentPage("capture"));
    auto *text = session.body();
    auto *theme = session.edit("theme");
    auto *source = session.edit("source");
    auto *author = session.edit("author");
    auto *meaning = session.edit("meaning");
    auto *type = session.window.findChild<QComboBox *>("type");
    auto *save = session.button("save");
    auto *status = session.label("captureStatus");
    QVERIFY(text && theme && source && author && meaning && type && save && status);
    QCOMPARE(type->currentText(), "句子");
    source->setText("书");
    author->setText("李");
    const auto fill = [&] {
        text->setPlainText("甲 乙");
        theme->setText("春");
        type->setCurrentText("知识笔记");
        meaning->setText("义");
    };
    fill();
    save->click();
    QCOMPARE(session.library.entries().size(), 1);
    QVERIFY(text->toPlainText().isEmpty() && theme->text().isEmpty() && meaning->text().isEmpty());
    QCOMPARE(source->text(), "书");
    QCOMPARE(author->text(), "李");
    fill();
    save->click();
    QCOMPARE(session.library.entries().size(), 1);
    QVERIFY(status->text().contains("重复") || status->text().contains("已存在"));
    QCOMPARE(text->toPlainText(), "甲 乙");
    author->setText("杜");
    save->click();
    QCOMPARE(session.library.entries().size(), 2);
    fill();
    meaning->setText("另义");
    save->click();
    QCOMPARE(session.library.entries().size(), 3);
    const QString longText(40000, QChar(0x7532));
    text->setPlainText(longText);
    meaning->setText(longText);
    save->click();
    QCOMPARE(session.library.entries().size(), 4);
    QVERIFY(session.window.close());
    Library reopened(dir.filePath("zhailu.cau"));
    QVERIFY(reopened.load().isEmpty());
    QCOMPARE(reopened.entries().size(), 4);
    QCOMPARE(reopened.entries()[3].text, longText);
    QCOMPARE(reopened.entries()[3].meaning, longText);
    for (int i = 0; i < 3; ++i) {
        const auto &row = reopened.entries().at(i);
        QCOMPARE(row.text, "甲 乙");
        QCOMPARE(row.theme, "春");
        QCOMPARE(row.source, "书");
        QCOMPARE(row.author, i ? "杜" : "李");
        QCOMPARE(row.type, "知识笔记");
        QCOMPARE(row.meaning, i == 2 ? "另义" : "义");
    }
}

void UiTest::multiline()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Session session(dir);
    QVERIFY(session.library.load().isEmpty());
    session.show();
    QVERIFY(session.window.setCurrentPage("capture"));
    auto *body = session.body();
    QVERIFY(body && session.button("save"));
    body->setFocus();
    body->setPlainText("   \n ");
    session.button("save")->click();
    QVERIFY(session.library.entries().isEmpty());
    body->setPlainText("上句");
    body->moveCursor(QTextCursor::End);
    QTest::keyClick(body, Qt::Key_Return);
    QTest::keyClick(body, Qt::Key_Return);
    body->insertPlainText("下句");
    const QString expected = "上句\n\n下句";
    QCOMPARE(body->toPlainText(), expected);
    QVERIFY(session.library.entries().isEmpty());
    QVERIFY(session.window.setCurrentPage("library"));
    QVERIFY(session.window.setCurrentPage("capture"));
    QCOMPARE(body->toPlainText(), expected);
    session.button("save")->click();
    QCOMPARE(session.library.entries().size(), 1);
    QCOMPARE(session.library.entries().first().text, expected);
    QVERIFY(body->toPlainText().isEmpty());
    QVERIFY(session.window.close());

    Session reopened(dir);
    QVERIFY(reopened.library.load().isEmpty());
    reopened.show();
    reopened.edit("query")->setText("下句");
    auto *list = reopened.window.findChild<QListWidget *>("results");
    QVERIFY(list);
    QCOMPARE(list->count(), 1);
    QVERIFY(!list->item(0)->text().contains('\n'));
    QCOMPARE(reopened.label("detailText")->text(), expected);
    QVERIFY(reopened.window.setCurrentPage("review"));
    reopened.button("reviewNext")->click();
    QCOMPARE(reopened.label("reviewText")->text(), expected);
}

void UiTest::filter_rows()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(writeFile(dir.filePath("zhailu.cau"),
                      "夏|春|书|李|词语|义\n"
                      "春雨|春天|书|李|词语|义\n"
                      "春雨|春|书二|李|词语|义\n"
                      "春雨|春|书|李二|词语|义\n"
                      "春雨|春|书|李|句子|义\n"
                      "春雨|春|书|李|词语|义\n"));
    Session session(dir);
    QVERIFY(session.library.load().isEmpty());
    session.show();
    auto &window = session.window;
    QVERIFY(window.setCurrentPage("library"));
    auto *query = session.edit("query");
    auto *theme = session.edit("filterTheme");
    auto *source = session.edit("filterSource");
    auto *author = session.edit("filterAuthor");
    auto *type = window.findChild<QComboBox *>("filterType");
    auto *results = window.findChild<QListWidget *>("results");
    auto *detail = session.label("detailText");
    auto *citation = session.label("detailCitation");
    auto *category = session.label("detailCategory");
    auto *meaning = session.label("detailMeaning");
    auto *reset = session.button("resetFilters");
    QVERIFY(query && theme && source && author && type && results && detail && citation && category && meaning && reset);
    QCOMPARE(results->count(), 6);
    QVERIFY(reset->isHidden());
    QCOMPARE(results->item(5)->text(), "春雨");
    query->setText("雨");
    QVERIFY(!reset->isHidden());
    theme->setText("春");
    source->setText("书");
    author->setText("李");
    type->setCurrentText("词语");
    QTRY_COMPARE(results->count(), 1);
    results->setCurrentRow(0);
    QCOMPARE(detail->text(), "春雨");
    QCOMPARE(category->text(), "词语  ·  春");
    QCOMPARE(citation->text(), "李《书》");
    QCOMPARE(meaning->text(), "义");
    query->setText("雪");
    QTRY_COMPARE(results->count(), 0);
    QVERIFY(!detail->text().contains("春雨"));
    QVERIFY(citation->text().isEmpty());
    QVERIFY(category->text().isEmpty());
    QVERIFY(!meaning->text().contains("义"));
    reset->click();
    QVERIFY(reset->isHidden());
    QCOMPARE(results->count(), 6);
    theme->setText("秋");
    QVERIFY(!reset->isHidden());
    reset->click();
    QVERIFY(reset->isHidden());
    QVERIFY(query->text().isEmpty() && theme->text().isEmpty() && source->text().isEmpty() &&
            author->text().isEmpty());
    QCOMPARE(type->currentText(), "全部类型");
    QVERIFY(session.library.add({"泉", "春", {}, {}, "词语", {}}).isEmpty());
    QVERIFY(session.library.add({"泉", {}, {}, "春", "词语", {}}).isEmpty());
    query->setText("泉");
    QCOMPARE(results->count(), 2);
    results->setCurrentRow(0);
    QCOMPARE(category->text(), "词语  ·  春");
    QVERIFY(citation->isHidden());
    results->setCurrentRow(1);
    QCOMPARE(citation->text(), "作者 春");
    QCOMPARE(category->text(), "词语");
    QVERIFY(session.library.add({"云", {}, "书", {}, "句子", {}}).isEmpty());
    QVERIFY(session.library.add({"云", {}, "《书》", {}, "句子", {}}).isEmpty());
    query->setText("云");
    QCOMPARE(citation->text(), "《书》");
    results->setCurrentRow(1);
    QCOMPARE(citation->text(), "《书》");
}

void UiTest::shortcuts()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Session session(dir);
    QVERIFY(session.library.load().isEmpty());
    session.show();
    auto &window = session.window;
    window.resize(360, 680);
    QTRY_VERIFY(window.isCompact());
    QTRY_VERIFY(window.isActiveWindow());
    QTest::keyClick(&window, Qt::Key_N, Qt::ControlModifier);
    QTRY_COMPARE(window.currentPageId(), "capture");
    QVERIFY(session.body());
    session.body()->setPlainText("第一行\n第二行");
    QTest::keyClick(session.body(), Qt::Key_S, Qt::ControlModifier);
    QTRY_COMPARE(session.library.entries().size(), 1);
    QCOMPARE(session.library.entries().first().text, "第一行\n第二行");
    QTest::keyClick(&window, Qt::Key_F, Qt::ControlModifier);
    QTRY_COMPARE(window.currentPageId(), "library");
    QVERIFY(session.edit("query"));
    QTRY_VERIFY(session.edit("query")->hasFocus());
    QCOMPARE(session.library.entries().size(), 1);
}

void UiTest::replaceExport()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Session session(dir);
    QVERIFY(session.library.load().isEmpty());
    QVERIFY(session.library.add({"甲", {}, {}, {}, "句子", {}}).isEmpty());
    session.show();
    auto *save = session.button("export");
    QVERIFY(save);
    const auto path = dir.filePath("已有.cau");
    QVERIFY(writeFile(path, "保留"));
    QFile output(path);
    QVERIFY(selectExport(session.window, save, path, false, "dialogCancel"));
    QVERIFY(output.open(QIODevice::ReadOnly));
    QCOMPARE(output.readAll(), QByteArray("保留"));
    output.close();
    QVERIFY(selectExport(session.window, save, path, false, "dialogAccept"));
    QVERIFY(output.open(QIODevice::ReadOnly));
    QCOMPARE(output.readAll(), QByteArray("甲||||句子|\n"));
}

void UiTest::exchange()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto input = dir.filePath("old.file");
    const auto output = dir.filePath("export.cau");
    const QByteArray original("🍂二三四五六七八九十|秋|书|李\r\n"
                              "一二三四五六七八九十甲|春|诗|杜");
    QVERIFY(writeFile(input, original));
    Session session(dir);
    QVERIFY(session.library.load().isEmpty());
    session.show();
    auto *open = session.button("import");
    auto *save = session.button("export");
    auto *status = session.label("fileStatus");
    auto *query = session.edit("query");
    auto *results = session.window.findChild<QListWidget *>("results");
    QVERIFY(open && save && status && query && results);
    QVERIFY(selectImport(session.window, open, input, ShortText::Cancel));
    QVERIFY(session.library.entries().isEmpty());
    QVERIFY(!QFile::exists(dir.filePath("zhailu.cau")));
    QVERIFY(selectImport(session.window, open, input, ShortText::Default));
    QCOMPARE(status->text(), "已导入 2 条新摘录");
    QCOMPARE(results->count(), 2);
    const auto &rows = session.library.entries();
    QCOMPARE(rows.size(), 2);
    QCOMPARE(rows.at(0).type, "词语");
    QCOMPARE(rows.at(1).type, "句子");
    QVERIFY(selectImport(session.window, open, input, ShortText::Sentence));
    QCOMPARE(status->text(), "已导入 1 条新摘录");
    QCOMPARE(rows.size(), 3);
    QCOMPARE(rows.at(2).type, "句子");
    QCOMPARE(rows.at(2).text, rows.at(0).text);
    QFile source(input);
    QVERIFY(source.open(QIODevice::ReadOnly));
    QCOMPARE(source.readAll(), original);

    query->setText("甲");
    QCOMPARE(results->count(), 1);
    QVERIFY(selectExport(session.window, save, output, true));
    QVERIFY(!QFile::exists(output));
    QVERIFY(selectExport(session.window, save, output, false));
    QFile file(output);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), QByteArray("🍂二三四五六七八九十|秋|书|李|词语|\n"
                                        "一二三四五六七八九十甲|春|诗|杜|句子|\n"
                                        "🍂二三四五六七八九十|秋|书|李|句子|\n"));
    Library reopened(output);
    QVERIFY(reopened.load().isEmpty());
    QCOMPARE(reopened.entries().size(), 3);
}

void UiTest::progress()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    {
        Session session(dir);
        QVERIFY(session.library.load().isEmpty());
        session.show();
        QVERIFY(session.window.setCurrentPage("capture"));
        QVERIFY(session.body() && session.button("save"));
        session.body()->setPlainText("甲");
        session.button("save")->click();
        QVERIFY(session.window.setCurrentPage("progress"));
        QVERIFY(session.label("progressSummary") && session.label("growth"));
        QCOMPARE(session.label("progressSummary")->text(), "共 1 条 · 本次新增 1 条");
        QVERIFY(session.label("growth")->text().contains("暂无可比基数"));
    }

    Session session(dir);
    QVERIFY(session.library.load().isEmpty());
    QCOMPARE(session.library.initialCount(), 1);
    session.show();
    QVERIFY(session.window.setCurrentPage("library"));
    auto *importButton = session.button("import");
    auto *query = session.edit("query");
    auto *results = session.window.findChild<QListWidget *>("results");
    auto *review = session.button("reviewNext");
    auto *summary = session.label("progressSummary");
    auto *growth = session.label("growth");
    QVERIFY(importButton && query && results && review && summary && growth);
    const auto path = dir.filePath("batch.cau");
    QVERIFY(writeFile(path, "乙||||句子|\n甲||||句子|\n"));
    QVERIFY(selectImport(session.window, importButton, {}));
    QCOMPARE(session.library.entries().size(), 1);
    query->setText("乙");
    QTRY_COMPARE(results->count(), 0);
    QVERIFY(selectImport(session.window, importButton, path));
    QCOMPARE(session.library.entries().size(), 2);
    QCOMPARE(results->count(), 1);
    QVERIFY(session.window.setCurrentPage("review"));
    review->click();
    QVERIFY(session.window.setCurrentPage("progress"));
    QCOMPARE(session.library.initialCount(), 1);
    QCOMPARE(summary->text(), "共 2 条 · 本次新增 1 条");
    QVERIFY(growth->text().contains("100%"));
}

void UiTest::random_round_data()
{
    QTest::addColumn<int>("count");
    for (int size : {0, 1, 9, 10, 11}) QTest::newRow(qPrintable(QString::number(size))) << size;
}

void UiTest::random_round()
{
    QFETCH(int, count);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QStringList original;
    QByteArray data;
    for (int i = 0; i < count; ++i) {
        original.append(QString("摘录 %1").arg(i));
        data += original.last().toUtf8() + "||||句子|\n";
    }
    if (count) QVERIFY(writeFile(dir.filePath("zhailu.cau"), data));
    Session session(dir);
    QVERIFY(session.library.load().isEmpty());
    session.show();
    QVERIFY(session.window.setCurrentPage("review"));
    auto *next = session.button("reviewNext");
    auto *counter = session.label("reviewCount");
    auto *text = session.label("reviewText");
    QVERIFY(next && counter && text);
    if (!count) {
        QCOMPARE(counter->text(), "暂无摘录");
        QVERIFY(!next->isEnabled());
        return;
    }
    const int length = qMin(10, count);
    QCOMPARE(next->text(), "开始复习");
    for (int round = 0; round < 3; ++round) {
        QSet<QString> seen;
        next->click();
        for (int i = 1; i <= length; ++i) {
            QCOMPARE(counter->text(), QString("%1 / %2").arg(i).arg(length));
            QVERIFY(original.contains(text->text()));
            QVERIFY(!seen.contains(text->text()));
            seen.insert(text->text());
            QCOMPARE(next->text(), i < length ? "下一条" : "完成复习");
            next->click();
        }
        QCOMPARE(counter->text(), "复习完成");
        QCOMPARE(next->text(), "再来一轮");
        QCOMPARE(session.library.entries().size(), count);
        for (int i = 0; i < count; ++i)
            QCOMPARE(session.library.entries().at(i).text, original.at(i));
    }
}

// The picker and the call to action should be adjacent whenever a book is selected.
static bool bookPickerIsCompact(Session &s)
{
    auto *picker = s.window.findChild<QComboBox *>("topic");
    auto *talk = s.button("talk");
    if (!picker || !talk || !picker->isVisible() || !talk->isVisible()) return false;
    for (auto *label : picker->parentWidget()->findChildren<QLabel *>())
        if (label->isVisible() && label != s.label("bookTitle")) return false;
    const int gap = talk->y() - picker->geometry().bottom() - 1;
    return gap >= 0 && gap <= ExcerptUi::Tahoe::layoutMetrics(s.window).controlGap + 1;
}

void UiTest::speaker()
{
    QTemporaryDir dir;
    Session s(dir);
    QVERIFY(s.library.load().isEmpty());
    s.show();
    auto &window = s.window;
    QVERIFY(window.setCurrentPage("capture"));
    auto *speaker = s.edit("speaker");
    QVERIFY(speaker);
    const QString quote = "第一行\n第二行";
    s.body()->setPlainText(quote);
    s.edit("source")->setText("红楼梦");
    s.edit("author")->setText("曹雪芹");
    speaker->setText("贾|宝玉");
    s.button("save")->click();
    QVERIFY(s.library.entries().isEmpty());
    QCOMPARE(s.body()->toPlainText(), quote);
    speaker->setText("贾宝玉");
    s.button("save")->click();
    QCOMPARE(s.library.entries().size(), 1);
    QCOMPARE(s.library.entries().first().speaker, "贾宝玉");
    QVERIFY(speaker->text().isEmpty());
    QCOMPARE(s.edit("author")->text(), "曹雪芹");
    QCOMPARE(s.edit("source")->text(), "红楼梦");

    QVERIFY(window.setCurrentPage("review"));
    s.button("reviewNext")->click();
    QCOMPARE(s.label("reviewSpeaker")->text(), "—— 贾宝玉");
    QCOMPARE(s.label("reviewCitation")->text(), "曹雪芹《红楼梦》");
    QCOMPARE(s.label("reviewCategory")->text(), "句子");
    QCOMPARE(s.label("reviewText")->text(), quote);

    QVERIFY(window.setCurrentPage("capture"));
    s.body()->setPlainText(quote);
    s.button("save")->click();
    QCOMPARE(s.library.entries().size(), 2);
    QVERIFY(window.setCurrentPage("library"));
    auto *results = window.findChild<QListWidget *>("results");
    results->setCurrentRow(1);
    QVERIFY(s.label("detailSpeaker")->isHidden());
    QCOMPARE(s.label("detailCitation")->text(), "曹雪芹《红楼梦》");
    s.edit("filterSource")->setText("《红楼梦》");
    s.edit("filterAuthor")->setText("曹雪芹");
    s.edit("filterSpeaker")->setText(" 贾宝玉 ");
    QCOMPARE(results->count(), 1);
    QCOMPARE(s.label("detailCitation")->text(), s.label("reviewCitation")->text());
    QCOMPARE(s.label("detailSpeaker")->text(), s.label("reviewSpeaker")->text());
    QVERIFY(s.label("detailSpeaker")->isVisible());
    QVERIFY(s.label("detailSpeaker")->alignment().testFlag(Qt::AlignRight));
    QTRY_VERIFY(s.label("detailText")->geometry().bottom() < s.label("detailSpeaker")->y());
    QVERIFY(s.label("detailSpeaker")->geometry().bottom() < s.label("detailCitation")->y());
    s.edit("filterSpeaker")->setText("曹雪芹");
    QCOMPARE(results->count(), 0);
    s.button("resetFilters")->click();
    QVERIFY(s.edit("filterSpeaker")->text().isEmpty());
    QCOMPARE(results->count(), 2);

    QVERIFY(window.setCurrentPage("assistant"));
    auto *books = window.findChild<QComboBox *>("topic");
    QCOMPARE(books->count(), 1);
    QCOMPARE(books->currentText(), "《红楼梦》");
    QTRY_VERIFY(bookPickerIsCompact(s));
    s.button("talk")->click();
    QVERIFY(window.findChild<QPlainTextEdit *>("question")->toPlainText().contains("贾宝玉"));
    window.findChild<QComboBox *>("aiMode")->setCurrentIndex(2);
    window.findChild<QPlainTextEdit *>("question")->setPlainText("贾宝玉");
    s.button("send")->click();
    const auto text = window.findChild<QPlainTextEdit *>("conversation")->toPlainText();
    QVERIFY(text.contains("《红楼梦》"));
    QVERIFY(text.contains("—— 贾宝玉"));
    QVERIFY(text.contains("曹雪芹《红楼梦》"));

    QVERIFY(window.setCurrentPage("batch"));
    s.button("loadBatch")->click();
    auto *list = window.findChild<QListWidget *>("batchRows");
    QCOMPARE(s.edit("batch_说话人")->text(), "贾宝玉");
    list->setCurrentRow(1);
    QVERIFY(s.edit("batch_说话人")->text().isEmpty());
    list->item(1)->setCheckState(Qt::Checked);
    window.findChild<QComboBox *>("bulkField")->setCurrentText("说话人");
    s.edit("bulkValue")->setText(" 林黛玉 ");
    s.button("bulkApply")->click();
    QCOMPARE(s.edit("batch_说话人")->text(), "林黛玉");
    s.edit("batch_说话人")->setText("　林黛玉  ");
    QVERIFY(decide(s,"saveBatch"));
    Library loaded(dir.filePath("zhailu.cau"));
    QVERIFY(loaded.load().isEmpty());
    QCOMPARE(loaded.entries().size(), 2);
    QCOMPARE(loaded.entries().first().speaker, "贾宝玉");
    QCOMPARE(loaded.entries().last().speaker, "林黛玉");
    QCOMPARE(loaded.entries().last().author, "曹雪芹");
    QCOMPARE(loaded.entries().last().text, quote);
}

void UiTest::pdfBatch()
{
    QTemporaryDir dir;
    Session s(dir);
    QVERIFY(s.library.load().isEmpty());
    s.show();
    const auto path = dir.filePath("摘录 样本.pdf");
    QVERIFY(writeFile(path, sample()));
    auto *rows = s.window.findChild<QListWidget *>("batchRows");
    auto *text = s.window.findChild<QPlainTextEdit *>("batchText");
    QVERIFY(selectImport(s.window, s.button("import"), path));
    QTRY_COMPARE(rows->count(), 3);
    QCOMPARE(s.window.currentPageId(), "batch");
    QCOMPARE(text->toPlainText(), "Alpha beta\ndelta");
    QCOMPARE(s.edit("batch_出处")->text(), "摘录 样本.pdf · 第 1 页");
    QCOMPARE(s.library.entries().size(), 0);
    rows->item(1)->setCheckState(Qt::Unchecked);
    rows->setCurrentRow(2);
    text->setPlainText("invalid|field");
    rows->setCurrentRow(0);
    s.button("saveBatch")->click();
    QCOMPARE(rows->currentRow(), 2);
    QVERIFY(s.label("batchStatus")->text().contains("勾选项中第 2 条"));
    text->setPlainText("gamma");
    s.edit("bulkValue")->setText("高亮");
    s.button("bulkApply")->click();
    QVERIFY(decide(s, "saveBatch", false));
    QCOMPARE(s.library.entries().size(), 0);
    QVERIFY(decide(s, "saveBatch"));
    QCOMPARE(s.library.entries().size(), 2);
    QCOMPARE(s.library.entries().last().source, "摘录 样本.pdf · 第 3 页");
    QCOMPARE(s.label("detailCitation")->text(), "《摘录 样本.pdf》 · 第 1 页");
    QCOMPARE(s.library.entries().first().theme, "高亮");
    QCOMPARE(rows->count(), 1);
    QCOMPARE(rows->item(0)->checkState(), Qt::Unchecked);
    QCOMPARE(text->toPlainText(), "lph");
    QVERIFY(s.edit("batch_主题")->text().isEmpty());
    text->setPlainText("原文\n第二行");
    QVERIFY(decide(s, "saveBatch"));
    QCOMPARE(s.library.entries().last().text, "原文\n第二行");
    QVERIFY(selectImport(s.window, s.button("readPdf"), path));
    QTRY_COMPARE(rows->count(), 3);
    s.edit("bulkValue")->setText("高亮");
    s.button("bulkApply")->click();
    QVERIFY(decide(s, "saveBatch"));
    QCOMPARE(s.library.entries().size(), 4);
    QVERIFY(s.label("batchStatus")->text().contains("跳过 2 条"));
    s.window.setCurrentPage("library");
    s.edit("query")->setText("第二行");
    s.window.setCurrentPage("batch");
    s.button("loadBatch")->click();
    QCOMPARE(rows->count(), 1);
    QCOMPARE(text->toPlainText(), "原文\n第二行");
    s.edit("batch_作者")->setText("编辑");
    QVERIFY(decide(s, "saveBatch"));
    QCOMPARE(s.library.entries().at(2).author, "编辑");
    QCOMPARE(s.library.entries().at(1).author, "");
}

void UiTest::assistant()
{
    QTemporaryDir dir;
    Session s(dir);
    QVERIFY(s.library.load().isEmpty());
    QVERIFY(s.library.add({"本地摘录\n月光", "夜色","诗集",{},"句子",{}}).isEmpty());
    s.show();
    Server server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    auto *mode = s.window.findChild<QComboBox *>("aiMode");
    auto *input = s.window.findChild<QPlainTextEdit *>("question");
    auto *output = s.window.findChild<QPlainTextEdit *>("conversation");
    s.button("discuss")->click();
    QCOMPARE(s.window.currentPageId(),"assistant");
    QVERIFY(input->toPlainText().contains("月光"));
    s.edit("ai_endpoint")->setText(server.base() + "/v1");
    s.edit("ai_model")->setText("mock");
    s.edit("ai_key")->setText("secret");
    s.button("send")->click();
    QTRY_VERIFY(output->toPlainText().contains("你好"));
    input->setPlainText("再说说");
    s.button("send")->click();
    QTRY_VERIFY(!input->isReadOnly());
    QCOMPARE(server.requests.size(), 2);
    QVERIFY(server.requests.last().contains("月光"));
    QVERIFY(server.requests.last().contains("你好"));
    s.button("newChat")->click();
    mode->setCurrentIndex(2);
    input->setPlainText("夜色");
    s.button("send")->click();
    QVERIFY(output->toPlainText().contains("诗集"));
    QVERIFY(decide(s, "explain", false));
    QCOMPARE(server.requests.size(), 2);
    QVERIFY(decide(s, "explain"));
    QTRY_VERIFY(!input->isReadOnly());
    QVERIFY(server.requests.last().contains("诗集"));
    QVERIFY(!server.requests.last().contains("再说说"));
    s.edit("ai_search")->setText(server.base());
    server.respond = [](const auto &) {
        return http(R"({"results":[{"title":"研究文章","url":"https://example.org/article","content":"文献摘要"}]})");
    };
    mode->setCurrentIndex(1);
    input->setPlainText("搜索");
    s.button("send")->click();
    QTRY_VERIFY(output->toPlainText().contains("https://example.org/article"));
    QVERIFY(!server.requests.last().contains("secret"));
    QVERIFY(!server.requests.last().contains("诗集"));
    output->selectAll();
    s.button("quote")->click();
    QCOMPARE(s.window.currentPageId(), "capture");
    QVERIFY(s.body()->toPlainText().contains("文献摘要"));
    QCOMPARE(s.library.entries().size(),1);
    s.edit("ai_endpoint")->setText("https://example.org/v1");
    QVERIFY(s.edit("ai_key")->text().isEmpty());
    QVERIFY(output->toPlainText().isEmpty());
}

void UiTest::bookPicker()
{
    QTemporaryDir dir;
    Session s(dir);
    Server server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    QVERIFY(s.library.load().isEmpty());
    QVERIFY(s.library.add({"不属于任何书", "主题不是书", "", "某作者", "句子", {}}).isEmpty());
    QVERIFY(s.library.add({"第一条\n第二行", {}, "红楼梦", "曹雪芹", "句子", "个人意思", "贾宝玉",
                           {"私人标签"}, "个人译文", "中文"}).isEmpty());
    QVERIFY(s.library.add({"别的书第一条", {}, "另一本书.pdf · 第 1 页", {}, "句子", {}}).isEmpty());
    QVERIFY(s.library.add({"同书第二条", {}, "《红楼梦》", "曹雪芹", "句子", {}}).isEmpty());
    QVERIFY(s.library.add({"别的书第二条", {}, "另一本书.pdf · 第 8 页", {}, "句子", {}}).isEmpty());
    s.show();
    s.edit("ai_endpoint")->setText(server.base());
    s.edit("ai_model")->setText("mock");
    QVERIFY(s.window.setCurrentPage("assistant"));
    auto *topic = s.window.findChild<QComboBox *>("topic");
    auto *input = s.window.findChild<QPlainTextEdit *>("question");
    auto *output = s.window.findChild<QPlainTextEdit *>("conversation");
    auto *talk = s.button("talk");
    QVERIFY(topic && talk && input);
    QCOMPARE(topic->count(), 2);
    QCOMPARE(topic->currentText(), "《红楼梦》");
    QCOMPARE(topic->accessibleName(), "选择图书");
    QCOMPARE(s.label("bookTitle")->text(), "想聊哪本书？");
    QTRY_VERIFY(bookPickerIsCompact(s));
    QCOMPARE(talk->text(), "聊聊这本书");
    QVERIFY(input->toPlainText().isEmpty());
    talk->click();
    const QString prompt = input->toPlainText();
    QVERIFY(prompt.contains("曹雪芹《红楼梦》"));
    QVERIFY(prompt.contains("2 条摘录"));
    QVERIFY(prompt.contains("第一条\n第二行"));
    QVERIFY(prompt.contains("贾宝玉"));
    QVERIFY(prompt.contains("同书第二条"));
    for (const auto *other : {"别的书", "不属于任何书", "个人意思", "私人标签", "个人译文"})
        QVERIFY(!prompt.contains(other));
    QVERIFY(server.requests.isEmpty());
    topic->setCurrentIndex(1);
    QCOMPARE(topic->currentText(), "《另一本书》");
    QTRY_VERIFY(bookPickerIsCompact(s));
    QVERIFY(input->toPlainText().contains("别的书第一条"));
    QVERIFY(input->toPlainText().contains("别的书第二条"));
    QVERIFY(!input->toPlainText().contains("红楼梦"));
    QVERIFY(server.requests.isEmpty());
    s.button("send")->click();
    QTRY_VERIFY(output->toPlainText().contains("你好"));
    QCOMPARE(server.requests.size(), 1);
    QVERIFY(server.requests.first().contains("另一本书"));
    QVERIFY(server.requests.first().contains("别的书第二条"));
    QVERIFY(!server.requests.first().contains("同书第二条"));
    s.button("newChat")->click();
    topic->setCurrentIndex(0);
    talk->click();
    s.button("send")->click();
    QTRY_COMPARE(server.requests.size(), 2);
    QTRY_VERIFY(!input->isReadOnly());
    QVERIFY(!server.requests.last().contains("另一本书"));
    QVERIFY(server.requests.last().contains("同书第二条"));
    QVERIFY(!server.requests.last().contains("个人译文"));
}

void UiTest::bookDraftGuard()
{
    QTemporaryDir dir;
    Session s(dir);
    Server server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    QVERIFY(s.library.load().isEmpty());
    QVERIFY(s.library.add({"甲的文字", {}, "同名", "甲", "句子", {}}).isEmpty());
    QVERIFY(s.library.add({"乙的文字", {}, "同名", "乙", "句子", {}}).isEmpty());
    s.show();
    s.edit("ai_search")->setText(server.base());
    QVERIFY(s.window.setCurrentPage("assistant"));
    auto *topic = s.window.findChild<QComboBox *>("topic");
    auto *mode = s.window.findChild<QComboBox *>("aiMode");
    auto *input = s.window.findChild<QPlainTextEdit *>("question");
    QCOMPARE(topic->count(), 2);
    QVERIFY(topic->itemText(0).contains("甲") && topic->itemText(1).contains("乙"));
    QTRY_VERIFY(bookPickerIsCompact(s));
    const int initialHeight = input->height();
    s.button("talk")->click();
    QVERIFY(input->textCursor().hasSelection());
    QVERIFY(input->height() > initialHeight);
    input->insertPlainText("我自己的问题");
    const auto mine = input->toPlainText();
    QVERIFY(mine.startsWith("我自己的问题\n甲《同名》"));
    QVERIFY(mine.contains("甲的文字"));
    QVERIFY(!mine.contains("乙的文字"));
    topic->setCurrentIndex(1);
    QCOMPARE(input->toPlainText(), mine);
    QVERIFY(decide(s, "talk", false));
    QCOMPARE(input->toPlainText(), mine);
    mode->setCurrentIndex(1);
    s.button("send")->click();
    QVERIFY(!input->isReadOnly());
    QVERIFY(s.label("aiStatus")->text().contains("搜索词"));
    QVERIFY(input->toPlainText().isEmpty());
    mode->setCurrentIndex(0);
    QCOMPARE(input->toPlainText(), mine);
    QVERIFY(decide(s, "talk"));
    QVERIFY(!input->toPlainText().contains("甲的文字"));
    QVERIFY(input->toPlainText().contains("乙的文字"));
    input->clear();
    QCOMPARE(input->height(), initialHeight);
    QVERIFY(s.label("aiStatus")->text().isEmpty());
    QVERIFY(server.requests.isEmpty());
}

void UiTest::bookRefresh()
{
    QTemporaryDir dir;
    Session s(dir);
    QVERIFY(s.library.load().isEmpty());
    s.show();
    QVERIFY(s.window.setCurrentPage("assistant"));
    auto *topic = s.window.findChild<QComboBox *>("topic");
    auto *input = s.window.findChild<QPlainTextEdit *>("question");
    auto *talk = s.button("talk");
    QVERIFY(!topic->isVisible() && !talk->isVisible());
    QVERIFY(!input->isReadOnly());
    auto add = [&](const QString &text, const QString &source) {
        return s.library.add({text, "话题", source, {}, "句子", {}}).isEmpty();
    };
    QVERIFY(s.window.setCurrentPage("library"));
    QVERIFY(add("无来源", {}));
    QVERIFY(s.window.setCurrentPage("assistant"));
    QCOMPARE(topic->count(), 0);
    QVERIFY(!topic->isVisible() && !talk->isVisible());
    QVERIFY(s.label("emptyBookHint") && s.label("emptyBookHint")->isVisible());
    QVERIFY(s.label("emptyBookHint")->text().contains("出处"));
    QVERIFY(s.window.setCurrentPage("library"));
    QVERIFY(add("前一部", "旧名"));
    QVERIFY(add("另一本", "重命名"));
    QVERIFY(add("目标内容", "目标"));
    QVERIFY(s.window.setCurrentPage("assistant"));
    QVERIFY(topic->isVisible() && talk->isVisible());
    QCOMPARE(topic->count(), 3);
    topic->setCurrentIndex(2);
    talk->click();
    auto rename = [&](int row, QString title) {
        const auto before = s.library.entries().at(row);
        auto after = before;
        after.source = title;
        BatchResult result;
        return s.library.batch({{row, before, after}}, result, true).isEmpty();
    };
    QVERIFY(s.window.setCurrentPage("batch"));
    QVERIFY(rename(1, "重命名"));
    QVERIFY(add("新添段落", "《目标》"));
    QVERIFY(s.window.setCurrentPage("assistant"));
    QCOMPARE(topic->count(), 2);
    QCOMPARE(topic->currentIndex(), 1);
    QCOMPARE(topic->currentText(), "《目标》");
    QTRY_VERIFY(bookPickerIsCompact(s));
    QVERIFY(input->toPlainText().contains("目标内容"));
    QVERIFY(input->toPlainText().contains("新添段落"));
    QVERIFY(!input->toPlainText().contains("前一部"));
    QVERIFY(s.window.setCurrentPage("batch"));
    QVERIFY(rename(3, "改名"));
    QVERIFY(rename(4, "改名"));
    QVERIFY(s.window.setCurrentPage("assistant"));
    QVERIFY(input->toPlainText().isEmpty());
    QCOMPARE(topic->findText("《目标》"), -1);
    QCOMPARE(topic->count(), 2);
    QCOMPARE(topic->itemText(1), "《改名》");
}

void UiTest::bookMode_data()
{
    QTest::addColumn<int>("searchMode");
    QTest::newRow("web") << 1;
    QTest::newRow("local") << 2;
}

void UiTest::bookMode()
{
    QFETCH(int, searchMode);
    QTemporaryDir dir;
    Session s(dir);
    Server server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    QVERIFY(s.library.load().isEmpty());
    QVERIFY(s.library.add({"甲的摘录", {}, "甲书", {}, "句子", {}}).isEmpty());
    QVERIFY(s.library.add({"乙的摘录", {}, "乙书", {}, "句子", {}}).isEmpty());
    s.show();
    s.edit("ai_endpoint")->setText(server.base());
    s.edit("ai_model")->setText("mock");
    s.edit("ai_search")->setText(server.base());
    QVERIFY(s.window.setCurrentPage("assistant"));
    auto *topic = s.window.findChild<QComboBox *>("topic");
    auto *mode = s.window.findChild<QComboBox *>("aiMode");
    auto *input = s.window.findChild<QPlainTextEdit *>("question");
    s.button("talk")->click();
    QVERIFY(input->toPlainText().contains("甲的摘录"));
    mode->setCurrentIndex(searchMode);
    topic->setCurrentIndex(1);
    QCOMPARE(mode->currentIndex(), searchMode);
    s.button("send")->click();
    QVERIFY(!input->isReadOnly());
    QVERIFY(s.label("aiStatus")->text().contains("搜索词"));
    mode->setCurrentIndex(0);
    QVERIFY(server.requests.isEmpty());
    QCOMPARE(topic->currentText(), "《乙书》");
    s.button("send")->click();
    QTRY_COMPARE(server.requests.size(), 1);
    const auto request = server.requests.first();
    QVERIFY(request.contains("《乙书》"));
    QVERIFY(request.contains("乙的摘录"));
    QVERIFY(!request.contains("甲的摘录"));
    QTRY_VERIFY(!input->isReadOnly());
    s.button("newChat")->click();
    s.button("talk")->click();
    input->insertPlainText("带着自己的问题");
    const auto custom = input->toPlainText();
    mode->setCurrentIndex(searchMode);
    topic->setCurrentIndex(0);
    mode->setCurrentIndex(0);
    QCOMPARE(input->toPlainText(), custom);
    QCOMPARE(server.requests.size(), 1);
}

void UiTest::bookUndo_data()
{
    QTest::addColumn<bool>("edit");
    QTest::newRow("prepared") << false;
    QTest::newRow("custom") << true;
}

void UiTest::bookUndo()
{
    QFETCH(bool, edit);
    QTemporaryDir dir;
    Session s(dir);
    Server server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    QVERIFY(s.library.load().isEmpty());
    QVERIFY(s.library.add({"PRIVATE-SAMPLE\n仅供阅读", {}, "书名", {}, "句子", {}}).isEmpty());
    s.show();
    s.edit("ai_search")->setText(server.base());
    server.respond = [](const auto &) {
        return http(R"({"results":[{"title":"公开资料","url":"https://example.org/read","content":"资料"}]})");
    };
    QVERIFY(s.window.setCurrentPage("assistant"));
    auto *input = s.window.findChild<QPlainTextEdit *>("question");
    auto *mode = s.window.findChild<QComboBox *>("aiMode");
    s.button("talk")->click();
    if (edit) input->insertPlainText("我改了问题");
    const auto prompt = input->toPlainText();
    QTest::keyClick(input, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(input, Qt::Key_Delete);
    QVERIFY(input->document()->isEmpty());
    QTest::keyClick(input, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(input->toPlainText(), prompt);
    mode->setCurrentIndex(1);
    s.button("send")->click();
    QTest::qWait(150);
    QVERIFY(server.requests.isEmpty());
    QVERIFY(input->document()->isEmpty());
    QTest::keyClick(input, Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(input->document()->isEmpty());
    mode->setCurrentIndex(2);
    input->insertPlainText("本地私有查询");
    mode->setCurrentIndex(1);
    QVERIFY(input->document()->isEmpty());
    mode->setCurrentIndex(0);
    QCOMPARE(input->toPlainText(), prompt);
    mode->setCurrentIndex(2);
    QCOMPARE(input->toPlainText(), "本地私有查询");
    mode->setCurrentIndex(1);
    input->insertPlainText("publicquery");
    s.button("send")->click();
    QTRY_COMPARE(server.requests.size(), 1);
    QTRY_VERIFY(!input->isReadOnly());
    const auto request = QUrl::fromPercentEncoding(server.requests.first());
    QVERIFY(request.contains("publicquery"));
    QVERIFY(!request.contains("PRIVATE-SAMPLE"));
    QVERIFY(!request.contains("本地私有查询"));
    mode->setCurrentIndex(0);
    QCOMPARE(input->toPlainText(), prompt);
    s.button("newChat")->click();
    for (int i : {0, 1, 2}) {
        mode->setCurrentIndex(i);
        QTest::keyClick(input, Qt::Key_Z, Qt::ControlModifier);
        QVERIFY(input->document()->isEmpty());
    }
}

void UiTest::assistantSafety()
{
    QTemporaryDir dir;
    Session s(dir);
    QVERIFY(s.library.load().isEmpty());
    QVERIFY(s.library.add({"私人资料","摘录","读书",{},"句子",{}}).isEmpty());
    s.show();
    s.window.setCurrentPage("assistant");
    auto *input = s.window.findChild<QPlainTextEdit *>("question");
    auto *output = s.window.findChild<QPlainTextEdit *>("conversation");
    auto *mode = s.window.findChild<QComboBox *>("aiMode");
    s.button("talk")->click();
    QVERIFY(input->toPlainText().contains("私人资料"));
    s.edit("ai_endpoint")->clear();
    mode->setCurrentIndex(2);
    input->setPlainText("读书");
    s.button("send")->click();
    QVERIFY(s.button("explain")->isVisible());
    s.button("explain")->click();
    Server server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    QVERIFY(answerSheets(s.window,[&] { s.button("modelButton")->click(); }, [&](QDialog *sheet) {
        s.edit("ai_endpoint")->setText(server.base());
        s.edit("ai_model")->setText("test");
        sheet->accept();
        return true;
    }));
    QVERIFY(output->toPlainText().contains("私人资料"));
    QVERIFY(s.button("explain")->isVisible());
    input->setPlainText("无结果");
    s.button("send")->click();
    QVERIFY(!s.button("explain")->isVisible());
    QVERIFY(server.requests.isEmpty());
    s.button("newChat")->click();
    QVERIFY(!output->isVisible());
    QVERIFY(s.button("talk")->isVisible());
}

void UiTest::classification()
{
    QTemporaryDir dir;
    Session s(dir);
    QVERIFY(s.library.load().isEmpty());
    for (int i = 0; i < 14; ++i)
        QVERIFY(s.library.add({QString("第%1项").arg(i), "旧主题","隐私出处",{},"句子",{}}).isEmpty());
    s.show();
    Server server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    s.edit("ai_endpoint")->setText(server.base());
    s.edit("ai_model")->setText("mock");
    bool valid = false;
    server.respond = [&](const auto &request) {
        const auto body = QJsonDocument::fromJson(request.mid(request.indexOf("\r\n\r\n")+4)).object();
        const auto items = body["messages"].toArray().last().toObject().value("content").toString();
        QJsonArray array;
        for (const QJsonValue item : QJsonDocument::fromJson(items.toUtf8()).array()) {
            const int id = item.toObject().value("id").toInt();
            array.prepend(QJsonObject{{"id", !valid && id == 12 ? 0 : id}, {"theme",QString("新%1").arg(id)}});
        }
        const auto reply = QString::fromUtf8(QJsonDocument(array).toJson());
        const QJsonObject choice{{"message", QJsonObject{{"content", reply}}}};
        return http(QJsonDocument(QJsonObject{{"choices",QJsonArray{choice}}}).toJson());
    };
    s.window.setCurrentPage("batch");
    s.button("loadBatch")->click();
    s.button("selectBatch")->click();
    auto *list = s.window.findChild<QListWidget *>("batchRows");
    list->item(13)->setCheckState(Qt::Unchecked);
    QVERIFY(decide(s, "classify", false));
    QVERIFY(server.requests.isEmpty());
    QVERIFY(decide(s, "classify"));
    QTRY_VERIFY(s.label("batchStatus")->text().contains("未应用"));
    QCOMPARE(server.requests.size(), 2);
    QCOMPARE(s.edit("batch_主题")->text(), "旧主题");
    valid = true;
    QVERIFY(decide(s, "classify"));
    QTRY_COMPARE(s.edit("batch_主题")->text(), "新0");
    for (const auto &request : server.requests) {
        QVERIFY(!request.contains("第13项"));
        QVERIFY(!request.contains("隐私出处"));
    }
    QCOMPARE(s.library.entries().first().theme, "旧主题");
    QVERIFY(decide(s, "saveBatch"));
    QCOMPARE(s.library.entries().at(12).theme, "新12");
    QCOMPARE(s.library.entries().last().theme, "旧主题");
}

QTEST_MAIN(UiTest)
#include "ui_test.moc"
