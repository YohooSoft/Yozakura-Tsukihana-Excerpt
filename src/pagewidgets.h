#pragma once
#include <tsukihana/windows.h>
#include <QLabel>
#include <QPushButton>

namespace PageWidgets {
using tsukihana::windows::Tahoe;
inline const QStringList types{"句子", "词语", "知识笔记"};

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
