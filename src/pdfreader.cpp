#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#ifdef EXCERPT_PDF_WORKER

#include <ErrorCodes.h>
#include <GlobalParams.h>
#include <PDFDoc.h>
#include <Page.h>
#include <TextOutputDev.h>

#include <QFile>
#include <QPolygonF>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
struct Region {
    QPolygonF polygon;
    QRectF bounds;
    bool matched = false;
};

// QuadPoints occur both in perimeter order and in the Z order used by Acrobat.
// Order the transformed corners around their center to handle both conventions.
QList<Region> regionsFor(const Object &points, const double *matrix)
{
    QList<Region> regions;
    if (!points.isArray() || points.arrayGetLength() % 8 != 0) return {};
    for (int i = 0; i < points.arrayGetLength(); i += 8) {
        QPolygonF polygon;
        QPointF center;
        for (int j = i; j < i + 8; j += 2) {
            const auto x = points.arrayGet(j);
            const auto y = points.arrayGet(j + 1);
            if (!x.isNum() || !y.isNum()) return {};
            const QPointF p(matrix[0] * x.getNum() + matrix[2] * y.getNum() + matrix[4],
                            matrix[1] * x.getNum() + matrix[3] * y.getNum() + matrix[5]);
            if (!std::isfinite(p.x()) || !std::isfinite(p.y())) return {};
            polygon.append(p);
            center += p * 0.25;
        }
        std::sort(polygon.begin(), polygon.end(), [center](QPointF a, QPointF b) {
            return std::atan2(a.y() - center.y(), a.x() - center.x())
                 < std::atan2(b.y() - center.y(), b.x() - center.x());
        });
        regions.append({polygon, polygon.boundingRect()});
    }
    return regions;
}

struct Glyph {
    QPointF center;
    char32_t code;
    int line;
    bool spaceBefore;
};

// Keep Poppler's reading order, line breaks and word boundaries. Only page
// content is rendered, never appearance streams or comments on annotations.
QList<Glyph> pageGlyphs(PDFDoc &doc, int page, int rotation)
{
    TextOutputDev output(nullptr, false, 0, false, false);
    doc.displayPage(&output, page, 72, 72, rotation, false, true, false, nullptr, nullptr,
                    [](Annot *, void *) { return false; });
    QList<Glyph> glyphs;
    int lineNumber = 0;
    for (auto flow = output.getFlows(); flow; flow = flow->getNext()) {
        for (auto block = flow->getBlocks(); block; block = block->getNext()) {
            for (auto line = block->getLines(); line; line = line->getNext()) {
                ++lineNumber;
                bool space = false;
                for (auto word = line->getWords(); word; word = word->getNext()) {
                    for (int i = 0; i < word->getLength(); ++i) {
                        double x1, y1, x2, y2;
                        word->getCharBBox(i, &x1, &y1, &x2, &y2);
                        glyphs.append({{(x1 + x2) / 2, (y1 + y2) / 2},
                                       *word->getChar(i), lineNumber, space && i == 0});
                    }
                    space = word->hasSpaceAfter();
                }
            }
        }
    }
    return glyphs;
}

QString selectedText(const QList<Glyph> &glyphs, QList<Region> regions)
{
    if (regions.isEmpty()) return {};
    QString text;
    int previousLine = 0;
    bool gap = false;
    for (const Glyph &glyph : glyphs) {
        bool selected = false;
        for (Region &region : regions) {
            if (region.bounds.contains(glyph.center)
                && region.polygon.containsPoint(glyph.center, Qt::OddEvenFill)) {
                selected = region.matched = true;
            }
        }
        if (!selected) {
            gap = true;
            continue;
        }
        if (glyph.code > 0x10ffff || glyph.code == 0xfffd || QChar::isSurrogate(glyph.code)
            || QChar::category(glyph.code) == QChar::Other_Control)
            return {};
        if (previousLine && previousLine != glyph.line) text += '\n';
        else if (previousLine && (glyph.spaceBefore || gap)) text += ' ';
        text += QChar::fromUcs4(glyph.code);
        previousLine = glyph.line;
        gap = false;
    }
    // Never present an incomplete multi-line selection as an intact quote.
    for (const auto &region : std::as_const(regions))
        if (!region.matched) return {};
    return text.trimmed();
}

QString extract(const QString &path, QJsonArray &result)
{
    QFile file(path);
    if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly))
        return "无法打开 PDF，请检查文件和读取权限。";
    const auto size = file.size();
    if (size > 512LL * 1024 * 1024) return "PDF 超过 512 MiB，请分卷后再提取。";
    if (!file.peek(1024).contains("%PDF-")) return "文件不是有效的 PDF。";
    const auto *data = file.map(0, size);
    if (!data) return "无法读取 PDF，请检查文件是否完整。";
    globalParams = std::make_unique<GlobalParams>();
    PDFDoc doc(new MemStream(reinterpret_cast<const char *>(data), 0, size, Object(objNull)));
    if (!doc.isOk()) {
        if (doc.getErrorCode() == errEncrypted) return "PDF 已加密，请选择可直接读取的副本。";
        return "PDF 损坏或格式不受支持。";
    }
    if (!doc.okToCopy()) return "PDF 限制复制，无法提取高亮。";
    const int pages = doc.getNumPages();
    if (pages < 1) return "PDF 没有可读取的页面。";
    if (pages > 100000) return "PDF 超过 100000 页，请分卷后再提取。";
    QJsonArray items;
    QStringList missed;
    qsizetype characters = 0;
    for (int number = 1; number <= pages; ++number) {
        if (number == 1 || number == pages || number % 10 == 0) {
            std::printf("%d/%d\n", number, pages);
            std::fflush(stdout);
        }
        auto *page = doc.getPage(number);
        if (!page) return QString("无法读取 PDF 第 %1 页。").arg(number);
        // Read the raw list so that a Highlight with missing/broken QuadPoints
        // also reaches the unreadable-page report.
        const auto annotations = page->getAnnotsObject();
        if (annotations.isNull()) continue;
        if (!annotations.isArray()) return QString("第 %1 页的批注列表损坏。").arg(number);
        QList<Glyph> glyphs;
        double matrix[6];
        bool loaded = false;
        bool incomplete = false;
        for (int i = 0; i < annotations.arrayGetLength(); ++i) {
            const auto annotation = annotations.arrayGet(i);
            if (!annotation.isDict() || !annotation.dictLookup("Subtype").isName("Highlight"))
                continue;
            if (!loaded) {
                // Undo the viewer rotation for both geometry and reading order.
                // Poppler can reverse short CJK lines on a 270 degree page.
                const int rotation = -page->getRotate();
                page->getDefaultCTM(matrix, 72, 72, rotation, false, true);
                glyphs = pageGlyphs(doc, number, rotation);
                loaded = true;
            }
            const auto text = selectedText(glyphs, regionsFor(annotation.dictLookup("QuadPoints"), matrix));
            if (text.isEmpty()) {
                incomplete = true;
                continue;
            }
            characters += text.size();
            if (characters > 8 * 1024 * 1024 || items.size() >= 100000)
                return "高亮总量过大，请分卷后再提取。";
            items.append(QJsonObject{{"page", number}, {"text", text}});
        }
        if (incomplete) missed.append(QString::number(number));
    }
    result = items;
    if (!missed.isEmpty())
        return QString("第 %1 页有高亮无法完整读取，已跳过对应批注。请检查文字层或高亮范围。")
            .arg(missed.join("、"));
    if (items.isEmpty())
        return "未找到 PDF 高亮批注。图片或已扁平化的色块无法识别，请使用保留高亮批注的原文件。";
    return {};
}
} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (app.arguments().size() != 2) return 1;
    QJsonArray items;
    const auto message = extract(app.arguments().at(1), items);
    const auto json = QJsonDocument(QJsonObject{{"items", items}, {"message", message}})
                          .toJson(QJsonDocument::Compact);
    return std::fwrite(json.constData(), 1, json.size(), stdout) == size_t(json.size()) ? 0 : 1;
}

#else

#include "pdfreader.h"

#include <QProcess>
#include <QTimer>

PdfReader::PdfReader(QObject *parent) : QObject(parent) {}

PdfReader::~PdfReader()
{
    stop();
}

void PdfReader::stop()
{
    if (!process_) return;
    auto *process = process_;
    process_ = nullptr;
    process->disconnect(this);
    if (process->state() != QProcess::NotRunning) {
        process->kill();
        process->waitForFinished(250);
    }
    process->deleteLater();
}

void PdfReader::cancel()
{
    if (!process_) return;
    stop();
    emit finished({}, "已取消提取 PDF 高亮。");
}

void PdfReader::start(const QString &path)
{
    stop();
    auto *process = process_ = new QProcess(this);
    auto *timer = new QTimer(process);
    timer->setSingleShot(true);
    timer->start(60000);
    connect(timer, &QTimer::timeout, this, [this, process] {
        if (process_ != process) return;
        stop();
        emit finished({}, "PDF 读取超时，请检查文件或分卷后重试。");
    });
    connect(process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        stop();
        emit finished({}, error == QProcess::FailedToStart
            ? "无法启动 PDF 读取程序，请检查 ExcerptPdfReader 及其依赖是否已安装。"
            : "PDF 读取程序异常退出，请检查文件是否损坏。");
    });
    connect(process, &QProcess::readyReadStandardOutput, this, [this, process, timer] {
        timer->start();
        QByteArray page;
        while (process->canReadLine()) page = process->readLine().trimmed();
        if (!page.isEmpty()) emit progress(QString("正在查找高亮，第 %1 页…").arg(QString::fromLatin1(page)));
    });
    connect(process, &QProcess::finished, this, [this, process](int code, QProcess::ExitStatus status) {
        const auto output = process->readAllStandardOutput();
        stop();
        const auto result = QJsonDocument::fromJson(output.mid(output.lastIndexOf('\n') + 1)).object();
        if (status != QProcess::NormalExit || code != 0 || !result["items"].isArray()) {
            emit finished({}, "无法读取 PDF 高亮，请检查文件和程序安装。");
            return;
        }
        QList<PdfHighlight> items;
        for (const QJsonValue item : result["items"].toArray())
            items.append({item["page"].toInt(), item["text"].toString()});
        emit finished(items, result["message"].toString());
    });
    process->setStandardErrorFile(QProcess::nullDevice());
    process->start(QCoreApplication::applicationDirPath() + "/ExcerptPdfReader",
                   {QFileInfo(path).absoluteFilePath()});
}

#endif
