#pragma once
#include <QByteArray>
#include <QList>

namespace {
QByteArray stream(const QByteArray &data)
{
    return "<< /Length " + QByteArray::number(data.size()) + " >>\nstream\n" + data + "\nendstream";
}

QByteArray pdfDocument(const QList<QByteArray> &objects)
{
    QByteArray data("%PDF-1.6\n");
    const auto count = QByteArray::number(objects.size() + 1);
    QByteArray xref = "xref\n0 " + count + "\n0000000000 65535 f \n";
    for (int i = 0; i < objects.size(); ++i) {
        xref += QByteArray::number(data.size()).rightJustified(10, '0') + " 00000 n \n";
        data += QByteArray::number(i + 1) + " 0 obj\n" + objects.at(i) + "\nendobj\n";
    }
    return data + xref + "trailer\n<< /Size " + count + " /Root 1 0 R >>\nstartxref\n"
           + QByteArray::number(data.size()) + "\n%%EOF\n";
}

// A real three-page PDF with fixed-width glyphs (6 points each). The loose
// /Rect includes unmarked text. Only /QuadPoints describe the actual selection.
QByteArray sample(bool marked = true, bool unreadable = false)
{
    const QByteArray page("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 300 300] "
                          "/Resources << /Font << /F 3 0 R >> >> ");
    const QByteArray first = marked ? "/Annots [8 0 R 9 0 R 10 0 R 11 0 R] " : "/Annots [9 0 R 10 0 R] ";
    const QByteArray middle = unreadable ? "/Annots [12 0 R 13 0 R] " : "";
    const QByteArray last = unreadable ? "/Annots [14 0 R 16 0 R] "
                            : marked ? "/Annots [14 0 R] " : "";
    const QByteArray highlight("<< /Type /Annot /Subtype /Highlight /Rect [10 50 270 250] "
                               "/Contents (Never extract a comment) ");
    const QList<QByteArray> objects = {
        "<< /Type /Catalog /Pages 2 0 R >>",
        "<< /Type /Pages /Count 3 /Kids [4 0 R 5 0 R 6 0 R] >>",
        "<< /Type /Font /Subtype /Type1 /BaseFont /Courier >>",
        page + "/Contents 7 0 R " + first + ">>",
        page + "/Contents 15 0 R " + middle + ">>",
        page + "/Contents 7 0 R /Rotate 90 /CropBox [10 20 280 270] " + last + ">>",
        stream("BT /F 10 Tf 20 200 Td (LEFT:Alpha beta:RIGHT) Tj "
               "0 -20 Td (LEFT:delta:RIGHT) Tj 0 -20 Td (source:gamma) Tj ET"),
        highlight + "/QuadPoints [50 210 110 210 50 197 110 197 "
                    "50 190 80 190 50 177 80 177] >>",
        "<< /Type /Annot /Subtype /Underline /Rect [20 197 44 210] "
        "/QuadPoints [20 210 44 210 20 197 44 197] >>",
        "<< /Type /Annot /Subtype /Text /Rect [20 197 44 210] /Contents (A note) >>",
        highlight + "/QuadPoints [56 197 74 197 74 210 56 210] >>",
        highlight + "/QuadPoints [50 210 110 210 50 197 110 197] >>",
        highlight + ">>",
        highlight + "/QuadPoints [62 170 92 170 62 157 92 157] >>",
        stream("1 1 0 rg 50 197 60 13 re f"),
        highlight + "/QuadPoints [62 170 92 170 62 157 92 157 "
                    "20 120 80 120 20 107 80 107] >>"
    };
    return pdfDocument(objects);
}

}
