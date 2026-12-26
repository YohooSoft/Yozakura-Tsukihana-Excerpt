#include "widgets.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QStackedWidget>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <utility>

namespace ExcerptUi {

namespace {
constexpr int sidebarWidth = 216;
}

Tahoe::Metrics Tahoe::layoutMetrics(const QWidget &widget)
{
    const int gap = qBound(6, widget.fontMetrics().height() / 2, 10);
    return {2 * gap, gap + 4, gap, gap, gap / 2};
}

QPalette Tahoe::palette(bool dark)
{
    const QColor panel(dark ? "#202124" : "#ffffff");
    const QColor base(dark ? "#191a1d" : "#ffffff");
    const QColor text(dark ? "#edf0f4" : "#202632");
    const QColor muted(dark ? "#a2abb7" : "#65707e");
    const QColor accent(dark ? "#99c7ff" : "#076be1");
    QPalette colors(panel);
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText,
                      QPalette::ToolTipText}) {
        colors.setColor(role, text);
        colors.setColor(QPalette::Disabled, role, muted);
    }
    colors.setColor(QPalette::Window, panel);
    colors.setColor(QPalette::ToolTipBase, panel);
    colors.setColor(QPalette::Base, base);
    colors.setColor(QPalette::AlternateBase, QColor(dark ? "#303f51" : "#dfeafa"));
    colors.setColor(QPalette::Button, QColor(dark ? "#353b43" : "#fdfdfd"));
    colors.setColor(QPalette::PlaceholderText, muted);
    colors.setColor(QPalette::Highlight, accent);
    colors.setColor(QPalette::HighlightedText, QColor(dark ? "#102337" : "#ffffff"));
    colors.setColor(QPalette::Link, accent);
    colors.setColor(QPalette::LinkVisited, QColor(dark ? "#cfb4fa" : "#6545aa"));
    return colors;
}

void Tahoe::setButtonStyle(QPushButton &button, Button style)
{
    if (style == Button::Plain) {
        button.setFlat(true);
        return;
    }
    auto colors = button.palette();
    for (auto group : {QPalette::Active, QPalette::Inactive}) {
        colors.setColor(group, QPalette::Button, colors.color(group, QPalette::Highlight));
        colors.setColor(group, QPalette::ButtonText, colors.color(group, QPalette::HighlightedText));
    }
    button.setPalette(colors);
}

QIcon toolIcon(ToolIcon icon, const QWidget &widget)
{
    QIcon result;
    for (const auto mode : {QIcon::Normal, QIcon::Selected}) {
        QPixmap pixmap(60, 60);
        pixmap.setDevicePixelRatio(3);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        const auto ink = mode == QIcon::Selected ? widget.palette().highlightedText()
                                                : widget.palette().windowText();
        painter.setPen(QPen(ink, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        switch (icon) {
        case ToolIcon::List:
            for (int y : {4, 10, 16}) {
                painter.drawPoint(3, y);
                painter.drawLine(7, y, 17, y);
            }
            break;
        case ToolIcon::Pencil:
            painter.drawPolygon(QPolygon{{3,17}, {4,13}, {14,3}, {17,6}, {7,16}});
            painter.drawLine(12,5,15,8);
            break;
        case ToolIcon::Inspector:
            painter.drawEllipse(3,3,10,10);
            painter.drawLine(12,12,17,17);
            break;
        case ToolIcon::Sort:
            painter.drawLine(3,4,17,4);
            painter.drawLine(3,10,13,10);
            painter.drawLine(3,16,9,16);
            break;
        case ToolIcon::Play:
            painter.drawPolygon(QPolygon{{5,3}, {16,10}, {5,17}});
            break;
        case ToolIcon::Grid:
            for (int x : {3, 12})
                for (int y : {3, 12}) painter.drawRect(x,y,5,5);
            break;
        case ToolIcon::Sidebar:
            painter.drawRoundedRect(QRect(2,3,16,14), 2, 2);
            painter.drawLine(8,3,8,17);
            break;
        }
        painter.end();
        result.addPixmap(pixmap, mode);
    }
    return result;
}

Disclosure::Disclosure(const QString &title) : QPushButton(title)
{
    setCheckable(true);
    setFlat(true);
    auto updateIcon = [this](bool open) {
        QPixmap arrow(36, 36);
        arrow.setDevicePixelRatio(3);
        arrow.fill(Qt::transparent);
        QPainter painter(&arrow);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(palette().buttonText(), 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.translate(6, 6);
        if (open) painter.rotate(90);
        painter.drawPolyline(QPolygon{{-2,-4},{2,0},{-2,4}});
        painter.end();
        setIcon(arrow);
    };
    connect(this, &QPushButton::toggled, this, updateIcon);
    updateIcon(false);
}

void Disclosure::setContent(QWidget *content)
{
    content->setVisible(isChecked());
    connect(this, &QPushButton::toggled, content, &QWidget::setVisible);
}

SettingsGroup::SettingsGroup() : form(new QFormLayout(this))
{
    const auto metrics = Tahoe::layoutMetrics(*this);
    form->setContentsMargins(0, 0, 0, 0);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setHorizontalSpacing(metrics.groupGap);
    form->setVerticalSpacing(metrics.rowGap);
}

void SettingsGroup::add(const QString &label, QWidget *field)
{
    form->addRow(label, field);
}

int SettingsGroup::heightForWidth(int width) const
{
    return form->hasHeightForWidth() ? form->totalHeightForWidth(width) : form->sizeHint().height();
}

void DataBinding::bind(const QString &name, QWidget &editor, const QByteArray &property)
{
    fields.insert(name, {&editor, property});
    values.insert(name, editor.property(property.constData()));
    auto changed = [this, name, &editor, property] {
        update(name, editor.property(property.constData()));
    };
    if (auto *line = qobject_cast<QLineEdit *>(&editor))
        connect(line, &QLineEdit::textChanged, this, changed);
    else if (auto *text = qobject_cast<QPlainTextEdit *>(&editor))
        connect(text, &QPlainTextEdit::textChanged, this, changed);
    else if (auto *combo = qobject_cast<QComboBox *>(&editor))
        connect(combo, &QComboBox::currentTextChanged, this, changed);
}

void DataBinding::setValue(const QString &name, const QVariant &value)
{
    if (values.value(name) == value) return;
    const auto field = fields.value(name);
    // Bound controls report the actual value through their change signal.
    // Metadata such as the translation language has no corresponding editor.
    if (field.editor) field.editor->setProperty(field.property.constData(), value);
    else update(name, value);
}

void DataBinding::update(const QString &name, const QVariant &value)
{
    if (values.value(name) == value) return;
    values.insert(name, value);
    emit valueChanged(name, value);
}

void DataBinding::setValidator(const QString &name, Validator validate)
{
    validators.insert(name, std::move(validate));
}

QString DataBinding::error(const QString &name) const
{
    const auto it = validators.constFind(name);
    return it == validators.cend() ? QString() : it.value()(value(name));
}

Presentation::Presentation(Kind, QWidget *parent) : QDialog(parent)
{
    setWindowModality(Qt::WindowModal);
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    setMinimumWidth(qMin(300, parent->width() - 20));
}

namespace Dialogs {
namespace {
QPushButton *addButton(QMessageBox &box, const QString &text, QMessageBox::ButtonRole role,
                       const QString &name)
{
    auto *button = box.addButton(text, role);
    button->setObjectName(name);
    return button;
}

void addCancel(QMessageBox &box)
{
    auto *cancel = addButton(box, "取消", QMessageBox::RejectRole, "dialogCancel");
    box.setDefaultButton(cancel);
    box.setEscapeButton(cancel);
}
}

SaveChoice confirmSave(QWidget *parent, const QString &title)
{
    QMessageBox box(QMessageBox::Question, title, "关闭前保存这条摘录吗？",
                    QMessageBox::NoButton, parent);
    auto *save = addButton(box, "保存", QMessageBox::AcceptRole, "dialogAccept");
    auto *discard = addButton(box, "放弃", QMessageBox::DestructiveRole, "dialogDiscard");
    addCancel(box);
    box.exec();
    if (box.clickedButton() == save) return SaveChoice::Save;
    if (box.clickedButton() == discard) return SaveChoice::Discard;
    return SaveChoice::Cancel;
}

bool confirm(QWidget *parent, const QString &title, const QString &message,
             const QString &action, bool destructive)
{
    QMessageBox box(QMessageBox::Question, title, {}, QMessageBox::NoButton, parent);
    box.setTextFormat(Qt::PlainText);
    box.setText(message);
    auto *accept = addButton(box, action, destructive ? QMessageBox::DestructiveRole
                                                      : QMessageBox::AcceptRole, "dialogAccept");
    addCancel(box);
    box.exec();
    return box.clickedButton() == accept;
}

void error(QWidget *parent, const QString &title, const QString &message)
{
    QMessageBox box(QMessageBox::Critical, title, {}, QMessageBox::Ok, parent);
    box.setTextFormat(Qt::PlainText);
    box.setText(message);
    box.exec();
}
} // namespace Dialogs

WorkspaceWindow::WorkspaceWindow(const QString &title)
    : tools(new QToolBar(this)), navigation(new QListWidget), pages(new QStackedWidget)
{
    setWindowTitle(title);
    resize(1040, 710);

    auto *central = new QWidget;
    setCentralWidget(central);
    auto *grid = new QGridLayout(central);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(0);

    auto *panel = new QWidget;
    const bool dark = palette().window().color().lightness() < 128;
    auto colors = palette();
    colors.setColor(QPalette::Window, QColor(dark ? "#2c2d30" : "#f4f4f7"));
    colors.setColor(QPalette::Base, colors.window().color());
    panel->setPalette(colors);
    panel->setAutoFillBackground(true);
    panel->setFixedWidth(sidebarWidth);
    sidebar = new QVBoxLayout(panel);
    sidebar->setContentsMargins(8, 0, 8, 12);
    navigation->setObjectName("tsukihanaSidebar");
    navigation->setAccessibleName("页面导航");
    navigation->setFrameShape(QFrame::NoFrame);
    navigation->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    navigation->setIconSize({18,18});
    auto navFont = navigation->font();
    navFont.setPixelSize(qMax(14, navigation->fontMetrics().height() - 2));
    navigation->setFont(navFont);
    navigation->setSpacing(1);
    navigation->setStyleSheet(
        "QListWidget { background: transparent; outline: none; }"
        "QListWidget::item { padding-left: 10px; border: 1px solid transparent; border-radius: 17px; }"
        "QListWidget::item:hover:!selected { background: rgba(120,120,130,30); }"
        "QListWidget::item:focus { border-color: palette(mid); }"
        "QListWidget::item:selected { background: palette(highlight); color: palette(highlighted-text); }");
    sidebar->addWidget(navigation, 1);
    grid->addWidget(panel, 0, 0);
    grid->addWidget(pages, 0, 1);

    // The assistant reserves its own top space so the toolbar can overlay its page.
    tools->setAccessibleName("摘录工具");
    tools->setToolButtonStyle(Qt::ToolButtonIconOnly);
    tools->setIconSize({18,18});
    tools->setStyleSheet(
        "QToolBar { border: none; padding: 6px 10px; background: transparent; }"
        "QToolButton { border: none; padding: 7px; border-radius: 15px; }"
        "QToolButton:hover, QToolButton:focus { background: rgba(120,120,130,32); }"
        "QToolButton:pressed { background: rgba(120,120,130,64); }"
        "QToolButton::menu-indicator { image: none; }");
    grid->addWidget(tools, 0, 0, 1, 2, Qt::AlignTop);
    toggleSidebar = addTool(ToolIcon::Sidebar, "侧栏");
    toggleSidebar->setCheckable(true);
    toggleSidebar->setChecked(true);
    toggleSidebar->setShortcut(QKeySequence("Ctrl+B"));
    heading = new QLabel;
    navFont.setBold(true);
    heading->setFont(navFont);
    heading->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    heading->setMargin(8);
    tools->addWidget(heading);
    connect(toggleSidebar, &QAction::toggled, panel, &QWidget::setVisible);
    connect(toggleSidebar, &QAction::toggled, this, [this](bool show) {
        pages->setVisible(!compact || !show);
        updatePageInsets();
        if (show) navigation->setFocus();
    });
    connect(navigation, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0 || row == pages->currentIndex()) return;
        pages->setCurrentIndex(row);
        updatePageInsets();
        emit currentPageChanged(ids.at(row));
    });
    connect(navigation, &QListWidget::itemClicked, this, &WorkspaceWindow::dismissSidebar);
    connect(navigation, &QListWidget::itemActivated, this, &WorkspaceWindow::dismissSidebar);
}

void WorkspaceWindow::addPage(const QString &id, const QString &title,
                              QWidget *page, const QIcon &icon)
{
    ids.append(id);
    pages->addWidget(page);
    auto *item = new QListWidgetItem(icon, title, navigation);
    item->setSizeHint({0, navigation->fontMetrics().height() + 18});
    if (ids.size() == 1) navigation->setCurrentRow(0);
    updatePageInsets();
}

QWidget *WorkspaceWindow::page(const QString &id) const
{
    return pages->widget(ids.indexOf(id));
}

QString WorkspaceWindow::currentPageId() const
{
    return ids.value(pages->currentIndex());
}

bool WorkspaceWindow::setCurrentPage(const QString &id)
{
    const int row = ids.indexOf(id);
    if (row < 0) return false;
    navigation->setCurrentRow(row);
    dismissSidebar();
    return true;
}

void WorkspaceWindow::dismissSidebar()
{
    if (compact) toggleSidebar->setChecked(false);
}

void WorkspaceWindow::setPageExtendsUnderTitleBar(const QString &id, bool enabled)
{
    if (enabled) extended.insert(id);
    else extended.remove(id);
    updatePageInsets();
}

void WorkspaceWindow::updatePageInsets()
{
    const int height = tools->sizeHint().height();
    sidebar->setContentsMargins(12, height + 10, 12, 12);
    if (navigation->currentItem()) {
        // The other pages already have a heading next to their main action.
        const auto id = currentPageId();
        heading->setText(id == "library" || id == "assistant" ? navigation->currentItem()->text() : QString());
        const int toggleWidth = tools->widgetForAction(toggleSidebar)->sizeHint().width();
        heading->setIndent(toggleSidebar->isChecked() && !compact ? sidebarWidth - toggleWidth : 0);
    }
    pages->setContentsMargins(0, extended.contains(currentPageId()) ? 0 : height, 0, 0);
}

void WorkspaceWindow::setSidebarFooter(QWidget *footer)
{
    sidebar->addWidget(footer);
}

QAction *WorkspaceWindow::addTool(ToolIcon icon, const QString &title)
{
    auto *action = tools->addAction(toolIcon(icon, *this), title);
    updatePageInsets();
    return action;
}

void WorkspaceWindow::setMenus(const QList<QPair<QString, QList<QAction *>>> &menus)
{
    auto *more = new QToolButton;
    more->setText("•••");
    more->setAccessibleName("更多操作");
    more->setToolTip(more->accessibleName());
    more->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(more);
    more->setMenu(menu);
    tools->addWidget(more);
    for (const auto &group : menus) menu->addActions(group.second);
    menu->addSeparator();
    auto *view = menu->addMenu("查看");
    view->addAction(toggleSidebar);
    view->addSeparator();
    for (int row = 0; row < ids.size(); ++row) {
        auto *action = view->addAction(navigation->item(row)->text());
        action->setShortcut(QKeySequence(QString("Alt+%1").arg(row + 1)));
        addAction(action);
        connect(action, &QAction::triggered, this, [this, row] { setCurrentPage(ids.at(row)); });
    }
}

void WorkspaceWindow::setCloseGuard(std::function<bool()> guard)
{
    closeGuard = std::move(guard);
}

void WorkspaceWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    const bool narrow = event->size().width() < 760;
    if (narrow == compact) return;
    compact = narrow;
    auto *panel = sidebar->parentWidget();
    panel->setMinimumWidth(compact ? 0 : sidebarWidth);
    panel->setMaximumWidth(compact ? QWIDGETSIZE_MAX : sidebarWidth);
    toggleSidebar->setChecked(!compact);
    pages->setVisible(true);
    updatePageInsets();
    emit compactChanged(compact);
}

void WorkspaceWindow::closeEvent(QCloseEvent *event)
{
    if (closeGuard && !closeGuard()) event->ignore();
    else QMainWindow::closeEvent(event);
}

} // namespace ExcerptUi
