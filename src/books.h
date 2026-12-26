#pragma once

#include "library.h"

struct Book {
    QString title;
    QString author;
    QList<int> rows;
    bool namesake = false;
    QString label() const;
};

QList<Book> collectBooks(const QList<Entry> &entries);
QString bookDraft(const Book &book, const QList<Entry> &entries, int *included = nullptr);
