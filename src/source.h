#pragma once

#include <QRegularExpression>
#include <QStringView>

namespace Source {
inline QStringView unwrapped(QStringView title)
{
    title = title.trimmed();
    while (title.startsWith(u'《') && title.endsWith(u'》'))
        title = title.sliced(1, title.size() - 2).trimmed();
    return title;
}

// Page numbers may be inside or outside the title marks. Keep the original filename.
inline QStringView title(QStringView source, QString *page = nullptr)
{
    const auto text = unwrapped(source);
    static const QRegularExpression suffix(QStringLiteral("·\\h*第\\h*([0-9]+)\\h*页$"));
    const auto match = suffix.match(text);
    if (!match.hasMatch()) return text;
    if (page) *page = "第 " + match.captured(1) + " 页";
    return unwrapped(text.left(match.capturedStart()));
}
} // namespace Source
