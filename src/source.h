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

inline constexpr QStringView digits(u"零一二三四五六七八九");

// Each side of 万 is at most four places. Require 零 exactly where a place
// was skipped, so ambiguous abbreviations such as 一百二 stay in the title.
inline int sectionValue(QStringView part, bool afterWan = false)
{
    int value = 0, previous = afterWan ? 10000 : 0;
    while (!part.isEmpty()) {
        const bool gap = part.startsWith(u'零');
        if (gap) part = part.sliced(1);
        if (part.isEmpty()) return -1;

        const auto first = part.front();
        int digit = first == u'两' ? 2 : digits.indexOf(first);
        if (digit > 0) part = part.sliced(1);
        else if (first == u'十' && !previous) digit = 1;
        else return -1;

        int unit = 1;
        if (!part.isEmpty()) {
            if (part.front() == u'千') unit = 1000;
            else if (part.front() == u'百') unit = 100;
            else if (part.front() == u'十') unit = 10;
            else return -1;
            part = part.sliced(1);
        }
        if (first == u'两' && (unit == 10 || (unit == 1 && previous))) return -1;
        if ((previous && unit >= previous) || gap != (previous > unit * 10)) return -1;
        value += digit * unit;
        previous = unit;
    }
    return value;
}

inline QString pageNumber(QString number)
{
    if (number.isEmpty()) return {};
    if (number.front().isDigit()) return number.normalized(QString::NormalizationForm_KC);
    number.replace(u'〇', u'零');
    // A written zero also disambiguates digit-by-digit numbering (二〇八).
    if (number.contains(u'零')) {
        QString decimal;
        for (const auto ch : number) {
            const int digit = digits.indexOf(ch);
            if (digit < 0) break;
            decimal += QChar(u'0' + digit);
        }
        if (decimal.size() == number.size()) return decimal;
    }
    const QStringView text(number);
    const auto wan = text.indexOf(u'万');
    const int high = wan < 0 ? 0 : sectionValue(text.left(wan));
    const int low = sectionValue(text.sliced(wan + 1), wan >= 0);
    if (wan == 0 || high < 0 || low < 0) return {};
    return QString::number(high * 10000 + low);
}

// Page numbers may be inside or outside the title marks. Keep the original filename.
inline QStringView title(QStringView source, QString *page = nullptr)
{
    const auto text = unwrapped(source);
    static const QRegularExpression suffix(
        QStringLiteral("第\\h*([0-9０-９]+|[零〇一二两三四五六七八九十百千万]+)\\h*页$"));
    const auto match = suffix.match(text);
    if (!match.hasMatch()) return text;
    const auto prefix = text.left(match.capturedStart());
    auto book = prefix.trimmed();
    if (book.endsWith(u'·')) book.chop(1);
    else if (book.size() == prefix.size() && !(book.startsWith(u'《') && book.endsWith(u'》')))
        return text;
    const auto number = pageNumber(match.captured(1));
    if (number.isEmpty()) return text;
    if (page) *page = "第 " + number + " 页";
    return unwrapped(book);
}
} // namespace Source
