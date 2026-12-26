#pragma once

#include "annotations.h"
#include "pdfreader.h"

class QListWidget;
class QLineEdit;

class BatchPage : public QObject {
public:
    BatchPage(tsukihana::windows::WorkspaceWindow &host, Library &library, Assistant &assistant,
              QVBoxLayout *layout, std::function<QList<int>()> filtered, std::function<void()> updated);
    void openPdf(const QString &path);
    bool canDiscard() const;

private:
    void makeEditor(QVBoxLayout *layout);
    void display(int index);
    void updateTitle(int index);
    void load(QList<BatchChange> changes);
    void countSelection();
    QList<int> checked() const;
    void applyField();
    void save();
    void setBusy(bool busy);
    void generate(bool classify);
    void finishGeneration(const QList<GenerationResult> &results, const QString &error);

    tsukihana::windows::WorkspaceWindow &window;
    Library &library;
    Assistant &assistant;
    std::function<void()> updated;
    QList<BatchChange> rows;
    QListWidget *list;
    QWidget *panel, *toolbar, *space;
    QLabel *status, *selection;
    QComboBox *bulkField;
    QLineEdit *bulkValue;
    QPushButton *stop, *selectAll, *saveButton, *suggest;
    tsukihana::windows::DataBinding *fields;
    PdfReader *reader;
    QString file;
    AnnotationEditor *notes;
    Generator *generator;
    QList<int> targets;
    QString targetLanguage;
    bool classifying = false;
    bool busy = false, switching = false;
};
