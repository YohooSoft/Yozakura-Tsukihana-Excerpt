#include "sample_pdf.h"
#include "test_server.h"
#include "ui_session.h"

#include <QCheckBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>

namespace {
QJsonArray sent(const QByteArray &request)
{
    const auto body = request.mid(request.indexOf("\r\n\r\n") + 4);
    const auto messages = QJsonDocument::fromJson(body).object().value("messages").toArray();
    const auto content = messages.last().toObject().value("content").toString();
    return QJsonDocument::fromJson(content.toUtf8()).array();
}

QByteArray makeReply(const QByteArray &request)
{
    QJsonArray output;
    for (const auto &value : sent(request)) {
        auto input = value.toObject();
        const int index = input["id"].toInt();
        const auto fields = input["fields"].toArray();
        QJsonObject row{{"id", index}};
        if (fields.contains("tags"))
            row["tags"] = QJsonArray{"#AI", "ai", QString("标签%1").arg(index)};
        if (fields.contains("translation"))
            row["translation"] = QString("译文%1\n下一行").arg(index);
        output.prepend(row);
    }
    const auto text = QString::fromUtf8(QJsonDocument(output).toJson());
    const QJsonObject choice{{"message", QJsonObject{{"content", text}}}};
    return http(QJsonDocument(QJsonObject{{"choices", QJsonArray{choice}}}).toJson());
}

bool setup(Session &s, Server &server)
{
    if (!s.library.load().isEmpty() || !server.listen(QHostAddress::LocalHost)) return false;
    s.show();
    server.respond = makeReply;
    s.edit("ai_endpoint")->setText(server.base());
    s.edit("ai_model")->setText("test");
    return s.window.setCurrentPage("capture");
}

bool generate(Session &s, const QString &button, const QString &language, bool tags, bool replace = false)
{
    const bool automatic = button == "autoGenerate";
    return answerSheets(s.window, [&] {
        if (automatic) s.window.findChild<QCheckBox *>(button)->click();
        else s.button(button)->click();
    }, [&](QDialog *dialog) {
        auto *target = dialog->findChild<QComboBox *>("targetLanguage");
        auto *tag = dialog->findChild<QCheckBox *>("generateTags");
        auto *translate = dialog->findChild<QCheckBox *>("generateTranslation");
        auto *overwrite = dialog->findChild<QCheckBox *>("replaceGenerated");
        auto *accept = dialog->findChild<QPushButton *>("dialogAccept");
        if (!tag || !target || !translate || !overwrite || !accept ||
            overwrite->isChecked() || (automatic == overwrite->isVisible())) return false;
        tag->setChecked(false);
        translate->setChecked(false);
        if (accept->isEnabled() || target->isEnabled()) return false;
        tag->setChecked(tags);
        if (!language.isEmpty()) {
            translate->setChecked(true);
            target->setCurrentText("invalid|name");
            if (accept->isEnabled()) return false;
            target->setCurrentText(language);
        }
        overwrite->setChecked(replace);
        if (!accept->isEnabled()) return false;
        accept->click();
        return true;
    });
}
} // namespace

class GenerationUiTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, config.path());
    }
    void consent();
    void assistantSelection();
    void manual();
    void automatic();
    void cancelAndEdit();
    void preserveExisting();
    void highlightedPdf();

private:
    QTemporaryDir config;
};

void GenerationUiTest::consent()
{
    QTemporaryDir dir;
    Session s(dir);
    Server server;
    QSettings().remove("assistant/translationLanguage");
    QVERIFY(setup(s, server));
    auto *automatic = s.window.findChild<QCheckBox *>("autoGenerate");
    s.body()->setPlainText("不应发送");
    QVERIFY(answerSheets(s.window, [&] { automatic->click(); }, [](QDialog *dialog) {
        auto *language = dialog->findChild<QComboBox *>("targetLanguage");
        auto *cancel = dialog->findChild<QPushButton *>("dialogCancel");
        if (!language || language->currentText() != "简体中文" || !cancel) return false;
        language->setCurrentText("日语");
        cancel->click();
        return true;
    }));
    QVERIFY(!automatic->isChecked());
    QVERIFY(!QSettings().contains("assistant/translationLanguage"));
    QVERIFY(generate(s, "autoGenerate", "英语", true));
    QVERIFY(automatic->isChecked());
    QCOMPARE(QSettings().value("assistant/translationLanguage").toString(), "英语");
    automatic->click();
    QVERIFY(!automatic->isChecked());
    s.body()->setPlainText("关闭后继续输入");
    s.button("save")->click();
    QCOMPARE(s.library.entries().size(), 1);
    QCOMPARE(s.library.entries().first().text, "关闭后继续输入");
    QVERIFY(server.requests.isEmpty());

    QVERIFY(generate(s, "autoGenerate", "法语", false));
    s.body()->setPlainText("用户选择仅翻译");
    QVERIFY(s.window.setCurrentPage("library"));
    QTest::qWait(1750);
    QVERIFY(server.requests.isEmpty());
    QVERIFY(s.window.setCurrentPage("capture"));
    s.button("save")->click();
    QTRY_COMPARE(s.label("translationLabel")->text(), "译文 · 法语");
    QCOMPARE(server.requests.size(), 1);
    QCOMPARE(sent(server.requests.last()).first().toObject().value("fields").toArray(),
             QJsonArray{"translation"});
    QVERIFY(s.edit("tags")->text().isEmpty());
    automatic->click();
    s.body()->setPlainText("手工修订");
    QCOMPARE(s.window.findChild<QPlainTextEdit *>("translation")->toPlainText(), "译文0\n下一行");
    Session later(dir);
    QVERIFY(later.library.load().isEmpty());
    later.show();
    QVERIFY(!later.window.findChild<QCheckBox *>("autoGenerate")->isChecked());
}

void GenerationUiTest::assistantSelection()
{
    QTemporaryDir dir;
    Session s(dir);
    Server server;
    QVERIFY(setup(s, server));
    QVERIFY(s.library.add({"私人摘记", "阅读", "藏书", "作者", "句子", "解释", {}, {"本地标签"},
                           "独立译文", "简体中文"}).isEmpty());
    QVERIFY(generate(s, "autoGenerate", "简体中文", true));
    QVERIFY(s.window.setCurrentPage("assistant"));
    s.window.findChild<QComboBox *>("aiMode")->setCurrentIndex(2);
    s.window.findChild<QPlainTextEdit *>("question")->setPlainText("本地标签");
    s.button("send")->click();
    auto *results = s.window.findChild<QPlainTextEdit *>("conversation");
    QVERIFY(results->toPlainText().contains("独立译文"));
    QVERIFY(decide(s, "explain", false));
    results->selectAll();
    s.button("quote")->click();
    QCOMPARE(s.window.currentPageId(), "capture");
    QVERIFY(s.body()->toPlainText().contains("私人摘记"));
    QVERIFY(s.body()->toPlainText().contains("《藏书》"));
    QTest::qWait(1850);
    QVERIFY(server.requests.isEmpty());
    QVERIFY(!s.window.findChild<QCheckBox *>("autoGenerate")->isChecked());
    QVERIFY(s.label("captureStatus")->text().contains("关闭自动"));
    s.body()->insertPlainText("再编辑");
    s.button("save")->click();
    QCOMPARE(s.library.entries().size(), 2);
    QVERIFY(server.requests.isEmpty());
    s.body()->setPlainText("另行授权");
    QVERIFY(generate(s, "generate", {}, true));
    QTRY_COMPARE(s.edit("tags")->text(), "AI，标签0");
    QCOMPARE(server.requests.size(), 1);
    QVERIFY(!server.requests.first().contains("私人摘记"));
}

void GenerationUiTest::manual()
{
    QTemporaryDir dir;
    Session s(dir);
    Server server;
    QVERIFY(setup(s, server));
    auto *translation = s.window.findChild<QPlainTextEdit *>("translation");
    auto *tags = s.edit("tags");
    QVERIFY(translation && tags && !tags->isVisible());
    QVERIFY(!s.window.findChild<QCheckBox *>("autoGenerate")->isChecked());
    s.button("generate")->click();
    QVERIFY(s.label("captureStatus")->text().contains("正文"));
    s.body()->setPlainText("清风\n明月");
    s.edit("source")->setText("不要发送出处");
    s.edit("meaning")->setText("独立的意思");
    QVERIFY(decide(s, "generate", false));
    QVERIFY(server.requests.isEmpty());
    QVERIFY(generate(s, "generate", "意大利语", true));
    QTRY_COMPARE(translation->toPlainText(), "译文0\n下一行");
    QVERIFY(tags->isVisible());
    QCOMPARE(tags->text(), "AI，标签0");
    QCOMPARE(s.label("translationLabel")->text(), "译文 · 意大利语");
    QCOMPARE(s.body()->toPlainText(), "清风\n明月");
    QCOMPARE(s.edit("meaning")->text(), "独立的意思");
    QVERIFY(s.library.entries().isEmpty());
    QCOMPARE(server.requests.size(), 1);
    const auto item = sent(server.requests.first()).first().toObject();
    QCOMPARE(item.value("text").toString(), s.body()->toPlainText());
    QCOMPARE(item.value("language").toString(), "意大利语");
    QVERIFY(!server.requests.first().contains("不要发送出处"));
    QVERIFY(!server.requests.first().contains("独立的意思"));
    tags->setText("手写，AI，ai，<b>标签</b>");
    QVERIFY(decide(s,"generate"));
    QCOMPARE(server.requests.size(), 1);
    QVERIFY(generate(s, "generate", "英语", false, true));
    QTRY_COMPARE(s.label("translationLabel")->text(), "译文 · 英语");
    QCOMPARE(sent(server.requests.last()).first().toObject().value("fields").toArray(), QJsonArray{"translation"});
    QCOMPARE(tags->text(), "手写，AI，ai，<b>标签</b>");
    s.button("save")->click();
    QVERIFY(translation->toPlainText().isEmpty() && tags->text().isEmpty() && !tags->isVisible());
    QCOMPARE(s.library.entries().size(), 1);
    Library loaded(dir.filePath("zhailu.cau"));
    QVERIFY(loaded.load().isEmpty());
    QCOMPARE(loaded.entries().first().tags, QStringList({"手写", "AI", "<b>标签</b>"}));
    QCOMPARE(loaded.entries().first().translationLanguage, "英语");
    QCOMPARE(loaded.entries().first().meaning, "独立的意思");
    QVERIFY(s.window.setCurrentPage("review"));
    s.button("reviewNext")->click();
    QCOMPARE(s.label("reviewTranslation")->text(), "译文0\n下一行");
    QVERIFY(s.label("reviewTags")->text().contains("#AI"));
    QVERIFY(s.window.setCurrentPage("library"));
    auto *results = s.window.findChild<QListWidget *>("results");
    auto *links = s.label("detailTags");
    QVERIFY(links->text().contains("&lt;b&gt;标签&lt;/b&gt;"));
    links->linkActivated("1");
    QCOMPARE(s.edit("filterTags")->text(), "AI");
    QCOMPARE(results->count(), 1);
    s.edit("filterTranslation")->setText("不存在");
    QCOMPARE(results->count(), 0);
    s.edit("filterTranslation")->setText("下一行");
    QCOMPARE(results->count(), 1);
    QCOMPARE(s.label("detailTranslationLabel")->text(), "译文 · 英语");
    s.button("resetFilters")->click();
    QVERIFY(s.edit("filterTags")->text().isEmpty() && s.edit("filterTranslation")->text().isEmpty());
}

void GenerationUiTest::automatic()
{
    QTemporaryDir dir;
    Session s(dir);
    Server server;
    QVERIFY(setup(s, server));
    auto *automatic = s.window.findChild<QCheckBox *>("autoGenerate");
    auto *translation = s.window.findChild<QPlainTextEdit *>("translation");
    auto *tags = s.edit("tags");
    s.edit("ai_endpoint")->clear();
    automatic->click();
    QVERIFY(!automatic->isChecked());
    QVERIFY(s.label("captureStatus")->text().contains("设置"));
    s.edit("ai_endpoint")->setText(server.base());
    QVERIFY(generate(s, "autoGenerate", "简体中文", true));
    s.body()->setPlainText("草稿");
    s.body()->setPlainText("最终\n正文");
    QVERIFY(server.requests.isEmpty());
    QTRY_COMPARE(translation->toPlainText(), "译文0\n下一行");
    QCOMPARE(server.requests.size(), 1);
    QCOMPARE(sent(server.requests.first()).first().toObject().value("text").toString(), "最终\n正文");
    tags->setText("自定");
    s.body()->setPlainText("修订");
    QVERIFY(translation->toPlainText().isEmpty());
    QCOMPARE(tags->text(), "自定");
    s.button("save")->click();
    QVERIFY(s.library.entries().isEmpty());
    QTRY_COMPARE(translation->toPlainText(), "译文0\n下一行");
    QCOMPARE(server.requests.size(), 2);
    QCOMPARE(sent(server.requests.last()).first().toObject().value("fields").toArray(), QJsonArray{"translation"});
    s.button("save")->click();
    QCOMPARE(s.library.entries().size(), 1);
    QCOMPARE(s.library.entries().first().tags, QStringList{"自定"});
    QCOMPARE(s.library.entries().first().text, "修订");
    QVERIFY(automatic->isChecked());
    s.body()->setPlainText("下一条");
    s.edit("ai_model")->setText("changed");
    QVERIFY(!automatic->isChecked());
    s.button("save")->click();
    QCOMPARE(s.library.entries().size(), 2);
    QVERIFY(s.library.entries().last().tags.isEmpty());
    QVERIFY(s.library.entries().last().translation.isEmpty());
    QCOMPARE(server.requests.size(), 2);
}

void GenerationUiTest::cancelAndEdit()
{
    QTemporaryDir dir;
    Session s(dir);
    Server server;
    QVERIFY(setup(s, server));
    auto *translation = s.window.findChild<QPlainTextEdit *>("translation");
    auto *tags = s.edit("tags");
    auto *button = s.button("generate");
    s.body()->setPlainText("第一版");
    QVERIFY(decide(s, "generate"));
    tags->setText("保留手工输入");
    QTRY_COMPARE(translation->toPlainText(), "译文0\n下一行");
    QCOMPARE(tags->text(), "保留手工输入");
    QVERIFY(s.label("captureStatus")->text().contains("保留"));
    QVERIFY(generate(s, "generate", "日语", true, true));
    translation->setPlainText("手写译文");
    QTRY_COMPARE(tags->text(), "AI，标签0");
    QCOMPARE(translation->toPlainText(), "手写译文");
    tags->clear();
    translation->clear();
    server.respond = [](const auto &) { return QByteArray(); };
    QVERIFY(generate(s, "autoGenerate", {}, true));
    s.button("save")->click();
    QTRY_COMPARE(server.requests.size(), 3);
    QCOMPARE(button->text(), "停止");
    s.body()->setPlainText("第二版");
    QCOMPARE(button->text(), "AI 生成");
    s.button("save")->click();
    QTRY_COMPARE(server.requests.size(), 4);
    button->click();
    QVERIFY(s.window.setCurrentPage("library"));
    QVERIFY(s.window.setCurrentPage("capture"));
    s.button("save")->click();
    QCOMPARE(s.library.entries().size(), 1);
    QCOMPARE(s.library.entries().first().text, "第二版");
    QVERIFY(s.library.entries().first().tags.isEmpty());
    QCOMPARE(server.requests.size(), 4);
}

void GenerationUiTest::preserveExisting()
{
    QTemporaryDir dir;
    Session s(dir);
    Server server;
    QVERIFY(setup(s, server));
    for (int i = 0; i < 4; ++i) {
        Entry entry{QString("原文%1").arg(i), "原主题", "本地来源", "作者", "句子", "原意", "说话人"};
        if (i == 0 || i == 2) entry.tags = {"原标签"};
        if (i == 1 || i == 2) entry.translation = "原译文";
        QVERIFY(s.library.add(entry).isEmpty());
    }
    QVERIFY(s.window.setCurrentPage("library"));
    s.edit("query")->setText("原文");
    QVERIFY(s.window.setCurrentPage("batch"));
    s.button("loadBatch")->click();
    s.button("selectBatch")->click();
    auto *list = s.window.findChild<QListWidget *>("batchRows");
    auto *translation = s.window.findChild<QPlainTextEdit *>("batchTranslation");
    auto *tags = s.edit("batchTags");
    QCOMPARE(list->count(), 4);
    list->item(3)->setCheckState(Qt::Unchecked);
    QVERIFY(decide(s, "batchGenerate", false));
    QVERIFY(server.requests.isEmpty());
    QVERIFY(generate(s, "batchGenerate", "简体中文", true));
    QTRY_COMPARE(translation->toPlainText(), "译文0\n下一行");
    QCOMPARE(server.requests.size(), 1);
    const auto rows = sent(server.requests.first());
    QCOMPARE(rows.size(), 2);
    QCOMPARE(rows.at(0).toObject().value("fields").toArray(), QJsonArray{"translation"});
    QCOMPARE(rows.at(1).toObject().value("fields").toArray(), QJsonArray{"tags"});
    QVERIFY(!server.requests.first().contains("本地来源"));
    QVERIFY(!server.requests.first().contains("原文2"));
    QVERIFY(!server.requests.first().contains("原文3"));
    QCOMPARE(tags->text(), "原标签");
    QVERIFY(s.library.entries().first().translation.isEmpty());
    list->setCurrentRow(1);
    QCOMPARE(translation->toPlainText(), "原译文");
    QCOMPARE(tags->text(), "AI，标签1");
    list->setCurrentRow(2);
    QCOMPARE(translation->toPlainText(), "原译文");
    QCOMPARE(tags->text(), "原标签");
    s.window.findChild<QComboBox *>("bulkField")->setCurrentText("添加标签");
    s.edit("bulkValue")->setText("加注，AI，ai");
    s.button("bulkApply")->click();
    QVERIFY(decide(s, "saveBatch"));
    const auto &saved = s.library.entries();
    QCOMPARE(saved[0].translationLanguage, "简体中文");
    QCOMPARE(saved[0].tags, QStringList({"原标签", "加注", "AI"}));
    QCOMPARE(saved[1].tags, QStringList({"AI", "标签1", "加注"}));
    QCOMPARE(saved[1].translation, "原译文");
    QCOMPARE(saved[2].translation, "原译文");
    QVERIFY(saved[3].tags.isEmpty() && saved[3].translation.isEmpty());
    for (const auto &row : saved) {
        QCOMPARE(row.meaning, "原意");
        QCOMPARE(row.speaker, "说话人");
        QCOMPARE(row.theme, "原主题");
    }
}

void GenerationUiTest::highlightedPdf()
{
    QTemporaryDir dir;
    Session s(dir);
    Server server;
    QVERIFY(setup(s, server));
    const auto path = dir.filePath("本地样本.pdf");
    QVERIFY(writeFile(path, sample()));
    QVERIFY(s.window.setCurrentPage("batch"));
    QVERIFY(selectImport(s.window, s.button("readPdf"), path));
    auto *list = s.window.findChild<QListWidget *>("batchRows");
    QTRY_COMPARE(list->count(), 3);
    list->item(1)->setCheckState(Qt::Unchecked);
    server.respond = [](const auto &) { return http(answer); };
    QVERIFY(decide(s, "batchGenerate"));
    QTRY_VERIFY(s.label("batchStatus")->text().contains("未应用"));
    QVERIFY(s.edit("batchTags")->text().isEmpty());
    QVERIFY(s.library.entries().isEmpty());
    server.respond = makeReply;
    QVERIFY(generate(s, "batchGenerate", "法语", true));
    QTRY_COMPARE(s.edit("batchTags")->text(), "AI，标签0");
    QCOMPARE(server.requests.size(), 2);
    const auto items = sent(server.requests.last());
    QCOMPARE(items.size(), 2);
    QCOMPARE(items.at(0).toObject().value("text").toString(), "Alpha beta\ndelta");
    QCOMPARE(items.at(1).toObject().value("text").toString(), "gamma");
    QVERIFY(!server.requests.last().contains("本地样本"));
    QVERIFY(s.library.entries().isEmpty());
    QVERIFY(decide(s, "saveBatch"));
    QCOMPARE(s.library.entries().size(), 2);
    QCOMPARE(s.library.entries().first().translation, "译文0\n下一行");
    QCOMPARE(s.library.entries().last().translationLanguage, "法语");
    QCOMPARE(s.library.entries().last().source, "本地样本.pdf · 第 3 页");
    QCOMPARE(s.library.entries().last().tags, QStringList({"AI", "标签1"}));
    QCOMPARE(list->count(), 1);
    QVERIFY(s.edit("batchTags")->text().isEmpty());
}
QTEST_MAIN(GenerationUiTest)
#include "generation_ui_test.moc"
