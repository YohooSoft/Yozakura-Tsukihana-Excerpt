#pragma once

#include "research.h"

struct GenerationInput {
    QString text;
    bool tags = false, translation = false, theme = false;
};

struct GenerationResult {
    QStringList tags;
    QString translation, theme;
};

class Generator : public QObject {
    Q_OBJECT

public:
    explicit Generator(QObject *parent = nullptr);
    void start(const AiConfig &config, const QList<GenerationInput> &items, const QString &targetLanguage);
    void cancel();
    bool busy() const { return client_ != nullptr; }

signals:
    void progress(int done, int total);
    void finished(const QList<GenerationResult> &results, const QString &error);

private:
    void nextGroup();
    void acceptGroup(const QString &text, const QString &error);
    void finish(const QString &error = {});

    Research *client_ = nullptr;
    AiConfig config_;
    QString language_;
    QList<GenerationInput> items_;
    QList<GenerationResult> results_;
    int groupSize_ = 0;
};
