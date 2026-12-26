#include "annotations.h"
#include "pagewidgets.h"
#include <QPainter>
#include <QPainterPath>
#include <QToolBar>
#include "assistant.h"
#include "batchpage.h"
#include "pages.h"
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QTextDocument>
#include <algorithm>
#include <limits>

using namespace ExcerptUi;

namespace {
using namespace PageWidgets;

QIcon assistantIcon(const QWidget &window)
{
    QIcon icon;
    for (int scale : {1,2,3}) {
        QPixmap image(20*scale,20*scale);
        image.setDevicePixelRatio(scale);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(window.palette().text(),1.5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        QPainterPath star;
        star.moveTo(9,3);
        star.quadTo(9.8,10.2,16,11);
        star.quadTo(9.8,11.8,9,19);
        star.quadTo(8.2,11.8,2,11);
        star.quadTo(8.2,10.2,9,3);
        p.drawPath(star);
        p.drawLine(16,1,16,7);
        p.drawLine(13,4,19,4);
        p.end();
        icon.addPixmap(image);
        QPainter selected(&image);
        selected.setCompositionMode(QPainter::CompositionMode_SourceIn);
        selected.fillRect(image.rect(), window.palette().highlightedText());
        selected.end();
        icon.addPixmap(image, QIcon::Selected);
    }
    return icon;
}

class EntryView : public QWidget {
public:
    explicit EntryView(const QString &prefix, std::function<void(QString)> selectTag = {})
    {
        auto *box = new QVBoxLayout(this);
        const auto m = Tahoe::layoutMetrics(*this);
        box->setContentsMargins(0, m.controlGap, 0, 0);
        box->setSpacing(m.groupGap);

        auto *excerpt = new QVBoxLayout;
        excerpt->setSpacing(m.controlGap);
        category = named(label({}), prefix + "Category");
        text = named(label({}, 16, true), prefix + "Text");
        excerpt->addWidget(category);
        excerpt->addWidget(text);
        box->addLayout(excerpt);

        auto *attribution = new QVBoxLayout;
        attribution->setSpacing(m.labelGap);
        speaker = named(label({}, 12), prefix + "Speaker");
        citation = named(label({}, 11), prefix + "Citation");
        for (auto *part : {speaker, citation}) {
            part->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            attribution->addWidget(part);
        }
        box->addLayout(attribution);
        meaning = named(label({}, 11), prefix + "Meaning");
        box->addWidget(meaning);
        translated = new QWidget;
        auto *block = new QVBoxLayout(translated);
        block->setContentsMargins(0,0,0,0);
        block->setSpacing(m.labelGap);
        language = named(label({}), prefix + "TranslationLabel");
        translation = named(label({}, 12), prefix + "Translation");
        block->addWidget(language);
        block->addWidget(translation);
        box->addWidget(translated);
        tags = named(label({}), prefix + "Tags");
        if (selectTag) {
            tags->setTextFormat(Qt::RichText);
            tags->setTextInteractionFlags(Qt::TextBrowserInteraction);
            tags->setOpenExternalLinks(false);
            connect(tags, &QLabel::linkActivated, this, [this,selectTag](const QString &value) {
                bool ok;
                const int i = value.toInt(&ok);
                if (ok && i >= 0 && i < tagNames.size()) selectTag(tagNames.at(i));
            });
        }
        box->addWidget(tags);
        box->addStretch();
        for (auto *part : {category, text, speaker, citation, meaning, translation})
            part->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
        for (auto *part : {category, citation, language}) {
            auto colors = part->palette();
            auto tone = colors.color(QPalette::WindowText);
            tone.setAlpha(175);
            colors.setColor(QPalette::WindowText, tone);
            part->setPalette(colors);
        }
    }

    void showEntry(const Entry *entry)
    {
        const Entry empty;
        const auto &row = entry ? *entry : empty;
        text->setText(row.text);
        category->setText(row.theme.isEmpty() ? row.type : row.type + "  ·  " + row.theme);
        category->setAccessibleName("类型 " + row.type + "  主题 " + row.theme);
        speaker->setText(row.signature());
        speaker->setAccessibleName("说话人 " + row.speaker);
        speaker->setVisible(!speaker->text().isEmpty());
        citation->setText(row.citation());
        citation->setAccessibleName("作者 " + row.author + "  出处 " + row.source);
        citation->setVisible(!citation->text().isEmpty());
        meaning->setText(row.meaning);
        meaning->setVisible(!row.meaning.isEmpty());
        translation->setText(row.translation);
        translated->setVisible(!row.translation.isEmpty());
        language->setText(row.translationLanguage.isEmpty() ? "译文" : "译文 · " + row.translationLanguage);
        tagNames = row.tags;
        QStringList labels;
        for (int i = 0; i < tagNames.size(); ++i) {
            const auto tag = "#" + tagNames.at(i);
            labels << (tags->textFormat() == Qt::RichText ?
                QString("<a href=\"%1\" style=\"text-decoration:none\">%2</a>").arg(i).arg(tag.toHtmlEscaped()) : tag);
        }
        tags->setText(labels.join(tags->textFormat() == Qt::RichText ? " &nbsp; " : "   "));
        tags->setVisible(!tagNames.isEmpty());
        setVisible(entry != nullptr);
    }

private:
    QLabel *category, *text, *speaker, *citation, *meaning, *language, *translation, *tags;
    QWidget *translated;
    QStringList tagNames;
};

class Pages : public QObject {
public:
    Pages(WorkspaceWindow &host, Library &data) : QObject(&host), window(host), library(data)
    {
        makeLibrary();
        makeCapture();
        assistant = new Assistant(window, library, page("assistant", "AI 助手", ToolIcon::Inspector),
            [this](const QString &text) {
                if (draft->snapshot() != initial) return false;
                // Transferring a local search result is not consent to send it to the model.
                const bool wasAutomatic = notes->automatic->isChecked();
                notes->automatic->setChecked(false);
                draft->setValue("text", text);
                draft->setValue("author", QString());
                draft->setValue("speaker", QString());
                draft->setValue("source", QString());
                draft->setValue("type", "知识笔记");
                window.setCurrentPage("capture");
                if (wasAutomatic)
                    status->setText("已关闭自动生成。选文未发送，如需处理请点「AI 生成」。");
                fields["text"]->setFocus();
                return true;
            });
        generation = new CaptureGeneration(window, *assistant, *draft, *notes, *status);
        batch = new BatchPage(window, library, *assistant, page("batch", "批量整理", ToolIcon::Sort),
            [this] { return matches; }, [this] {
                round.clear();
                reviewEntryView->showEntry(nullptr);
                reviewCount->clear();
                next->setText("开始复习");
                refresh();
            });
        makeReview();
        makeProgress();
        auto *create = window.addTool(ToolIcon::Pencil, "添加摘录");
        create->setShortcut(QKeySequence::New);
        connect(create, &QAction::triggered, this, [this] {
            window.setCurrentPage("capture");
            fields["text"]->setFocus();
        });
        auto *find = new QShortcut(QKeySequence::Find, &window);
        connect(find, &QShortcut::activated, this, [this] {
            window.setCurrentPage("library");
            query->setFocus();
            query->selectAll();
        });
        window.setMenus({{"摘录", {MenuAction::fromAction(*create), MenuAction::fromAction(*saveAction)}}});
        refresh();
    }

private:
    QVBoxLayout *page(const QString &id, const QString &title, ToolIcon icon)
    {
        auto *scroll = new QScrollArea;
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        auto *body = new QWidget;
        auto *layout = new QVBoxLayout(body);
        const auto m = Tahoe::layoutMetrics(window);
        layout->setSpacing(m.groupGap);
        layout->setContentsMargins(m.pageInset, m.groupGap, m.pageInset, m.pageInset);
        scroll->setWidget(body);
        scroll->viewport()->setAutoFillBackground(false);
        body->setAutoFillBackground(false);
        window.addPage(id, title, scroll, id == "assistant" ? assistantIcon(window) : toolIcon(icon, window));
        if (id == "assistant") {
            window.setPageExtendsUnderTitleBar(id, true);
            const auto top = qMax(window.toolBar()->sizeHint().height(),2*m.pageInset)+m.groupGap;
            layout->setContentsMargins(m.pageInset+m.controlGap, top, m.pageInset+m.controlGap,m.labelGap);
        }
        if (id != "library" && id != "assistant" && id != "capture") layout->addWidget(label(title, 15, true));
        return layout;
    }

    void makeLibrary()
    {
        auto *layout = page("library", "摘录库", ToolIcon::List);
        auto *bar = new QHBoxLayout;
        auto *open = button("导入", "import");
        auto *out = button("导出", "export");
        query = named(new SearchField, "query");
        query->setMaxLength(std::numeric_limits<int>::max());
        query->setPlaceholderText("搜索正文");
        query->setAccessibleName("搜索正文");
        query->setMinimumWidth(80);
        bar->addWidget(query, 1);
        layout->addLayout(bar);
        auto *toggle = named(new Disclosure("筛选"), "filterToggle");
        auto *filters = new RecordFields;
        for (const auto &item : QList<QPair<QString,QString>>{
                 {"filterTheme","主题"}, {"filterSource","出处"}, {"filterAuthor","作者"},
                 {"filterSpeaker","说话人"}, {"filterMeaning","意思"},
                 {"filterTags","标签"}, {"filterTranslation","译文"}}) {
            auto *edit = named(item.first == "filterSource" ? new SourceEdit : new QLineEdit, item.first);
            edit->setMaxLength(std::numeric_limits<int>::max());
            edit->setAccessibleName(item.second);
            if (item.first == "filterTags") edit->setPlaceholderText("多个标签用逗号分隔");
            if (item.first == "filterTranslation") edit->setPlaceholderText("输入译文片段");
            filters->add(item.second, edit);
            criteria.insert(item.first, edit);
            connect(edit, &QLineEdit::textChanged, this, [this] { search(); });
        }
        filterType = named(new QComboBox, "filterType");
        filterType->addItem("全部类型");
        filterType->addItems(types);
        filters->add("类型", filterType);
        toggle->setContent(filters);
        count = label({});
        count->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        reset = button("重置", "resetFilters");
        bar->addWidget(toggle);
        bar->addWidget(reset);
        layout->addWidget(filters);
        fileStatus = named(label({}), "fileStatus");
        fileStatus->hide();
        layout->addWidget(fileStatus);
        results = named(new QListWidget, "results");
        results->setAccessibleName("搜索结果");
        results->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        results->setTextElideMode(Qt::ElideRight);
        results->setFrameShape(QFrame::NoFrame);
        results->setMinimumHeight(145);
        results->setUniformItemSizes(true);
        results->setSpacing(1);
        results->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        auto palette = results->palette();
        palette.setColor(QPalette::Highlight, palette.color(QPalette::AlternateBase));
        palette.setColor(QPalette::HighlightedText, palette.color(QPalette::Text));
        results->setPalette(palette);
        detail = new EntryView("detail", [this,toggle](const QString &tag) {
            criteria["filterTags"]->setText(tag);
            toggle->setChecked(true);
        });
        auto *split = new QBoxLayout(QBoxLayout::LeftToRight);
        split->setSpacing(Tahoe::layoutMetrics(window).pageInset);
        split->addWidget(results, 2);
        split->addWidget(detail, 3);
        layout->addLayout(split, 1);
        auto resize = [split](bool compact) {
            split->setStretch(0, compact ? 3 : 2);
            split->setDirection(compact ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
        };
        resize(window.isCompact());
        connect(&window, &WorkspaceWindow::compactChanged, this, resize);

        empty = label({}, 14);
        empty->setAlignment(Qt::AlignCenter);
        layout->addWidget(empty, 1);
        auto *footer = new QHBoxLayout;
        footer->addWidget(open);
        footer->addWidget(out);
        auto *ask = button("问 AI", "discuss");
        footer->addWidget(ask);
        connect(ask, &QPushButton::clicked, this, [this] {
            const int i = results->currentRow();
            if (i >= 0) assistant->discuss(library.entries().at(matches.at(i)));
        });
        connect(results, &QListWidget::currentRowChanged, ask, [ask](int i) { ask->setEnabled(i >= 0); });
        ask->setEnabled(false);
        footer->addWidget(count, 1);
        layout->addLayout(footer);
        connect(query, &QLineEdit::textChanged, this, [this] { search(); });
        connect(filterType, &QComboBox::currentIndexChanged, this, [this] { search(); });
        connect(reset, &QPushButton::clicked, this, [this] {
            query->clear();
            for (auto *edit : criteria) edit->clear();
            filterType->setCurrentIndex(0);
        });
        connect(results, &QListWidget::currentRowChanged, this, [this](int row) {
            detail->showEntry(row < 0 ? nullptr : &library.entries().at(matches.at(row)));
        });
        connect(open, &QPushButton::clicked, this, [this] { importRows(); });
        connect(out, &QPushButton::clicked, this, [this] {
            const auto target = FileDialog::saveFile(&window, QDir::home().filePath("摘录.cau"),
                                                     {{"摘录库", {"cau"}}});
            if (!target) return;
            const auto error = library.exportFile(target);
            report(error.isEmpty() ? "已导出至 " + target.path : error);
        });
    }

    void report(const QString &message)
    {
        fileStatus->setText(message);
        fileStatus->show();
    }

    void importRows()
    {
        const auto path = FileDialog::openFile(&window, {}, {{"摘录与 PDF", {"cau","file","pdf"}}});
        if (path.isEmpty()) return;
        if (QFileInfo(path).suffix().compare("pdf", Qt::CaseInsensitive) == 0)
            return batch->openPdf(path);
        QString shortType = "词语";
        if (QFileInfo(path).suffix().toLower() == "file") {
            Presentation sheet(Presentation::Kind::Sheet, &window);
            sheet.setWindowTitle("导入四列摘录");
            auto *box = new QVBoxLayout(&sheet);
            box->addWidget(label("十字以内的内容归为", 13, true));
            auto *choice = new QComboBox;
            choice->addItems({"词语","句子"});
            box->addWidget(choice);
            auto *ok = button("导入", "confirmImport", true);
            auto *cancel = button("取消", "cancelImport");
            box->addWidget(ok);
            box->addWidget(cancel);
            connect(ok, &QPushButton::clicked, &sheet, &QDialog::accept);
            connect(cancel, &QPushButton::clicked, &sheet, &QDialog::reject);
            if (sheet.run() != QDialog::Accepted) return;
            shortType = choice->currentText();
        }
        int added = 0;
        const auto error = library.importFile(path, shortType, added);
        if (!error.isEmpty()) return report(error);
        report(QString("已导入 %1 条新摘录").arg(added));
        refresh();
    }

    void search()
    {
        results->clear();
        Entry filter;
        filter.text = query->text();
        filter.theme = criteria["filterTheme"]->text();
        filter.source = criteria["filterSource"]->text();
        filter.author = criteria["filterAuthor"]->text();
        filter.speaker = criteria["filterSpeaker"]->text();
        filter.meaning = criteria["filterMeaning"]->text();
        filter.tags = parseTags(criteria["filterTags"]->text());
        filter.translation = criteria["filterTranslation"]->text();
        if (filterType->currentIndex()) filter.type = filterType->currentText();
        matches = library.search(filter);
        for (int index : matches) {
            const auto &e = library.entries().at(index);
            auto *item = new QListWidgetItem(QString(e.text).replace('\n', ' '), results);
            item->setToolTip(Qt::convertFromPlainText(e.text));
            item->setSizeHint({0, results->fontMetrics().height() + 18});
        }
        reset->setVisible(!query->text().isEmpty() || filterType->currentIndex() != 0 ||
                          std::any_of(criteria.cbegin(), criteria.cend(),
                                      [](auto *edit) { return !edit->text().isEmpty(); }));
        count->setText(QString("%1 条").arg(matches.size()));
        empty->setText(library.entries().isEmpty() ? "还没有摘录。点击铅笔添加，或导入文件。" :
                                                   "没有找到符合条件的摘录");
        results->setVisible(!matches.isEmpty());
        empty->setVisible(matches.isEmpty());
        if (matches.isEmpty()) detail->showEntry(nullptr);
        else results->setCurrentRow(0);
    }

    void makeCapture()
    {
        auto *layout = page("capture", "添加摘录", ToolIcon::Pencil);
        draft = new DataBinding(this);
        auto *body = named(new QPlainTextEdit, "text");
        body->setAccessibleName("正文");
        body->setPlaceholderText("写下要收藏的内容，回车换行");
        body->setTabChangesFocus(true);
        body->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
        body->setMinimumHeight(body->fontMetrics().lineSpacing() * 5 + 16);
        body->document()->setDocumentMargin(Tahoe::layoutMetrics(window).controlGap);
        body->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        fields.insert("text", body);
        draft->bind("text", *body, "plainText");
        draft->setValidator("text", [](const QVariant &value) {
            const auto text = value.toString();
            if (text.trimmed().isEmpty()) return QString("请先填写正文");
            if (text.contains('|')) return QString("正文中不能包含竖线");
            return QString();
        });
        auto *caption = label("添加摘录", 15, true);
        caption->setBuddy(body);
        auto *header = new QHBoxLayout;
        auto *save = button("保存摘录", "save", true);
        header->addWidget(caption, 1);
        header->addWidget(save);
        layout->addLayout(header);
        auto *editor = new QVBoxLayout;
        editor->setSpacing(Tahoe::layoutMetrics(window).controlGap);
        editor->addWidget(body, 1);
        status = named(label({}), "captureStatus");
        editor->addWidget(status);
        notes = new AnnotationEditor(*draft, false);
        editor->addWidget(notes);
        layout->addLayout(editor, 1);
        auto *group = new RecordFields;
        for (const auto &pair : QList<QPair<QString,QString>>{
                 {"theme","主题"}, {"source","出处"}, {"author","作者"},
                 {"speaker","说话人"}, {"type","类型"}, {"meaning","意思"}}) {
            if (pair.first == "type") {
                auto *combo = named(new QComboBox, "type");
                combo->addItems(types);
                combo->setAccessibleName("类型");
                group->add("类型", combo);
                draft->bind("type", *combo, "currentText");
                continue;
            }
            auto *edit = named(pair.first == "source" ? new SourceEdit : new QLineEdit, pair.first);
            fields.insert(pair.first, edit);
            edit->setMaxLength(std::numeric_limits<int>::max());
            edit->setAccessibleName(pair.second);
            edit->setPlaceholderText(pair.first == "source" ? "选填，自动加《》" : "选填");
            group->add(pair.second, edit);
            draft->bind(pair.first, *edit, "text");
            draft->setValidator(pair.first, [](const QVariant &value) {
                const auto s = value.toString();
                if (s.contains('|') || s.contains('\n') || s.contains('\r'))
                    return QString("字段中不能包含竖线或换行");
                return QString();
            });
        }
        layout->addWidget(group);
        initial = draft->snapshot();
        saveAction = new QAction("保存摘录", &window);
        saveAction->setShortcut(QKeySequence::Save);
        window.addAction(saveAction);
        connect(saveAction, &QAction::triggered, this, [this] { saveDraft(); });
        connect(save, &QPushButton::clicked, saveAction, &QAction::trigger);
        connect(draft, &DataBinding::valueChanged, status, &QLabel::clear);
        auto update = [this] { saveAction->setEnabled(window.currentPageId() == "capture"); };
        connect(&window, &WorkspaceWindow::currentPageChanged, this, update);
        update();
        window.setCloseGuard([this] {
            if (batch && !batch->canDiscard()) return false;
            if (draft->snapshot() == initial) return true;
            const auto choice = Dialogs::confirmSave(&window, "未完成的摘录");
            if (choice == Dialogs::SaveChoice::Discard) return true;
            if (choice == Dialogs::SaveChoice::Cancel) return false;
            window.setCurrentPage("capture");
            return saveDraft();
        });
    }

    bool saveDraft()
    {
        for (auto it = fields.cbegin(); it != fields.cend(); ++it) {
            const auto error = draft->error(it.key());
            if (!error.isEmpty()) {
                status->setText(error);
                it.value()->setFocus();
                return false;
            }
        }
        auto value = [this](const QString &name) { return draft->value(name).toString(); };
        if (!generation->readyToSave()) return false;
        Entry entry{value("text"), value("theme"), value("source"), value("author"),
                    value("type"), value("meaning"), value("speaker").trimmed()};
        notes->read(entry);
        const auto error = library.add(entry);
        if (!error.isEmpty()) {
            if (error.contains("标签") || error.contains("译文")) notes->expand();
            status->setText(error);
            return false;
        }
        notes->reset();
        for (const auto &key : {"text", "theme", "meaning", "speaker"}) draft->setValue(key, QString());
        initial = draft->snapshot();
        status->setText(QString("已保存 · 库中共 %1 条").arg(library.entries().size()));
        fields["text"]->setFocus();
        refresh();
        return true;
    }

    void makeReview()
    {
        auto *layout = page("review", "随机复习", ToolIcon::Play);
        reviewCount = named(label({}, 13), "reviewCount");
        reviewEntryView = new EntryView("review");
        reviewEntryView->showEntry(nullptr);
        next = button("开始复习", "reviewNext", true);
        layout->addWidget(reviewCount);
        layout->addWidget(reviewEntryView, 1);
        layout->addWidget(next, 0, Qt::AlignCenter);
        layout->addStretch();
        connect(next, &QPushButton::clicked, this, [this] {
            if (round.isEmpty()) {
                round = library.review();
                position = 0;
            } else {
                ++position;
            }
            if (position >= round.size()) {
                reviewEntryView->showEntry(nullptr);
                reviewCount->setText("复习完成");
                next->setText("再来一轮");
                round.clear();
                return;
            }
            reviewEntryView->showEntry(&library.entries().at(round.at(position)));
            reviewCount->setText(QString("%1 / %2").arg(position + 1).arg(round.size()));
            next->setText(position + 1 == round.size() ? "完成复习" : "下一条");
        });
    }

    void makeProgress()
    {
        auto *layout = page("progress", "我的进步", ToolIcon::Grid);
        summary = named(label({}, 13), "progressSummary");
        layout->addWidget(summary);
        auto *stats = new SettingsGroup;
        growth = named(label({}), "growth");
        baseline = label({});
        for (auto *value : {baseline, growth}) {
            value->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
            value->setWordWrap(false);
            value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        }
        stats->add("启动时", baseline);
        stats->add("增长率", growth);
        layout->addWidget(stats);
        layout->addStretch();
    }

    void refresh()
    {
        search();
        const int total = library.entries().size();
        const int start = library.initialCount();
        const int delta = total - start;
        summary->setText((delta < 0 ? QString("共 %1 条 · 本次减少 %2 条") :
                             QString("共 %1 条 · 本次新增 %2 条")).arg(total).arg(qAbs(delta)));
        baseline->setText(QString("%1 条").arg(start));
        growth->setText(start ? QString::number(100.0 * delta / start, 'g', 6) + "%" : "暂无可比基数");
        next->setEnabled(total > 0);
        if (round.isEmpty() && reviewCount->text() != "复习完成")
            reviewCount->setText(total ? QString("本轮将随机抽取 %1 条，不重复。").arg(qMin(10, total))
                                       : "暂无摘录");
    }

    WorkspaceWindow &window;
    Library &library;
    Assistant *assistant;
    BatchPage *batch = nullptr;
    SearchField *query;
    QMap<QString,QLineEdit *> criteria;
    QComboBox *filterType;
    QListWidget *results;
    QList<int> matches, round;
    int position = 0;
    EntryView *detail, *reviewEntryView;
    DataBinding *draft;
    AnnotationEditor *notes;
    CaptureGeneration *generation;
    QVariantMap initial;
    QMap<QString, QWidget *> fields;
    QAction *saveAction;
    QPushButton *reset, *next;
    QLabel *count, *status, *empty, *fileStatus, *reviewCount, *summary, *growth, *baseline;
};
} // namespace

void buildPages(WorkspaceWindow &window, Library &library)
{
    new Pages(window, library);
}
