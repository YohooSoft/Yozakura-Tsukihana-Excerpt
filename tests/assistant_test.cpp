#include "ui_session.h"
#include "test_server.h"
#include "bookreader.h"
#include "conversations.h"
#include "credentials.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QSettings>

namespace {
void openChat(Session &session, const Server &server)
{
    session.show();
    session.window.setCurrentPage("assistant");
    session.edit("ai_endpoint")->setText(server.base());
    session.edit("ai_model")->setText("test-model");
}
QPlainTextEdit *input(Session &session) { return session.window.findChild<QPlainTextEdit *>("question"); }
QPlainTextEdit *output(Session &session) { return session.window.findChild<QPlainTextEdit *>("conversation"); }

// On launch the transcript toolbar is hidden. Exercise the actual empty-page menu.
template<class Respond>
bool sheetFromMenu(Session &s, const QString &item, Respond respond)
{
    auto *more = s.button("assistantMore");
    if (!more->isVisible() || !more->isEnabled()) return false;
    QTimer select;
    select.setSingleShot(true);
    bool found = false;
    QObject::connect(&select, &QTimer::timeout, &s.window, [&] {
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!menu) menu = s.window.findChild<QMenu *>();
        if (!menu) return;
        for (auto *action : menu->actions()) {
            if (!action->isEnabled() || !action->isVisible() || action->text() != item)
                continue;
            found = true;
            QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(action).center());
            return;
        }
        menu->close();
    });
    return answerSheets(s.window, [&] { select.start(20); more->click(); }, respond) && found;
}
}

class AssistantTest : public QObject {
    Q_OBJECT
    QTemporaryDir configRoot;
private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName("org.yohoosoft.test");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, configRoot.path());
        QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, configRoot.path());
    }
    void init() { QSettings().clear(); }
    void completeBook();
    void failedOrCancelled();
    void reopenAndDelete();
    void privateSearch();
    void settings();
    void servicePresets();
    void failedSave();
};

void AssistantTest::completeBook()
{
    QTemporaryDir dir;
    Server server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    Session s(dir);
    QVERIFY(s.library.load().isEmpty());
    QVERIFY(s.library.add({QString(12600, u'甲') + "首条末尾", {}, "书 · 第八页", {}, "句子",{}}).isEmpty());
    QVERIFY(s.library.add({"最后一条", {}, "书 · 第１２页", {}, "句子",{}}).isEmpty());
    openChat(s, server);
    s.button("talk")->click();
    auto *editor = input(s);
    editor->insertPlainText("问题改过了？");
    const auto draft = editor->toPlainText();
    QVERIFY(draft.startsWith("问题改过了？\n"));
    QVERIFY(draft.contains("第 8 页") && draft.contains("第 12 页"));
    QVERIFY(draft.contains("首条末尾") && draft.endsWith("最后一条"));
    QString notice;
    QVERIFY(answerSheets(s.window, [&] { s.button("send")->click(); }, [&](QDialog *dialog) {
        for (auto *label : dialog->findChildren<QLabel *>())
            if (label->isVisible()) notice += label->text();
        auto *cancel = dialog->findChild<QPushButton *>("dialogCancel");
        if (!cancel || !server.requests.isEmpty()) return false;
        cancel->click();
        return true;
    }));
    QVERIFY(notice.contains("2 段"));
    QVERIFY(notice.contains("含汇总共 3 次请求"));
    QVERIFY(notice.contains("计费"));
    QVERIFY(notice.contains("test-model"));
    QVERIFY(notice.contains(server.base()));
    QVERIFY(server.requests.isEmpty());
    QCOMPARE(editor->toPlainText(), draft);
    QVERIFY(decide(s, "send"));
    QTRY_VERIFY(!editor->isReadOnly());
    QCOMPARE(server.requests.size(), 3);
    QVERIFY(server.requests.at(1).contains("最后一条"));
    QVERIFY(server.requests.last().contains("问题改过了？"));
    QVERIFY(editor->toPlainText().isEmpty());
    QVERIFY(output(s)->toPlainText().contains(draft));
    QCOMPARE(output(s)->toPlainText().count("你好！"), 1);
    Conversations archive(s.library.filePath());
    QCOMPARE(archive.list().size(), 1);
    const auto saved = archive.read(archive.list().first());
    QVERIFY(saved && saved->turns.size() == 1);
    QCOMPARE(saved->turns.first().prompt, draft);
    editor->setPlainText("继续");
    s.button("send")->click();
    QTRY_VERIFY(!editor->isReadOnly());
    QCOMPARE(server.requests.size(), 4);
    QVERIFY(!server.requests.last().contains("最后一条"));
    QVERIFY(server.requests.last().contains("你好！"));
}

void AssistantTest::failedOrCancelled()
{
    QTemporaryDir dir;
    Server server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    Session s(dir);
    QVERIFY(s.library.load().isEmpty());
    openChat(s, server);
    const QString draft = "我自己写的问题\n" + QString(24001, u'乙') + "  \n";
    auto *editor = input(s);
    editor->setPlainText(draft);
    server.respond = [](const auto &) { return QByteArray(); };
    QVERIFY(decide(s, "send"));
    QTRY_COMPARE(server.requests.size(), 1);
    QVERIFY(!s.button("chatHistory")->isEnabled());
    s.button("send")->click();
    QVERIFY(!editor->isReadOnly());
    QCOMPARE(editor->toPlainText(), draft);
    QVERIFY(s.label("aiStatus")->text().contains("取消"));
    server.respond = [&](const auto &) {
        return server.requests.size() == 3 ? http("{}", 429) : http(answer);
    };
    QVERIFY(decide(s, "send"));
    QTRY_VERIFY(!editor->isReadOnly());
    QCOMPARE(server.requests.size(), 3);
    QCOMPARE(editor->toPlainText(), draft);
    QVERIFY(s.label("aiStatus")->text().contains("2 / 4"));
    QVERIFY(output(s)->toPlainText().isEmpty());
    QVERIFY(Conversations(s.library.filePath()).list().isEmpty());
}

void AssistantTest::reopenAndDelete()
{
    QTemporaryDir dir;
    Server server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    Conversations archive(dir.filePath("zhailu.cau"));
    {
        Session s(dir);
        QVERIFY(s.library.load().isEmpty());
        QVERIFY(s.library.add({"只在摘录库内", {}, "文选", {}, "句子", {}}).isEmpty());
        openChat(s, server);
        s.edit("ai_key")->setText("dummy-key-for-history");
        input(s)->setPlainText("第一段问题\ndummy-key-for-history");
        s.button("send")->click();
        QTRY_VERIFY(!input(s)->isReadOnly());
        QCOMPARE(archive.list().size(), 1);
        QVERIFY(!output(s)->toPlainText().contains("dummy-key-for-history"));
        const auto path = dir.filePath("export.cau");
        QVERIFY(s.library.exportFile({path}).isEmpty());
        QFile exported(path);
        QVERIFY(exported.open(QIODevice::ReadOnly));
        const auto data = exported.readAll();
        QVERIFY(data.contains("只在摘录库内"));
        QVERIFY(!data.contains("第一段问题") && !data.contains("你好！"));
        QVERIFY(!data.contains("dummy-key-for-history") && !data.contains("已隐藏密钥"));
        s.button("newChat")->click();
        QVERIFY(output(s)->toPlainText().isEmpty());
        input(s)->setPlainText("不发送的草稿");
    }
    QCOMPARE(server.requests.size(), 1);
    const auto id = archive.list().first();
    const auto saved = archive.read(id);
    QVERIFY(saved);
    QVERIFY(!saved->transcript().contains("dummy-key-for-history"));
    QVERIFY(!saved->transcript().contains("不发送的草稿"));
    Session s(dir);
    QVERIFY(s.library.load().isEmpty());
    openChat(s,server);
    s.edit("ai_endpoint")->setText(server.base()+"/other");
    bool blocked = false;
    QVERIFY(!s.button("chatHistory")->isVisible());
    QVERIFY(sheetFromMenu(s, "历史对话…", [&](QDialog *sheet) {
        auto *preview = sheet->findChild<QPlainTextEdit *>("historyPreview");
        blocked = !s.button("resumeChat")->isEnabled() && preview->toPlainText().contains("第一段问题");
        sheet->reject();
        return true;
    }));
    QVERIFY(blocked);
    s.edit("ai_endpoint")->setText(server.base());
    QVERIFY(sheetFromMenu(s, "历史对话…", [&](QDialog *) {
        s.button("resumeChat")->click();
        return true;
    }));
    QCOMPARE(server.requests.size(), 1);
    QVERIFY(output(s)->toPlainText().contains("第一段问题"));
    input(s)->setPlainText("追问的内容");
    s.button("send")->click();
    QTRY_VERIFY(!input(s)->isReadOnly());
    QCOMPARE(server.requests.size(), 2);
    QVERIFY(server.requests.last().contains("第一段问题"));
    QVERIFY(!server.requests.last().contains("dummy-key-for-history"));
    QCOMPARE(archive.list(), QStringList{id});
    QCOMPARE(archive.read(id)->turns.size(), 2);
    auto remove = [&](bool confirm) {
        bool clicked = false;
        return answerSheets(s.window, [&] { s.button("chatHistory")->click(); }, [&](QDialog *sheet) {
            if (auto *del = sheet->findChild<QPushButton *>("deleteChat")) {
                QTimer::singleShot(0, sheet, [sheet,del] { del->click(); sheet->accept(); });
            } else {
                auto *choice = sheet->findChild<QPushButton *>(confirm ? "dialogAccept" : "dialogCancel");
                if (!choice) return false;
                clicked = true;
                choice->click();
            }
            return true;
        }, 2) && clicked;
    };
    QVERIFY(remove(false));
    QVERIFY(archive.read(id));
    QVERIFY(remove(true));
    QVERIFY(archive.list().isEmpty());
    QCOMPARE(s.library.entries().size(), 1);
    QCOMPARE(s.library.entries().first().text, "只在摘录库内");
    QVERIFY(output(s)->toPlainText().isEmpty());
    input(s)->setPlainText("新问题");
    s.button("send")->click();
    QTRY_VERIFY(!input(s)->isReadOnly());
    QVERIFY(!server.requests.last().contains("第一段问题"));
    QVERIFY(!server.requests.last().contains("追问的内容"));
}

void AssistantTest::privateSearch()
{
    QTemporaryDir dir;
    Session s(dir);
    Server server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    QVERIFY(s.library.load().isEmpty());
    QVERIFY(s.library.add({"本机资料一条", {}, "测试书", {}, "句子",{}}).isEmpty());
    openChat(s,server);
    Conversations archive(s.library.filePath());
    s.window.findChild<QComboBox *>("aiMode")->setCurrentIndex(2);
    input(s)->setPlainText("资料");
    s.button("send")->click();
    QVERIFY(output(s)->toPlainText().contains("本机资料一条"));
    QVERIFY(archive.list().isEmpty());
    QVERIFY(decide(s,"explain",false));
    QVERIFY(archive.list().isEmpty());
    QVERIFY(server.requests.isEmpty());
    QVERIFY(decide(s,"explain"));
    QTRY_VERIFY(!input(s)->isReadOnly());
    QCOMPARE(archive.list().size(), 1);
    QVERIFY(archive.read(archive.list().first())->transcript().contains("本机资料一条"));
}

void AssistantTest::settings()
{
    QTemporaryDir dir;
    Session s(dir);
    QVERIFY(s.library.load().isEmpty());
    s.show();
    QVERIFY(answerSheets(s.window, [&] { s.button("aiSettings")->click(); }, [&](QDialog *sheet) {
        s.edit("ai_endpoint")->setText("https://example.org/v1?key=not-saved");
        s.button("saveSettings")->click();
        if (!sheet->isVisible() || !s.label("keyStatus")->text().contains("查询参数")) return false;
        s.edit("ai_endpoint")->setText("http://localhost:12000/v1");
        s.edit("ai_model")->setText("sample");
        s.button("saveSettings")->click();
        return true;
    }));
    QCOMPARE(QSettings().value("assistant/endpoint").toString(), "http://localhost:12000/v1");
    QVERIFY(!QSettings().contains("assistant/key"));
    QVERIFY(answerSheets(s.window, [&] { s.button("aiSettings")->click(); }, [&](QDialog *sheet) {
        s.edit("ai_key")->setText("not-saved");
        s.edit("ai_endpoint")->setText("https://example.org/v1");
        if (!s.edit("ai_key")->text().isEmpty()) return false;
        sheet->reject();
        return true;
    }));
    QCOMPARE(s.edit("ai_endpoint")->text(), "http://localhost:12000/v1");
    QVERIFY(s.edit("ai_key")->text().isEmpty());
    QVERIFY(!QSettings().contains("assistant/key"));
}

void AssistantTest::servicePresets()
{
    QTemporaryDir dir;
    const QString cloud = "https://api.openai.com/v1";
    const QString local = "http://localhost:11434/v1";
    const QString search = "https://search.example.org";
    QSettings().setValue("assistant/search", search);
    {
        Session s(dir);
        QVERIFY(s.library.load().isEmpty());
        s.show();
        s.window.resize(360, 640);
        auto *service = s.window.findChild<QComboBox *>("ai_service");
        QVERIFY(service);
        auto *address = s.edit("ai_endpoint");
        auto *model = s.edit("ai_model");
        auto *key = s.edit("ai_key");
        QVERIFY(address->text().isEmpty());
        QCOMPARE(s.button("aiSettings")->accessibleName(), "设置");
        QVERIFY(answerSheets(s.window, [&] { s.button("aiSettings")->click(); }, [&](QDialog *sheet) {
            if (sheet->windowTitle() != "设置" || !sheet->isAncestorOf(service) || !service->isVisible() ||
                !sheet->rect().contains(service->mapTo(sheet, service->rect().bottomRight())))
                return false;
            service->setCurrentText("OpenAI");
            if (address->text() != cloud || model->text() != "gpt-5.4-mini") return false;
            key->setText("unsaved-sample");
            service->setCurrentText("本地模型");
            if (address->text() != local || !model->text().isEmpty() || !key->text().isEmpty())
                return false;
            model->setText("my-local-model");
            s.button("saveSettings")->click();
            return true;
        }));
        QCOMPARE(QSettings().value("assistant/endpoint").toString(), local);
        QCOMPARE(QSettings().value("assistant/model").toString(), "my-local-model");
        QCOMPARE(QSettings().value("assistant/search").toString(), search);
        QVERIFY(!QSettings().contains("assistant/key"));
    }
    Session s(dir);
    QVERIFY(s.library.load().isEmpty());
    s.show();
    s.window.setCurrentPage("assistant");
    auto *service = s.window.findChild<QComboBox *>("ai_service");
    QVERIFY(service);
    QCOMPARE(service->currentText(), "本地模型");
    QCOMPARE(s.edit("ai_model")->text(), "my-local-model");
    input(s)->setPlainText("未发送的问题");
    QVERIFY(sheetFromMenu(s, "设置", [&](QDialog *sheet) {
        if (sheet->windowTitle() != "设置" || !sheet->isAncestorOf(service)) return false;
        service->setCurrentText("OpenAI");
        QTest::keyClick(sheet, Qt::Key_Escape);
        return true;
    }));
    QCOMPARE(service->currentText(), "本地模型");
    QCOMPARE(input(s)->toPlainText(), "未发送的问题");
    QVERIFY(answerSheets(s.window, [&] { s.button("modelButton")->click(); }, [&](QDialog *sheet) {
        if (sheet->windowTitle() != "设置" || !sheet->isAncestorOf(service)) return false;
        service->setCurrentText("OpenAI");
        s.edit("ai_model")->setText("my-model");
        s.edit("ai_key")->setText("cancelled-sample");
        s.edit("ai_endpoint")->setText("https://other.example.org/v1/chat/completions");
        if (service->currentText() != "自定义" || !s.edit("ai_key")->text().isEmpty()
            || s.edit("ai_model")->text() != "my-model") return false;
        s.button("cancelSettings")->click();
        return true;
    }));
    QCOMPARE(service->currentText(), "本地模型");
    QCOMPARE(s.edit("ai_endpoint")->text(), local);
    QCOMPARE(s.edit("ai_model")->text(), "my-local-model");
    QVERIFY(s.edit("ai_key")->text().isEmpty());
    QCOMPARE(input(s)->toPlainText(), "未发送的问题");
    QVERIFY(answerSheets(s.window, [&] { s.button("modelButton")->click(); }, [&](QDialog *) {
        service->setCurrentText("OpenAI");
        s.edit("ai_model")->setText("chosen-model");
        s.button("saveSettings")->click();
        return true;
    }));
    QCOMPARE(QSettings().value("assistant/endpoint").toString(), cloud);
    QCOMPARE(QSettings().value("assistant/model").toString(), "chosen-model");
    QCOMPARE(QSettings().value("assistant/search").toString(), search);
    QCOMPARE(input(s)->toPlainText(), "未发送的问题");
}

void AssistantTest::failedSave()
{
    QTemporaryDir dir;
    Server server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    Session s(dir);
    QVERIFY(s.library.load().isEmpty());
    const auto blocked = s.library.filePath() + ".conversations";
    QVERIFY(writeFile(blocked, "unchanged"));
    openChat(s, server);
    input(s)->setPlainText("仍可读到这条问题");
    s.button("send")->click();
    QTRY_VERIFY(!input(s)->isReadOnly());
    QVERIFY(s.label("aiStatus")->text().contains("未能保存"));
    QVERIFY(output(s)->toPlainText().contains("仍可读到这条问题"));
    QVERIFY(output(s)->toPlainText().contains("你好"));
    QFile obstruction(blocked);
    QVERIFY(obstruction.open(QFile::ReadOnly));
    QCOMPARE(obstruction.readAll(), "unchanged");
    obstruction.close();
    QVERIFY(obstruction.remove());
    input(s)->setPlainText("现在可以写入了");
    s.button("send")->click();
    QTRY_VERIFY(!input(s)->isReadOnly());
    Conversations archive(s.library.filePath());
    QCOMPARE(archive.list().size(), 1);
    QCOMPARE(archive.read(archive.list().first())->turns.size(), 2);
}

QTEST_MAIN(AssistantTest)
#include "assistant_test.moc"
