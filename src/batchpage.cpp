#include "batchpage.h"
#include "pagewidgets.h"
#include <QComboBox>
#include <QFileInfo>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QVBoxLayout>
#include <QTextDocument>
#include <limits>

using namespace tsukihana::windows;
using namespace PageWidgets;

namespace {
const QList<QPair<QString,QString Entry::*>> columns{
    {"主题",&Entry::theme}, {"作者",&Entry::author}, {"说话人",&Entry::speaker},
    {"出处",&Entry::source},
    {"意思",&Entry::meaning}, {"类型",&Entry::type}
};

QString fieldValue(QString Entry::*field, const QString &input)
{
    return field == &Entry::speaker ? input.trimmed() : input;
}

QString stats(const BatchResult &result)
{
    return QString("新增 %1 条，修改 %2 条，合并或跳过 %3 条重复项")
        .arg(result.added).arg(result.updated).arg(result.merged);
}
}

BatchPage::BatchPage(WorkspaceWindow &host, Library &data, Assistant &ai,
                     QVBoxLayout *layout, std::function<QList<int>()> filtered,
                     std::function<void()> notify)
    : QObject(&host), window(host), library(data), assistant(ai), updated(std::move(notify)),
      fields(new DataBinding(this)), reader(new PdfReader(this)), generator(new Generator(this))
{
    toolbar = new QWidget;
    auto *bar = new QHBoxLayout(toolbar);
    bar->setContentsMargins(0,0,0,0);
    auto *pdf = button("提取 PDF 高亮", "readPdf");
    auto *existing = button("载入库中结果", "loadBatch");
    bar->addWidget(pdf);
    bar->addWidget(existing);
    bar->addStretch();
    layout->addWidget(toolbar);
    status = named(label("选择 PDF，或载入摘录库当前的搜索和筛选结果。"), "batchStatus");
    layout->addWidget(status);
    stop = button("停止", "cancelBatch");
    stop->hide();
    layout->addWidget(stop, 0, Qt::AlignLeft);
    panel = new QWidget;
    auto *body = new QVBoxLayout(panel);
    body->setContentsMargins(0,0,0,0);
    body->setSpacing(Tahoe::layoutMetrics(window).controlGap);
    auto *picker = new QHBoxLayout;
    selection = named(label({}), "selectedCount");
    selectAll = button("全选", "selectBatch");
    suggest = button("AI 分类", "classify");
    picker->addWidget(selectAll);
    picker->addWidget(selection, 1);
    picker->addWidget(suggest);
    body->addLayout(picker);

    list = named(new QListWidget, "batchRows");
    list->setAccessibleName("勾选要保存的摘录");
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setTextElideMode(Qt::ElideRight);
    list->setMinimumHeight(140);
    list->setUniformItemSizes(true);
    auto *split = new QBoxLayout(QBoxLayout::LeftToRight);
    split->addWidget(list, 2);
    auto *editor = new QVBoxLayout;
    makeEditor(editor);
    split->addLayout(editor, 3);
    auto resize = [split](bool compact) {
        split->setDirection(compact ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    };
    resize(window.isCompact());
    connect(&window, &WorkspaceWindow::compactChanged, this, resize);
    body->addLayout(split, 1);

    auto *bulk = new QHBoxLayout;
    bulkField = named(new QComboBox, "bulkField");
    bulkField->setAccessibleName("统一修改的字段");
    for (const auto &c : columns) bulkField->addItem(c.first);
    bulkField->addItem("添加标签");
    bulkValue = named(new QLineEdit, "bulkValue");
    bulkValue->setAccessibleName("给勾选项统一填写");
    bulkValue->setPlaceholderText("统一填写");
    bulkValue->setMaxLength(std::numeric_limits<int>::max());
    bulkValue->setMinimumWidth(42);
    auto *apply = button("应用到勾选项", "bulkApply");
    bulk->addWidget(bulkField);
    bulk->addWidget(bulkValue, 1);
    bulk->addWidget(apply);
    body->addLayout(bulk);
    saveButton = button("去重并保存", "saveBatch", true);
    body->addWidget(saveButton, 0, Qt::AlignRight);
    layout->addWidget(panel, 1);
    space = new QWidget;
    layout->addWidget(space, 1);
    panel->hide();
    connect(list, &QListWidget::currentRowChanged, this, &BatchPage::display);
    connect(list, &QListWidget::itemChanged, this, &BatchPage::countSelection);
    connect(selectAll, &QPushButton::clicked, this, [this] {
        const bool all = checked().size() == rows.size();
        QSignalBlocker block(list);
        for (int i = 0; i < list->count(); ++i)
            list->item(i)->setCheckState(all ? Qt::Unchecked : Qt::Checked);
        countSelection();
    });
    connect(apply, &QPushButton::clicked, this, &BatchPage::applyField);
    connect(suggest, &QPushButton::clicked, this, [this] { generate(true); });
    connect(notes->generate, &QPushButton::clicked, this, [this] { generate(false); });
    connect(saveButton, &QPushButton::clicked, this, &BatchPage::save);
    connect(pdf, &QPushButton::clicked, this, [this] {
        openPdf(FileDialog::openFile(&window, {}, {{"PDF 文档", {"pdf"}}}));
    });
    connect(existing, &QPushButton::clicked, this, [this,filtered] {
        const auto indexes = filtered();
        if (indexes.isEmpty()) return status->setText("摘录库当前没有匹配结果。");
        if (!canDiscard()) return;
        QList<BatchChange> changes;
        for (int index : indexes) {
            const auto &entry = library.entries().at(index);
            changes.append({index,entry,entry});
        }
        load(std::move(changes));
        status->setText("勾选要整理的摘录，可逐条编辑或统一填写。");
    });
    connect(reader, &PdfReader::progress, status, &QLabel::setText);
    connect(reader, &PdfReader::finished, this, [this](const QList<PdfHighlight> &items, const QString &notice) {
        setBusy(false);
        if (items.isEmpty()) return status->setText(notice);
        QList<BatchChange> changes;
        for (const auto &item : items) {
            const auto source = file + QString(" · 第 %1 页").arg(item.page);
            changes.append({-1, {}, {item.text, {}, source, {}, "知识笔记", {}}});
        }
        load(std::move(changes));
        status->setText(QString("提取到 %1 处高亮，尚未写入摘录库。").arg(items.size()) + notice);
    });
    connect(generator, &Generator::finished, this, &BatchPage::finishGeneration);
    connect(generator, &Generator::progress, this, [this](int done, int total) {
        status->setText(QString("正在%1，已完成 %2 / %3 条…")
            .arg(classifying ? "分类" : "生成").arg(done).arg(total));
    });
    connect(&assistant, &Assistant::configurationChanged, this, [this] { generator->cancel(); });
    connect(stop, &QPushButton::clicked, this, [this] {
        if (generator->busy()) generator->cancel();
        else reader->cancel();
    });
}

void BatchPage::makeEditor(QVBoxLayout *layout)
{
    auto *text = named(new QPlainTextEdit, "batchText");
    text->setAccessibleName("当前摘录正文");
    text->setTabChangesFocus(true);
    text->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    text->setMinimumHeight(text->fontMetrics().lineSpacing()*4+16);
    fields->bind("正文", *text, "plainText");
    layout->addWidget(text, 1);
    notes = new AnnotationEditor(*fields, true);
    layout->addWidget(notes);
    auto *group = new RecordFields;
    for (const auto &c : columns) {
        if (c.second == &Entry::type) {
            auto *type = named(new QComboBox, "batchType");
            type->setAccessibleName(c.first);
            type->addItems(types);
            fields->bind(c.first, *type, "currentText");
            group->add(c.first, type);
        } else {
            auto *edit = named(c.second == &Entry::source ? new SourceEdit : new QLineEdit, "batch_" + c.first);
            edit->setAccessibleName(c.first);
            if (c.second == &Entry::speaker) edit->setPlaceholderText("选填");
            if (c.second == &Entry::source) edit->setPlaceholderText("显示时自动加《》");
            edit->setMaxLength(std::numeric_limits<int>::max());
            fields->bind(c.first, *edit, "text");
            group->add(c.first, edit);
        }
    }
    layout->addWidget(group);
    connect(fields, &DataBinding::valueChanged, this, [this](const QString &name, const QVariant &value) {
        const int i = list->currentRow();
        if (switching || i < 0) return;
        auto &entry = rows[i].after;
        if (name == "正文") entry.text = value.toString();
        if (name == "tags" || name == "translation" || name == "translationLanguage") notes->read(entry);
        for (const auto &c : columns)
            if (c.first == name) entry.*c.second = fieldValue(c.second, value.toString());
        list->item(i)->setCheckState(Qt::Checked);
        updateTitle(i);
    });
}

void BatchPage::display(int index)
{
    if (index < 0) return;
    switching = true;
    const auto &entry = rows.at(index).after;
    fields->setValue("正文", entry.text);
    notes->display(entry);
    for (const auto &c : columns) fields->setValue(c.first, entry.*c.second);
    switching = false;
}

void BatchPage::updateTitle(int index)
{
    QSignalBlocker block(list);
    const auto &change = rows.at(index);
    const auto &entry = change.after;
    auto title = entry.text.left(120).simplified();
    if (!entry.speaker.trimmed().isEmpty()) title.prepend(entry.speaker.left(32) + " · ");
    if (!entry.theme.isEmpty()) title.prepend(entry.theme.left(32) + " · ");
    if (!(change.before == entry) && change.index >= 0) title.prepend("• ");
    list->item(index)->setText(title);
    list->item(index)->setToolTip(Qt::convertFromPlainText(entry.displaySource()));
}

void BatchPage::load(QList<BatchChange> changes)
{
    {
        QSignalBlocker block(list);
        list->clear();
        rows = std::move(changes);
        for (int i = 0; i < rows.size(); ++i) {
            auto *item = new QListWidgetItem(list);
            item->setCheckState(rows.at(i).index == -1 ? Qt::Checked : Qt::Unchecked);
            item->setSizeHint({0, list->fontMetrics().height()+14});
            updateTitle(i);
        }
    }
    bulkValue->clear();
    panel->setVisible(!rows.isEmpty());
    space->setVisible(rows.isEmpty());
    if (!rows.isEmpty()) list->setCurrentRow(0);
    countSelection();
}

QList<int> BatchPage::checked() const
{
    QList<int> result;
    for (int i = 0; i < list->count(); ++i)
        if (list->item(i)->checkState() == Qt::Checked) result.append(i);
    return result;
}

void BatchPage::countSelection()
{
    const int n = checked().size();
    selection->setText(QString("%1 / %2 条").arg(n).arg(rows.size()));
    selectAll->setText(n == rows.size() ? "全不选" : "全选");
    saveButton->setEnabled(n > 0);
    suggest->setEnabled(n > 0);
    notes->generate->setEnabled(n > 0);
}

bool BatchPage::canDiscard() const
{
    for (const auto &row : rows)
        if (!(row.before == row.after))
            return Dialogs::confirm(&window, "尚未保存批量整理结果", "要放弃当前列表中的修改和待导入摘录吗？", "放弃", true);
    return true;
}

void BatchPage::openPdf(const QString &path)
{
    if (path.isEmpty()) return;
    window.setCurrentPage("batch");
    if (busy || !canDiscard()) return;
    file = QFileInfo(path).fileName();
    status->setText("正在本机读取高亮…");
    setBusy(true);
    reader->start(path);
}

void BatchPage::setBusy(bool value)
{
    busy = value;
    panel->setEnabled(!busy);
    toolbar->setEnabled(!busy);
    stop->setVisible(busy);
    if (!busy) {
        targets.clear();
        targetLanguage.clear();
    }
}

void BatchPage::applyField()
{
    const auto value = bulkValue->text();
    const auto indexes = checked();
    if (indexes.isEmpty()) return status->setText("请先勾选摘录。");
    if (value.trimmed().isEmpty() || value.contains('|'))
        return status->setText("请填写有效的统一内容，不能包含竖线。");
    if (bulkField->currentIndex() == columns.size()) {
        const auto tags = parseTags(value);
        if (tags.isEmpty()) return status->setText("请填写有效的标签。");
        for (int i : indexes) {
            auto &existing = rows[i].after.tags;
            existing = parseTags((existing + tags).join(','));
            updateTitle(i);
        }
        display(list->currentRow());
        notes->expand();
        return status->setText(QString("已为 %1 条摘录添加标签，尚未保存。").arg(indexes.size()));
    }
    const auto member = columns.at(bulkField->currentIndex()).second;
    if (member == &Entry::type && !types.contains(value))
        return status->setText("类型可填句子、词语或知识笔记。");
    for (int i : indexes) {
        rows[i].after.*member = fieldValue(member, value);
        updateTitle(i);
    }
    display(list->currentRow());
    status->setText(QString("已填写 %1 条的%2，保存前仍可修改。").arg(indexes.size()).arg(bulkField->currentText()));
}

void BatchPage::save()
{
    QList<BatchChange> changes, remaining;
    for (int i = 0; i < rows.size(); ++i) {
        if (list->item(i)->checkState() == Qt::Checked) changes.append(rows.at(i));
        else if (!(rows.at(i).after == rows.at(i).before)) remaining.append(rows.at(i));
    }
    if (changes.isEmpty()) return;
    BatchResult result;
    int invalid = -1;
    auto error = library.batch(changes, result, false, &invalid);
    if (!error.isEmpty()) {
        if (invalid >= 0) list->setCurrentRow(checked().at(invalid));
        return status->setText(error);
    }
    if (!Dialogs::confirm(&window,"保存勾选项",stats(result) + "。仅合并所有字段完全相同的记录。", "保存")) return;
    error = library.batch(changes, result, true);
    if (!error.isEmpty()) return status->setText(error);
    for (auto &row : remaining)
        if (row.index >= 0) row.index = library.entries().indexOf(row.before);
    load(std::move(remaining));
    if (!rows.isEmpty() && !checked().isEmpty()) selectAll->click();
    status->setText("已保存。" + stats(result) + (rows.isEmpty() ? "。" : "。未勾选的草稿已保留。"));
    updated();
}

void BatchPage::generate(bool classify)
{
    const auto config = assistant.config();
    const auto error = Research::validate(config);
    if (!error.isEmpty()) return status->setText("请先到「设置」填写模型信息。" + error);
    const auto indexes = checked();
    if (indexes.isEmpty() || busy) return;
    GenerationOptions options;
    if (classify) {
        if (!Dialogs::confirm(&window, "AI 分类",
                QString("将向 %1 分批发送勾选的 %2 条正文。只建议主题，确认保存后才会写入摘录库。")
                .arg(config.endpoint).arg(indexes.size()), "发送")) return;
    } else {
        const auto selected = askGeneration(window,config,indexes.size());
        if (!selected) return;
        options = *selected;
    }
    QList<GenerationInput> inputs;
    targets.clear();
    for (int i : indexes) {
        const auto &entry = rows.at(i).after;
        const auto request = classify ? GenerationInput{entry.text, false, false, true} : options.input(entry);
        if (!request.tags && !request.translation && !request.theme) continue;
        inputs.append(request);
        targets.append(i);
    }
    if (targets.isEmpty()) return status->setText("所选内容已填写。需要重新生成时可选择替换。");
    classifying = classify;
    targetLanguage = options.language;
    setBusy(true);
    generator->start(config,inputs,targetLanguage);
}

void BatchPage::finishGeneration(const QList<GenerationResult> &results, const QString &error)
{
    if (!error.isEmpty() || results.size() != targets.size() || results.isEmpty()) {
        setBusy(false);
        const auto message = error.isEmpty() ? QString("返回条数有误。") : error;
        return status->setText(message + (classifying ? " 本次分类未应用。" : " 本次生成未应用。"));
    }
    for (int i = 0; i < targets.size(); ++i) {
        auto &entry = rows[targets.at(i)].after;
        const auto &result = results.at(i);
        if (!result.theme.isEmpty()) entry.theme = result.theme;
        if (!result.tags.isEmpty()) entry.tags = result.tags;
        if (!result.translation.isEmpty()) {
            entry.translation = result.translation;
            entry.translationLanguage = targetLanguage;
        }
        updateTitle(targets.at(i));
    }
    list->setCurrentRow(targets.first());
    display(list->currentRow());
    if (!classifying) notes->expand();
    setBusy(false);
    status->setText(QString("已为 %1 条摘录%2，请核对后保存。")
        .arg(results.size()).arg(classifying ? "建议主题" : "生成内容"));
}
