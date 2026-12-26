#include "library.h"

#include <QDir>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QStringDecoder>
#include <algorithm>
#include <filesystem>
#include <numeric>
#include <utility>

using tsukihana::windows::Files;
using tsukihana::windows::FileTarget;

namespace {
const QString unavailable = QStringLiteral("摘录库未成功加载，无法操作。");

// Headers lack delimiters and cannot collide with valid records.
const QString multilineHeader = QStringLiteral("#!Excerpt-cau-v2");
const QString speakerHeader = QStringLiteral("#!Excerpt-cau-v3");
enum class Format { Plain, Multiline, Speaker };

QString validate(const Entry &row)
{
    if (row.text.trimmed().isEmpty()) return "正文不能为空或只有空白。";
    for (const QString *field : {&row.text, &row.theme, &row.source, &row.author,
                                &row.type, &row.meaning, &row.speaker}) {
        if (field->contains('|') || field->contains('\r') ||
            (field != &row.text && field->contains('\n')))
            return "字段不能包含竖线或回车，只有正文可以换行。";
        if (!field->isValidUtf16()) return "字段中有无效的 Unicode 字符。";
    }
    if (row.type != "句子" && row.type != "词语" && row.type != "知识笔记")
        return "类型只能是句子、词语或知识笔记。";
    return {};
}

// Always use all seven fields as the key, even when reading older files.
QString record(const Entry &row, Format format = Format::Speaker)
{
    QString text = row.text;
    if (format != Format::Plain) text.replace("\\", "\\\\").replace("\n", "\\n");
    QString line = text + '|' + row.theme + '|' + row.source + '|' + row.author + '|'
        + row.type + '|' + row.meaning;
    if (format == Format::Speaker) line += '|' + row.speaker;
    return line;
}

QByteArray encode(const QList<Entry> &rows)
{
    QByteArray bytes;
    auto format = Format::Plain;
    for (const auto &row : rows) {
        if (!row.speaker.isEmpty()) {
            format = Format::Speaker;
            break;
        }
        if (row.text.contains('\n')) format = Format::Multiline;
    }
    if (format == Format::Speaker) bytes = speakerHeader.toUtf8() + '\n';
    else if (format == Format::Multiline) bytes = multilineHeader.toUtf8() + '\n';
    // Protect a literal leading U+FEFF in the first entry from BOM removal.
    else if (!rows.isEmpty() && rows.first().text.startsWith(QChar::ByteOrderMark))
        bytes.append("\xef\xbb\xbf");
    for (const auto &row : rows) {
        bytes.append(record(row, format).toUtf8());
        bytes.append('\n');
    }
    return bytes;
}

QString parse(const QByteArray &bytes, bool legacy, const QString &shortType, QList<Entry> &rows)
{
    // Stateless decoding flags a truncated final code point as an error too.
    QStringDecoder decoder(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
    const QString text = decoder.decode(bytes);
    if (decoder.hasError()) return "文件不是有效的 UTF-8 文本。";

    QSet<QString> seen;
    for (const auto &existing : std::as_const(rows)) seen.insert(record(existing));
    auto format = Format::Plain;
    qsizetype start = 0;
    for (int line = 1; start < text.size(); ++line) {
        const auto end = text.indexOf('\n', start);
        auto value = text.mid(start, end < 0 ? -1 : end - start);
        if (end >= 0 && value.endsWith('\r')) value.chop(1);
        start = end < 0 ? text.size() : end + 1;

        if (!legacy && line == 1 && (value == multilineHeader || value == speakerHeader)) {
            format = value == speakerHeader ? Format::Speaker : Format::Multiline;
            if (start == text.size()) return "文件头后缺少摘录。";
            continue;
        }
        const auto fields = value.split('|', Qt::KeepEmptyParts);
        const int columns = legacy ? 4 : (format == Format::Speaker ? 7 : 6);
        if (fields.size() != columns)
            return QString("第 %1 行应有 %2 列，实际有 %3 列。").arg(line).arg(columns).arg(fields.size());
        Entry row{fields[0], fields[1], fields[2], fields[3], {}, {}};
        if (format != Format::Plain) {
            QString decoded;
            decoded.reserve(row.text.size());
            for (qsizetype i = 0; i < row.text.size(); ++i) {
                if (row.text[i] != '\\') {
                    decoded += row.text[i];
                    continue;
                }
                ++i;
                if (i == row.text.size() || (row.text[i] != '\\' && row.text[i] != 'n'))
                    return QString("第 %1 行的正文转义无效。").arg(line);
                decoded += row.text[i] == 'n' ? '\n' : '\\';
            }
            row.text = std::move(decoded);
        }
        if (legacy) {
            row.type = row.text.toUcs4().size() > 10 ? QStringLiteral("句子") : shortType;
        } else {
            row.type = fields[4];
            row.meaning = fields[5];
            if (format == Format::Speaker) row.speaker = fields[6];
        }
        if (const auto error = validate(row); !error.isEmpty())
            return QString("第 %1 行：%2").arg(line).arg(error);
        const auto key = record(row);
        if (!seen.contains(key)) {
            seen.insert(key);
            rows.append(std::move(row));
        }
    }
    return {};
}

bool sameFile(const QString &left, const QString &right)
{
    const QFileInfo a(left), b(right);
    // equivalent() also recognizes hard links. Check the parent separately for
    // an as-yet absent library reached through a symlinked directory.
    std::error_code error;
    if (std::filesystem::equivalent(a.filesystemFilePath(), b.filesystemFilePath(), error))
        return true;
#ifdef Q_OS_WIN
    const auto sensitivity = Qt::CaseInsensitive;
#else
    const auto sensitivity = Qt::CaseSensitive;
#endif
    return a.absoluteFilePath().compare(b.absoluteFilePath(), sensitivity) == 0 ||
        (a.fileName().compare(b.fileName(), sensitivity) == 0 &&
         std::filesystem::equivalent(a.filesystemAbsolutePath(), b.filesystemAbsolutePath(), error));
}
} // namespace

QString formatSource(const QString &source)
{
    auto title = source.trimmed();
    if (title.isEmpty()) return {};
    if (title.startsWith("《") && title.endsWith("》"))
        title = title.mid(1, title.size() - 2);
    static const QRegularExpression page(QStringLiteral(" · 第 *[0-9]+ *页$"));
    const auto offset = title.indexOf(page);
    if (title.startsWith("《") && title.contains("》")) return title;
    if (offset > 0) return "《" + title.left(offset) + "》" + title.mid(offset);
    return "《" + title + "》";
}

QString Entry::citation() const
{
    const auto title = displaySource();
    const auto writer = author.trimmed();
    if (title.isEmpty() && !writer.isEmpty()) return "作者 " + writer;
    return writer + title;
}

QString Entry::signature() const
{
    const auto name = speaker.trimmed();
    return name.isEmpty() ? QString() : "—— " + name;
}

bool Entry::operator==(const Entry &other) const
{
    return text == other.text && theme == other.theme && source == other.source &&
           author == other.author && type == other.type && meaning == other.meaning &&
           speaker == other.speaker;
}

Library::Library(QString path) : path_(std::move(path)) {}

QString Library::load()
{
    ready_ = false;
    QList<Entry> loaded;
    std::optional<QByteArray> bytes;
    const QFileInfo file(path_);
    if (path_.isEmpty() || file.isSymLink()) return "请选择有效的摘录库文件。";
    if (file.exists()) {
        QString error;
        if (!Files::readBytes(path_, bytes.emplace(), &error)) return error;
        if (error = parse(*bytes, false, {}, loaded); !error.isEmpty()) return error;
    }
    rows_ = std::move(loaded);
    snapshot_ = std::move(bytes);
    initialCount_ = rows_.size();
    ready_ = true;
    return {};
}

QString Library::checkSnapshot() const
{
    const QFileInfo file(path_);
    if (file.isSymLink()) return "请选择有效的摘录库文件。";
    if (snapshot_) {
        QByteArray current;
        QString error;
        if (!Files::readBytes(path_, current, &error)) return error;
        if (current == *snapshot_) return {};
    } else if (!file.exists()) {
        return {};
    }
    return "摘录库已被其他程序修改，请重新打开后再保存。";
}

QString Library::commit(QList<Entry> candidate)
{
    const auto bytes = encode(candidate);
    QString error = checkSnapshot();
    if (!error.isEmpty()) return error;
    if (!snapshot_ && !QDir().mkpath(QFileInfo(path_).absolutePath()))
        return "无法创建摘录库所在的目录。";
    if (!Files::writeBytes({path_, snapshot_.has_value()}, bytes, &error)) return error;
    snapshot_ = bytes;
    rows_ = std::move(candidate);
    return {};
}

QString Library::add(const Entry &entry)
{
    if (!ready_) return unavailable;
    if (const auto error = validate(entry); !error.isEmpty()) return error;
    if (rows_.contains(entry)) return "这条摘录已存在，请勿重复录入。";
    auto candidate = rows_;
    candidate.append(entry);
    return commit(std::move(candidate));
}

QString Library::batch(const QList<BatchChange> &changes, BatchResult &result, bool apply, int *invalid)
{
    result = {};
    if (invalid) *invalid = -1;
    if (!ready_) return unavailable;
    if (changes.isEmpty()) return {};

    QList<const Entry *> edits(rows_.size(), nullptr);
    for (qsizetype i = 0; i < changes.size(); ++i) {
        const auto &change = changes.at(i);
        if (invalid) *invalid = i;
        if (const auto error = validate(change.after); !error.isEmpty())
            return QString("勾选项中第 %1 条：%2").arg(i + 1).arg(error);
        const int index = change.index;
        if (index == -1) continue;
        if (index < 0 || index >= rows_.size() || !(rows_.at(index) == change.before))
            return QString("第 %1 条与原摘录不符，请重新选择。").arg(i + 1);
        if (edits.at(index))
            return QString("第 %1 条重复选择了同一条摘录。").arg(i + 1);
        edits[index] = &change.after;
    }

    if (invalid) *invalid = -1;

    // Reserve unchanged rows first. A correction can merge into one, but must
    // never move it or prevent two edits from swapping their original values.
    QSet<QString> seen;
    for (qsizetype i = 0; i < rows_.size(); ++i) {
        if (edits.at(i) && *edits.at(i) == rows_.at(i)) edits[i] = nullptr;
        if (!edits.at(i)) seen.insert(record(rows_.at(i)));
    }

    BatchResult counts;
    QList<Entry> candidate;
    candidate.reserve(rows_.size());
    auto include = [&](const Entry &entry, int &count) {
        const auto key = record(entry);
        if (seen.contains(key)) {
            ++counts.merged;
            return;
        }
        seen.insert(key);
        candidate.append(entry);
        ++count;
    };
    for (qsizetype i = 0; i < rows_.size(); ++i) {
        if (const auto *edit = edits.at(i)) include(*edit, counts.updated);
        else candidate.append(rows_.at(i));
    }
    for (const auto &change : changes)
        if (change.index == -1) include(change.after, counts.added);

    const auto error = apply && candidate != rows_ ? commit(std::move(candidate)) : checkSnapshot();
    if (!error.isEmpty()) return error;
    result = counts;
    return {};
}

QString Library::importFile(const QString &path, const QString &shortType, int &added)
{
    added = 0;
    if (path.isEmpty()) return {};
    if (!ready_) return unavailable;
    if (sameFile(path_, path)) return "不能导入当前摘录库。";
    const auto suffix = QFileInfo(path).suffix().toLower();
    if (suffix != "file" && suffix != "cau") return "请选择 .file 或 .cau 文件。";
    const QString type = shortType.isEmpty() ? QStringLiteral("词语") : shortType;
    if (suffix == "file" && type != "词语" && type != "句子")
        return "短文类型请选择词语或句子。";

    QByteArray bytes;
    QString error;
    if (!Files::readBytes(path, bytes, &error)) return error;
    auto candidate = rows_;
    if (error = parse(bytes, suffix == "file", type, candidate); !error.isEmpty()) return error;
    const int count = candidate.size() - rows_.size();
    if (!count) return {};
    if (error = commit(std::move(candidate)); !error.isEmpty()) return error;
    added = count;
    return {};
}

QString Library::exportFile(const FileTarget &target) const
{
    if (!target) return {};
    if (!ready_) return unavailable;
    if (sameFile(path_, target.path)) return "不能导出到当前摘录库。";
    QString error;
    if (!Files::writeBytes(target, encode(rows_), &error)) return error;
    return {};
}

QList<int> Library::search(const Entry &filter) const
{
    QList<int> matches;
    const auto source = filter.displaySource();
    const auto speaker = filter.speaker.trimmed();
    for (int i = 0; i < rows_.size(); ++i) {
        const auto &row = rows_[i];
        if (row.text.contains(filter.text) &&
            (filter.theme.isEmpty() || row.theme == filter.theme) &&
            (source.isEmpty() || row.displaySource() == source) &&
            (filter.author.isEmpty() || row.author == filter.author) &&
            (speaker.isEmpty() || row.speaker.trimmed() == speaker) &&
            (filter.meaning.isEmpty() || row.meaning == filter.meaning) &&
            (filter.type.isEmpty() || row.type == filter.type))
            matches.append(i);
    }
    return matches;
}

QList<int> Library::review() const
{
    QList<int> order(rows_.size());
    std::iota(order.begin(), order.end(), 0);
    std::shuffle(order.begin(), order.end(), *QRandomGenerator::global());
    if (order.size() > 10) order.resize(10);
    return order;
}
