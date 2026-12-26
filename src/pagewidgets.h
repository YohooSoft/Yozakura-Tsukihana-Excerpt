#pragma once
#include "library.h"
#include <QLineEdit>
#include <QStyleOptionFrame>
#include <QStylePainter>
#include <QLabel>
#include <QPushButton>

namespace PageWidgets {
using tsukihana::windows::Tahoe;
inline const QStringList types{"句子", "词语", "知识笔记"};

// Show citation punctuation without mutating the bound text or its undo history.
class SourceEdit final : public QLineEdit {
    void paintEvent(QPaintEvent *event) override
    {
        if (hasFocus() || text().isEmpty()) return QLineEdit::paintEvent(event);
        QStyleOptionFrame option;
        initStyleOption(&option);
        QStylePainter painter(this);
        painter.drawPrimitive(QStyle::PE_PanelLineEdit, option);
        const auto area = style()->subElementRect(QStyle::SE_LineEditContents, &option, this)
                              .marginsRemoved(textMargins()).adjusted(2,0,-2,0);
        const auto title = fontMetrics().elidedText(formatSource(text()), Qt::ElideMiddle, area.width());
        painter.drawItemText(area, alignment(), option.palette, isEnabled(), title, QPalette::Text);
    }
};

class RecordFields final : public tsukihana::windows::SettingsGroup {
    void resizeEvent(QResizeEvent *event) override
    {
        SettingsGroup::resizeEvent(event);
        // Stacked labels need more room than the group's single-row size hint.
        const int required = heightForWidth(width());
        if (required > 0 && minimumHeight() != required) setMinimumHeight(required);
    }
};

template<class T>
T *named(T *widget, const QString &name)
{
    widget->setObjectName(name);
    return widget;
}

inline QLabel *label(const QString &text, int size = 0, bool bold = false)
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

inline QPushButton *button(const QString &text, const QString &name, bool primary = false)
{
    auto *b = named(new QPushButton(text), name);
    if (primary) Tahoe::setButtonStyle(*b, Tahoe::Button::Prominent);
    return b;
}

} // namespace PageWidgets
