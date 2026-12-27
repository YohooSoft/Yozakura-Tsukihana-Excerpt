#pragma once

#include "desktop.h"
#include <QList>
#include <QString>
#include <QStringList>
#include <optional>

QString formatSource(const QString &source);
QStringList parseTags(const QString &input);

struct Entry {
    QString text, theme, source, author, type, meaning;
    QString speaker = {};
    QStringList tags = {};
    QString translation = {};
    QString translationLanguage = {};
    QString displaySource() const { return formatSource(source); }
    QString citation() const;
    QString signature() const;
    bool operator==(const Entry &other) const;
};

struct BatchChange {
    int index; // -1 appends, otherwise before must match the original row at index.
    Entry before, after;
};

struct BatchResult {
    int added = 0, updated = 0, merged = 0;
};

class Library {
public:
    explicit Library(QString path);
    const QString &filePath() const { return path_; }
    QString load();
    QString add(const Entry &entry);
    QString batch(const QList<BatchChange> &changes, BatchResult &result, bool apply, int *invalid = nullptr);
    QString importFile(const QString &path, const QString &shortType, int &added);
    QString exportFile(const ExcerptUi::FileTarget &target) const;
    const QList<Entry> &entries() const { return rows_; }
    QList<int> search(const Entry &filter) const;
    QList<int> review() const;
    int initialCount() const { return initialCount_; }

private:
    QString checkSnapshot() const;
    QString commit(QList<Entry> candidate);

    QString path_;
    QList<Entry> rows_;
    // Absent means the first save must create a new file, even for an empty library.
    std::optional<QByteArray> snapshot_;
    int initialCount_ = 0;
    bool ready_ = false;
};
