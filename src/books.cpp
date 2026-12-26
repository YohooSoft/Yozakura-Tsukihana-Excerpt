#include "books.h"

#include <QHash>
#include <QRegularExpression>
#include <QSet>

namespace {
QStringView unwrapped(QStringView title)
{
    title = title.trimmed();
    while (title.startsWith(u'《') && title.endsWith(u'》'))
        title = title.sliced(1, title.size() - 2).trimmed();
    return title;
}

QString bookTitle(const QString &source, QString *page = nullptr)
{
    auto title = unwrapped(source);
    static const QRegularExpression suffix(QStringLiteral("·\\s*第\\s*([0-9]+)\\s*页$"));
    const auto match = suffix.match(title);
    if (match.hasMatch()) {
        if (page) *page = "第 " + match.captured(1) + " 页";
        title = unwrapped(title.left(match.capturedStart()));
    }
    if (title.endsWith(u".pdf", Qt::CaseInsensitive))
        title = unwrapped(title.chopped(4));
    return title.isEmpty() ? QString() : "《" + title.toString() + "》";
}
} // namespace

QString Book::label() const
{
    if (!namesake) return title;
    return title + " · " + (author.isEmpty() ? QStringLiteral("作者未填") : author);
}

QList<Book> collectBooks(const QList<Entry> &entries)
{
    // Resolve unknown authors only after seeing every namesake in the library.
    QHash<QString, QSet<QString>> authors;
    QList<QString> titles;
    titles.reserve(entries.size());
    for (const auto &entry : entries) {
        const auto title = bookTitle(entry.source);
        titles.append(title);
        const auto author = entry.author.trimmed();
        if (!title.isEmpty() && !author.isEmpty()) authors[title].insert(author);
    }

    QList<Book> books;
    QHash<QPair<QString, QString>, int> indexes;
    for (int row = 0; row < entries.size(); ++row) {
        const auto &title = titles.at(row);
        if (title.isEmpty()) continue;
        const auto known = authors.value(title);
        auto author = entries.at(row).author.trimmed();
        if (author.isEmpty() && known.size() == 1) author = *known.cbegin();
        const auto key = qMakePair(title, author);
        int index = indexes.value(key, -1);
        if (index < 0) {
            index = books.size();
            indexes.insert(key, index);
            books.append({title, author, {}, known.size() > 1});
        }
        books[index].rows.append(row);
    }
    return books;
}

QString bookDraft(const Book &book, const QList<Entry> &entries, int *included)
{
    if (included) *included = 0;
    if (book.title.isEmpty()) return {};
    qsizetype remaining = 12000;
    QString excerpts;
    int count = 0, total = 0;
    bool truncated = false;
    for (int row : book.rows) {
        if (row < 0 || row >= entries.size()) continue;
        const auto &entry = entries.at(row);
        QString page;
        if (bookTitle(entry.source, &page) != book.title) continue;
        const auto author = entry.author.trimmed();
        if (author != book.author && (book.namesake || !author.isEmpty())) continue;
        if (QStringView(entry.text).trimmed().isEmpty()) continue;
        ++total;
        if (truncated || !remaining) continue;
        auto text = entry.text;
        if (text.size() > remaining) {
            if (count) continue;
            qsizetype end = remaining - 1;
            if (text.at(end - 1).isHighSurrogate()) --end;
            text = text.left(end) + u'…';
            truncated = true;
        }
        remaining -= text.size();
        excerpts += "\n\n[" + QString::number(++count) + "]";
        if (!page.isEmpty()) excerpts += " " + page;
        const auto speaker = entry.speaker.trimmed();
        if (!speaker.isEmpty()) excerpts += " · 说话人 " + speaker;
        excerpts += '\n' + text;
    }
    if (!count) return {};
    if (included) *included = count;
    QString draft = "这本书有哪些值得细读的地方？\n" + book.author + book.title;
    if (count == total) draft += QString(" · %1 条摘录").arg(count);
    else draft += QString(" · 本次引用 %1 / %2 条摘录").arg(count).arg(total);
    if (truncated) draft += "（首条摘录过长，已截断）";
    return draft + excerpts;
}
