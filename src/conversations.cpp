#include "conversations.h"
#include "research.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>

namespace {
QString shorten(const QString &text, int limit)
{
    if (text.size() <= limit) return text;
    int end = limit - 1;
    if (end > 0 && text.at(end - 1).isHighSurrogate()) --end;
    return text.left(end) + u'…';
}

QByteArray revision(const QByteArray &bytes)
{
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
}
} // namespace

QJsonArray Conversation::recent(int budget) const
{
    QJsonArray context;
    for (auto it = turns.crbegin(); it != turns.crend() && budget >= 128; ++it) {
        auto prompt = it->prompt;
        // A follow-up never silently re-sends a long book that required confirmation.
        if (it->batched)
            prompt = shorten(prompt.section('\n', 0, 1), 520) + "\n（已分批阅读，以下是汇总回答。）";
        if (prompt.size() + it->reply.size() > budget && !context.isEmpty()) break;
        if (prompt.size() + it->reply.size() > budget) prompt = shorten(prompt, budget / 2);
        const auto reply = shorten(it->reply, budget - prompt.size());
        context.prepend(QJsonObject{{"role", "assistant"}, {"content", reply}});
        context.prepend(QJsonObject{{"role", "user"}, {"content", prompt}});
        budget -= prompt.size() + reply.size();
    }
    return context;
}

QString Conversation::title() const
{
    if (turns.isEmpty()) return {};
    const auto &first = turns.first().prompt;
    const auto line = first.section('\n', 1, 1);
    if (line.contains(u'《') && line.endsWith("条摘录")) return shorten(line, 64);
    return shorten(shorten(first, 200).simplified(), 64);
}

QString Conversation::transcript() const
{
    QString result;
    for (const auto &turn : turns) {
        if (!result.isEmpty()) result += '\n';
        result += "我\n" + turn.prompt + "\n\nAI\n" + turn.reply + '\n';
    }
    return result;
}

Conversations::Conversations(const QString &libraryPath)
    : directory_(libraryPath + ".conversations") {}

QString Conversations::path(const QString &id) const
{
    const QUuid parsed(id);
    if (parsed.isNull() || parsed.toString(QUuid::WithoutBraces) != id ||
        QFileInfo(directory_).isSymLink()) return {};
    const auto file = QDir(directory_).filePath(id + ".json");
    return QFileInfo(file).isSymLink() ? QString() : file;
}

QStringList Conversations::list() const
{
    QStringList ids;
    if (QFileInfo(directory_).isSymLink()) return ids;
    const auto files = QDir(directory_).entryInfoList({"*.json"}, QDir::Files | QDir::NoSymLinks, QDir::Time);
    for (const auto &file : files)
        if (!path(file.completeBaseName()).isEmpty()) ids << file.completeBaseName();
    return ids;
}

QString Conversations::caption(const QString &id) const
{
    const auto chat = read(id);
    const auto when = QFileInfo(path(id)).lastModified().toString("MM-dd hh:mm");
    return when + "   " + (chat ? chat->title() : "无法读取的对话");
}

std::optional<Conversation> Conversations::read(const QString &id) const
{
    QFile file(path(id));
    if (file.fileName().isEmpty() || !file.open(QIODevice::ReadOnly)) return {};
    const auto bytes = file.readAll();
    const auto root = QJsonDocument::fromJson(bytes).object();
    const auto endpoint = root.value("endpoint").toString();
    if (root.value("version") != 1 || !Research::addressError(endpoint).isEmpty()) return {};
    Conversation chat{id, endpoint, {}, revision(bytes)};
    for (const auto item : root.value("turns").toArray()) {
        const auto obj = item.toObject();
        const auto prompt = obj.value("prompt").toString(), reply = obj.value("reply").toString();
        if (prompt.trimmed().isEmpty() || reply.trimmed().isEmpty() || !obj.value("batched").isBool())
            return {};
        chat.turns.append(Turn{prompt, reply, obj.value("batched").toBool()});
    }
    if (chat.turns.isEmpty()) return {};
    return chat;
}

QString Conversations::save(Conversation &chat) const
{
    const QString error = "未能保存对话，请检查本机目录权限和可用空间。";
    if (chat.turns.isEmpty() || !Research::addressError(chat.endpoint).isEmpty()) return error;
    const auto id = chat.id.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) : chat.id;
    const auto name = path(id);
    if (name.isEmpty() || !QDir().mkpath(directory_)) return error;
#ifdef Q_OS_UNIX
    if (!QFile::setPermissions(directory_, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner))
        return error;
#endif
    if (!chat.id.isEmpty()) {
        QFile previous(name);
        if (!previous.open(QIODevice::ReadOnly) || revision(previous.readAll()) != chat.revision)
            return "本机对话已更改或删除，未覆盖。当前内容仍可复制。";
    } else if (QFileInfo::exists(name)) return error;
    QJsonArray turns;
    for (const auto &turn : chat.turns)
        turns.append(QJsonObject{{"prompt",turn.prompt}, {"reply",turn.reply}, {"batched",turn.batched}});
    const auto bytes = QJsonDocument(QJsonObject{{"version",1}, {"endpoint",chat.endpoint},
                                                {"turns",turns}}).toJson(QJsonDocument::Compact);
    QSaveFile file(name);
    if (!file.open(QIODevice::WriteOnly)) return error;
#ifdef Q_OS_UNIX
    if (!file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)) return error;
#endif
    if (file.write(bytes) != bytes.size() || !file.commit()) return error;
    chat.id = id;
    chat.revision = revision(bytes);
    return {};
}

bool Conversations::remove(const QString &id) const
{
    const auto name = path(id);
    return !name.isEmpty() && QFile::remove(name);
}
