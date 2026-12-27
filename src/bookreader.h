#pragma once

#include "research.h"

class BookReader : public QObject {
    Q_OBJECT

public:
    explicit BookReader(QObject *parent = nullptr);
    static QStringList split(const QString &prompt);
    static int requestCount(int parts);
    void start(const AiConfig &config, const QStringList &parts, const QJsonArray &history);
    void cancel();

signals:
    void progress(int current, int total);
    void finished(const QString &text, const QString &error);

private:
    void nextRequest();
    void accept(const QString &text, const QString &error);
    void finish(const QString &text, const QString &error);

    Research *client_ = nullptr;
    AiConfig config_;
    QJsonArray history_;
    QString question_;
    QStringList inputs_, notes_;
    int position_ = 0, current_ = 0, total_ = 0;
    bool reading_ = false;
};
