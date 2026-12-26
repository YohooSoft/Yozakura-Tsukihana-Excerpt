#pragma once

#include <QList>
#include <QObject>
#include <QString>

class QProcess;

struct PdfHighlight {
    int page; // 1-based physical page number.
    QString text;
};
Q_DECLARE_METATYPE(PdfHighlight)

class PdfReader : public QObject {
    Q_OBJECT

public:
    explicit PdfReader(QObject *parent = nullptr);
    ~PdfReader() override;
    void start(const QString &path);
    void cancel();

signals:
    void progress(const QString &message);
    // A nonempty list may carry a warning about unreadable highlights.
    void finished(const QList<PdfHighlight> &highlights, const QString &message);

private:
    void stop();
    QProcess *process_ = nullptr;
};
