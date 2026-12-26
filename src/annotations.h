#pragma once

#include "assistant.h"
#include "generator.h"
#include <optional>

class QCheckBox;
class QLineEdit;

struct GenerationOptions {
    bool tags = true;
    bool translation = true;
    bool replace = false;
    QString language;

    GenerationInput input(const Entry &entry) const;
};

// A sheet is also the consent boundary for the destination and text scope.
std::optional<GenerationOptions> askGeneration(QWidget &window, const AiConfig &config,
                                              int count, bool automatic = false);

class AnnotationEditor : public QWidget {
public:
    AnnotationEditor(tsukihana::windows::DataBinding &binding, bool batch);
    void display(const Entry &entry);
    void read(Entry &entry) const;
    void reset();
    void expand();
    void setRunning(bool running);
    QPushButton *generate;
    QCheckBox *automatic = nullptr;

private:
    tsukihana::windows::DataBinding &fields;
    tsukihana::windows::Disclosure *toggle;
    QLabel *caption;
};

// Watches only the unsaved capture draft. Batch generation has its own lifecycle.
class CaptureGeneration : public QObject {
public:
    CaptureGeneration(tsukihana::windows::WorkspaceWindow &host, Assistant &assistant,
                      tsukihana::windows::DataBinding &draft, AnnotationEditor &editor, QLabel &status);
    bool readyToSave();

private:
    void modeChanged(bool enabled);
    void manual();
    void queue();
    void run(const GenerationOptions &options);
    void apply(const QList<GenerationResult> &results, const QString &error);
    bool configured() const;
    void cancel();

    tsukihana::windows::WorkspaceWindow &window;
    Assistant &assistant;
    tsukihana::windows::DataBinding &draft;
    AnnotationEditor &editor;
    QLabel &status;
    Generator generator;
    QTimer delay;
    GenerationOptions automaticOptions;
    QString activeLanguage;
    bool applying = false, pending = false, automaticRun = false;
    bool autoTags = false, autoTranslation = false;
    bool tagsEdited = false, translationEdited = false;
};
