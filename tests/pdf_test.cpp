#include "sample_pdf.h"
#include "pdfreader.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

namespace {

bool writeFile(const QString &path, const QByteArray &data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.flush();
}

} // namespace

class PdfTest : public QObject {
    Q_OBJECT

private slots:
    void rotatedChinese()
    {
        // Two lines of Chinese text, with only the middle two characters
        // highlighted on each line. Page rotation must not reorder them.
        QList<QByteArray> objects {
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Count 4 /Kids [7 0 R 8 0 R 9 0 R 10 0 R] >>",
            "<< /Type /Font /Subtype /Type0 /BaseFont /STSong-Light "
            "/Encoding /UniGB-UCS2-H /DescendantFonts [4 0 R] >>",
            "<< /Type /Font /Subtype /CIDFontType0 /BaseFont /STSong-Light "
            "/CIDSystemInfo << /Registry (Adobe) /Ordering (GB1) /Supplement 4 >> /DW 1000 >>",
            stream("BT /F1 20 Tf 50 200 Td <524D5C716C34540E> Tj 0 -40 Td <524D82B16708540E> Tj ET"),
            "<< /Type /Annot /Subtype /Highlight /Rect [20 120 170 230] "
            "/QuadPoints [70 220 110 220 70 195 110 195 70 180 110 180 70 155 110 155] >>"
        };
        for (int angle : {0,90,180,270}) {
            objects.append("<< /Type /Page /Rotate " + QByteArray::number(angle) +
                           " /MediaBox [0 0 400 300] /CropBox [5 10 380 280] /Parent 2 0 R "
                           "/Resources << /Font << /F1 3 0 R >> >> /Contents 5 0 R /Annots [6 0 R] >>");
        }
        QTemporaryDir dir;
        const auto path = dir.filePath("旋转.pdf");
        QVERIFY(writeFile(path, pdfDocument(objects)));
        PdfReader reader;
        QSignalSpy done(&reader, &PdfReader::finished);
        reader.start(path);
        QVERIFY(done.wait(5000));
        QCOMPARE(done.first().at(1).toString(), "");
        const auto result = done.first().at(0).value<QList<PdfHighlight>>();
        QCOMPARE(result.size(), 4);
        for (int i = 0; i < 4; ++i) {
            QCOMPARE(result.at(i).page, i + 1);
            QCOMPARE(result.at(i).text, "山水\n花月");
        }
    }

    void highlights_data()
    {
        QTest::addColumn<bool>("unreadable");
        QTest::newRow("intact") << false;
        QTest::newRow("partial") << true;
    }

    void highlights()
    {
        QFETCH(bool, unreadable);
        QTemporaryDir dir;
        const auto path = dir.filePath("摘录 文档.pdf");
        QVERIFY(writeFile(path, sample(true, unreadable)));
        PdfReader reader;
        QSignalSpy done(&reader, &PdfReader::finished);
        QSignalSpy progress(&reader, &PdfReader::progress);
        reader.start(path);
        QVERIFY(done.wait(5000));
        QCOMPARE(done.size(), 1);
        QVERIFY(!progress.isEmpty());
        const auto message = done.first().at(1).toString();
        const auto results = done.first().at(0).value<QList<PdfHighlight>>();
        QVERIFY2(results.size() == 3, qPrintable(message));
        QCOMPARE(results.at(0).page, 1);
        QCOMPARE(results.at(0).text, "Alpha beta\ndelta");
        QCOMPARE(results.at(1).page, 1);
        QCOMPARE(results.at(1).text, "lph");
        QCOMPARE(results.at(2).page, 3);
        QCOMPARE(results.at(2).text, "gamma");
        if (unreadable) QVERIFY(message.contains("第 2、3 页"));
        else QVERIFY(message.isEmpty());
    }

    void errors()
    {
        QTemporaryDir dir;
        PdfReader reader;
        QSignalSpy done(&reader, &PdfReader::finished);
        const auto path = dir.filePath("empty.pdf");
        for (const auto &data : {QByteArray(), QByteArray("%PDF-1.7\ntruncated"), sample(false)}) {
            QVERIFY(writeFile(path, data));
            reader.start(path);
            QVERIFY(done.wait(5000));
            QCOMPARE(done.size(), 1);
            QVERIFY(done.first().at(0).value<QList<PdfHighlight>>().isEmpty());
            const auto message = done.takeFirst().at(1).toString();
            QVERIFY(!message.isEmpty());
            if (data == sample(false)) QVERIFY(message.contains("扁平化"));
        }
    }

    void missingFile()
    {
        QTemporaryDir dir;
        PdfReader reader;
        QSignalSpy done(&reader, &PdfReader::finished);
        reader.start(dir.filePath("gone.pdf"));
        QVERIFY(done.wait(5000));
        QCOMPARE(done.size(), 1);
        QVERIFY(done.first().at(0).value<QList<PdfHighlight>>().isEmpty());
        QVERIFY(done.first().at(1).toString().contains("无法打开"));
    }

    void cancelAndRestart()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath("restart.pdf");
        QVERIFY(writeFile(path, sample()));
        PdfReader reader;
        QSignalSpy done(&reader, &PdfReader::finished);
        reader.start(path);
        reader.cancel();
        reader.cancel();
        QCOMPARE(done.size(), 1);
        QVERIFY(done.takeFirst().at(1).toString().contains("取消"));
        reader.start(path + ".missing");
        reader.start(path);
        QVERIFY(done.wait(5000));
        QCOMPARE(done.size(), 1);
        QCOMPARE(done.first().at(0).value<QList<PdfHighlight>>().size(), 3);
    }
};

QTEST_GUILESS_MAIN(PdfTest)
#include "pdf_test.moc"
