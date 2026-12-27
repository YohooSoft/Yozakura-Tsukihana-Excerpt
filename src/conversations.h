#pragma once

#include <QJsonArray>
#include <QStringList>
#include <optional>

struct Turn {
    QString prompt, reply;
    bool batched = false;
};

struct Conversation {
    QString id, endpoint;
    QList<Turn> turns;
    QByteArray revision;

    // The transcript stays complete. Only a bounded selection travels on a follow-up.
    QJsonArray recent(int budget) const;
    QString title() const;
    QString transcript() const;
};

class Conversations {
public:
    explicit Conversations(const QString &libraryPath);
    QStringList list() const;
    QString caption(const QString &id) const;
    std::optional<Conversation> read(const QString &id) const;
    QString save(Conversation &chat) const;
    bool remove(const QString &id) const;
private:
    QString directory_;
    QString path(const QString &id) const;
};
