#pragma once

#include <QAction>
#include <QDialog>
#include <QHash>
#include <QLineEdit>
#include <QMainWindow>
#include <QPointer>
#include <QPushButton>
#include <QSet>
#include <QVariant>
#include <functional>

class QFormLayout;
class QLabel;
class QListWidget;
class QStackedWidget;
class QVBoxLayout;

namespace ExcerptUi {

struct Tahoe {
    struct Metrics {
        int pageInset, groupGap, rowGap, controlGap, labelGap;
    };
    enum class Button { Prominent, Plain };
    static Metrics layoutMetrics(const QWidget &widget);
    static QPalette palette(bool dark);
    static void setButtonStyle(QPushButton &button, Button style);
};

enum class ToolIcon { List, Pencil, Inspector, Sort, Play, Grid, Sidebar };
QIcon toolIcon(ToolIcon icon, const QWidget &widget);

class SearchField : public QLineEdit {
public:
    SearchField() { setClearButtonEnabled(true); }
};

class Disclosure : public QPushButton {
public:
    explicit Disclosure(const QString &title);
    void setContent(QWidget *content);
};

class SettingsGroup : public QWidget {
public:
    SettingsGroup();
    void add(const QString &label, QWidget *field);
    int heightForWidth(int width) const override;
private:
    QFormLayout *form;
};

class DataBinding : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    using Validator = std::function<QString(const QVariant &)>;
    void bind(const QString &name, QWidget &editor, const QByteArray &property);
    void setValue(const QString &name, const QVariant &value);
    QVariant value(const QString &name) const { return values.value(name); }
    QVariantMap snapshot() const { return values; }
    void setValidator(const QString &name, Validator validate);
    QString error(const QString &name) const;

signals:
    void valueChanged(const QString &name, const QVariant &value);

private:
    struct Field {
        QPointer<QWidget> editor;
        QByteArray property;
    };
    void update(const QString &name, const QVariant &value);
    QHash<QString, Field> fields;
    QHash<QString, Validator> validators;
    QVariantMap values;
};

class Presentation : public QDialog {
public:
    enum class Kind { Sheet };
    Presentation(Kind, QWidget *parent);
    int run() { return exec(); }
};

namespace Dialogs {
enum class SaveChoice { Save, Discard, Cancel };
SaveChoice confirmSave(QWidget *parent, const QString &title);
bool confirm(QWidget *parent, const QString &title, const QString &message,
             const QString &action, bool destructive = false);
void error(QWidget *parent, const QString &title, const QString &message);
}

struct MenuAction {
    static QAction *fromAction(QAction &action) { return &action; }
};

class WorkspaceWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit WorkspaceWindow(const QString &title);
    void addPage(const QString &id, const QString &title, QWidget *page, const QIcon &icon);
    QWidget *page(const QString &id) const;
    QStringList pageIds() const { return ids; }
    QString currentPageId() const;
    bool setCurrentPage(const QString &id);
    void setPageExtendsUnderTitleBar(const QString &id, bool enabled);
    void setSidebarFooter(QWidget *footer);
    QAction *sidebarAction() const { return toggleSidebar; }
    QToolBar *toolBar() const { return tools; }
    QAction *addTool(ToolIcon icon, const QString &title);
    void setMenus(const QList<QPair<QString, QList<QAction *>>> &menus);
    void setCloseGuard(std::function<bool()> guard);
    bool isCompact() const { return compact; }

signals:
    void compactChanged(bool compact);
    void currentPageChanged(const QString &id);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    void dismissSidebar();
    void updatePageInsets();
    QToolBar *tools;
    QAction *toggleSidebar;
    QLabel *heading;
    QListWidget *navigation;
    QVBoxLayout *sidebar;
    QStackedWidget *pages;
    QStringList ids;
    QSet<QString> extended;
    bool compact = false;
    std::function<bool()> closeGuard;
};

} // namespace ExcerptUi
