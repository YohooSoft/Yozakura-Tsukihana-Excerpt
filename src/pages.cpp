#include "pages.h"
#include <QAction>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QStyledItemDelegate>
#include <QShortcut>
#include <QToolButton>
#include <limits>

using namespace tsukihana::windows;

namespace {
const QStringList types{"句子", "词语", "知识笔记"};

template<class T>
T *named(T *widget, const QString &name)
{
    widget->setObjectName(name);
    return widget;
}

QLabel *label(const QString &text, int size = 0, bool bold = false)
{
    auto *view = new QLabel(text);
    view->setTextFormat(Qt::PlainText);
    view->setWordWrap(true);
    view->setMinimumWidth(0);
    view->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    if (size) {
        auto font = view->font();
        font.setPointSize(size);
        font.setBold(bold);
        view->setFont(font);
    }
    return view;
}

QPushButton *button(const QString &text, const QString &name, bool primary = false)
{
    auto *b = named(new QPushButton(text), name);
    if (primary) Tahoe::setButtonStyle(*b, Tahoe::Button::Prominent);
    return b;
}

// The drawing stays below the text, including when the excerpt wraps.
class Paper : public QWidget {
public:
    explicit Paper(const QString &prefix)
    {
        auto *box = new QVBoxLayout(this);
        const auto m = Tahoe::layoutMetrics(*this);
        box->setContentsMargins(m.pageInset, m.pageInset, m.pageInset, 86);
        box->setSpacing(m.groupGap);
        text = named(label({}, 19, true), prefix + "Text");
        meta = named(label({}, 11), prefix + "Meta");
        meaning = named(label({}, 12), prefix + "Meaning");
        for (auto *part : {text, meta, meaning}) {
            part->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
            box->addWidget(part);
        }
        box->addStretch();
    }

    void showEntry(const Entry *e)
    {
        text->setText(e ? e->text : QString());
        meaning->setText(e ? e->meaning : QString());
        meaning->setVisible(!meaning->text().isEmpty());
        QStringList parts;
        if (e) {
            if (!e->author.isEmpty()) parts << "作者 " + e->author;
            if (!e->source.isEmpty())
                parts << "出处 " + e->source;
            if (!e->theme.isEmpty()) parts << "主题 " + e->theme;
            parts << "类型 " + e->type;
        }
        meta->setText(parts.join("    "));
        setVisible(e != nullptr);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath page;
        page.addRoundedRect(rect(), 18, 18);
        const bool dark = palette().color(QPalette::Window).lightness() < 128;
        p.fillPath(page, dark ? QColor("#223536") : QColor("#edf5ef"));
        p.setClipPath(page);
        p.setPen(Qt::NoPen);
        p.setBrush(dark ? QColor("#cf8968") : QColor("#e7a482"));
        p.drawEllipse(QPointF(width() * .71, height() - 57), 16, 16);
        p.translate(0, height());
        p.scale(width() / 400., 1.);
        for (int layer = 0; layer < 3; ++layer) {
            QPainterPath ridge;
            ridge.moveTo(0, 0);
            const int y = -38 + layer * 12;
            ridge.lineTo(0, y);
            ridge.cubicTo(60, y - 58 + layer * 23, 110, y + 38, 210, y);
            ridge.cubicTo(280, y - 29 + layer * 20, 330, y - 10, 400, y - 40);
            ridge.lineTo(400, 0);
            p.fillPath(ridge, dark ? QColor(112, 181, 168, 40) : QColor(45, 118, 106, 38));
        }
    }
private:
    QLabel *text, *meta, *meaning;
};

class ResultRow final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &index) const override
    {
        p->save();
        const bool selected = opt.state & QStyle::State_Selected;
        const auto box = opt.rect.adjusted(1, 1, -1, -1);
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(Qt::NoPen);
        const bool dark = opt.palette.window().color().lightness() < 128;
        const auto accent = dark ? QColor("#87d2bb") : QColor("#1b675c");
        if (selected || (opt.state & QStyle::State_MouseOver)) {
            auto tint = accent;
            tint.setAlpha(selected ? 40 : 18);
            p->setBrush(tint);
            p->drawRoundedRect(box, 10, 10);
        }
        auto area = box.adjusted(12, 5, -12, -5);
        area.setHeight(area.height() / 2);
        const auto lines = index.data().toString().split('\n');
        QFont font = opt.font;
        font.setPointSizeF(qMax(10., font.pointSizeF()));
        font.setWeight(QFont::DemiBold);
        p->setFont(font);
        p->setPen(selected ? accent : opt.palette.text().color());
        p->drawText(area, Qt::AlignVCenter | Qt::AlignLeft,
                    p->fontMetrics().elidedText(lines.first(), Qt::ElideRight, area.width()));
        font.setWeight(QFont::Normal);
        font.setPointSizeF(font.pointSizeF() - 1);
        p->setFont(font);
        auto secondary = opt.palette.text().color();
        secondary.setAlpha(180);
        p->setPen(secondary);
        area.translate(0, area.height());
        p->drawText(area, Qt::AlignVCenter | Qt::AlignLeft,
                    p->fontMetrics().elidedText(lines.value(1), Qt::ElideRight, area.width()));
        if (opt.state & QStyle::State_HasFocus) {
            p->setBrush(Qt::NoBrush);
            p->setPen(accent);
            p->drawRoundedRect(box, 10, 10);
        }
        p->restore();
    }
};

class Pages : public QObject {
public:
    Pages(WorkspaceWindow &host, Library &data) : QObject(&host), window(host), library(data)
    {
        makeLibrary();
        makeCapture();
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
        window.addPage(id, title, scroll, toolIcon(icon, window));
        layout->addWidget(label(title, 20, true));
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
        bar->addWidget(open);
        bar->addWidget(out);
        layout->addLayout(bar);
        auto *toggle = new Disclosure("筛选条件");
        auto *filters = new SettingsGroup;
        for (const auto &item : QList<QPair<QString,QString>>{
                 {"filterTheme","主题"}, {"filterSource","出处"}, {"filterAuthor","作者"},
                 {"filterMeaning","意思"}}) {
            auto *edit = named(new QLineEdit, item.first);
            edit->setMaxLength(std::numeric_limits<int>::max());
            edit->setAccessibleName(item.second);
            filters->add(item.second, edit);
            criteria << edit;
            connect(edit, &QLineEdit::textChanged, this, [this] { search(); });
        }
        filterType = named(new QComboBox, "filterType");
        filterType->addItem("全部类型");
        filterType->addItems(types);
        filters->add("类型", filterType);
        toggle->setContent(filters);
        auto *line = new QHBoxLayout;
        count = label({});
        count->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        auto *reset = button("重置", "resetFilters");
        line->addWidget(toggle);
        line->addWidget(reset);
        line->addWidget(count, 1);
        layout->addLayout(line);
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
        results->setSpacing(3);
        results->setItemDelegate(new ResultRow(results));
        detail = new Paper("detail");
        auto *split = new QBoxLayout(QBoxLayout::LeftToRight);
        split->addWidget(results, 2);
        split->addWidget(detail, 3);
        layout->addLayout(split, 1);
        auto resize = [split](bool compact) {
            split->setDirection(compact ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
        };
        resize(window.isCompact());
        connect(&window, &WorkspaceWindow::compactChanged, this, resize);

        empty = label({}, 14);
        empty->setAlignment(Qt::AlignCenter);
        layout->addWidget(empty, 1);
        auto *add = button("添加摘录", "firstEntry", true);
        layout->addWidget(add, 0, Qt::AlignCenter);
        emptyAction = add;
        connect(add, &QPushButton::clicked, this, [this] { window.setCurrentPage("capture"); });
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
        const auto path = FileDialog::openFile(&window, {}, {{"摘录文件", {"cau","file"}}});
        if (path.isEmpty()) return;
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
        matches = library.search({query->text(), criteria[0]->text(), criteria[1]->text(),
                                  criteria[2]->text(), filterType->currentIndex() ?
                                  filterType->currentText() : QString(), criteria[3]->text()});
        for (int index : matches) {
            const auto &e = library.entries().at(index);
            auto *item = new QListWidgetItem(e.text + "\n" + (e.author.isEmpty() ? e.type : e.author)
                                             + (e.theme.isEmpty() ? "" : "  ·  " + e.theme), results);
            item->setSizeHint({0, results->fontMetrics().height() * 2 + 30});
        }
        count->setText(QString("%1 条").arg(matches.size()));
        empty->setText(library.entries().isEmpty() ? "还没有摘录。写下第一条，或导入已有的摘录文件。" :
                                                   "没有找到符合条件的摘录");
        results->setVisible(!matches.isEmpty());
        empty->setVisible(matches.isEmpty());
        emptyAction->setVisible(library.entries().isEmpty());
        if (matches.isEmpty()) detail->showEntry(nullptr);
        else results->setCurrentRow(0);
    }

    void makeCapture()
    {
        auto *layout = page("capture", "添加摘录", ToolIcon::Pencil);
        draft = new DataBinding(this);
        auto *group = new SettingsGroup;
        for (const auto &pair : QList<QPair<QString,QString>>{
                 {"text","正文"}, {"theme","主题"}, {"source","出处"}, {"author","作者"},
                 {"type","类型"}, {"meaning","意思"}}) {
            if (pair.first == "type") {
                auto *combo = named(new QComboBox, "type");
                combo->addItems(types);
                combo->setAccessibleName("类型");
                group->add("类型", combo);
                draft->bind("type", *combo, "currentText");
                continue;
            }
            auto *edit = named(new QLineEdit, pair.first);
            fields.insert(pair.first, edit);
            edit->setMaxLength(std::numeric_limits<int>::max());
            edit->setAccessibleName(pair.second);
            edit->setPlaceholderText(pair.first == "text" ? "写下要收藏的内容" : "选填");
            group->add(pair.second, edit);
            draft->bind(pair.first, *edit, "text");
            draft->setValidator(pair.first, [key = pair.first](const QVariant &value) {
                const auto s = value.toString();
                if (key == "text" && s.trimmed().isEmpty()) return QString("请先填写正文");
                if (s.contains('|') || s.contains('\n') || s.contains('\r'))
                    return QString("字段中不能包含竖线或换行");
                return QString();
            });
        }
        layout->addWidget(group);
        initial = draft->snapshot();
        status = named(label({}), "captureStatus");
        layout->addWidget(status);
        auto *save = button("保存摘录", "save", true);
        layout->addWidget(save, 0, Qt::AlignRight);
        layout->addStretch();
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
        const auto error = library.add({value("text"), value("theme"), value("source"),
                                        value("author"), value("type"), value("meaning")});
        if (!error.isEmpty()) {
            status->setText(error);
            return false;
        }
        for (const auto &key : {"text", "theme", "meaning"}) draft->setValue(key, QString());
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
        reviewPaper = new Paper("review");
        reviewPaper->showEntry(nullptr);
        next = button("开始复习", "reviewNext", true);
        layout->addWidget(reviewCount);
        layout->addWidget(reviewPaper, 1);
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
                reviewPaper->showEntry(nullptr);
                reviewCount->setText("复习完成");
                next->setText("再来一轮");
                round.clear();
                return;
            }
            reviewPaper->showEntry(&library.entries().at(round.at(position)));
            reviewCount->setText(QString("%1 / %2").arg(position + 1).arg(round.size()));
            next->setText(position + 1 == round.size() ? "完成复习" : "下一条");
        });
    }

    void makeProgress()
    {
        auto *layout = page("progress", "我的进步", ToolIcon::Grid);
        summary = named(label({}, 16, true), "progressSummary");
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
        layout->addWidget(label("以本次打开摘录库时的条数为基数。录入和导入的新摘录都会计入，重复记录不计。"));
        layout->addStretch();
    }

    void refresh()
    {
        search();
        const int total = library.entries().size();
        const int start = library.initialCount();
        const int delta = total - start;
        summary->setText(QString("共 %1 条 · 本次新增 %2 条").arg(total).arg(delta));
        baseline->setText(QString("%1 条").arg(start));
        growth->setText(start ? QString::number(100.0 * delta / start, 'g', 6) + "%" : "暂无可比基数");
        next->setEnabled(total > 0);
        if (round.isEmpty() && reviewCount->text() != "复习完成")
            reviewCount->setText(total ? QString("本轮将随机抽取 %1 条，不重复。").arg(qMin(10, total))
                                       : "暂无摘录");
    }

    WorkspaceWindow &window;
    Library &library;
    SearchField *query;
    QList<QLineEdit *> criteria;
    QComboBox *filterType;
    QListWidget *results;
    QList<int> matches, round;
    int position = 0;
    Paper *detail, *reviewPaper;
    DataBinding *draft;
    QVariantMap initial;
    QMap<QString, QLineEdit *> fields;
    QAction *saveAction;
    QPushButton *emptyAction, *next;
    QLabel *count, *status, *empty, *fileStatus, *reviewCount, *summary, *growth, *baseline;
};
} // namespace

void buildPages(WorkspaceWindow &window, Library &library)
{
    new Pages(window, library);
}
