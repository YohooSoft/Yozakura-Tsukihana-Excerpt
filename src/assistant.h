#pragma once

#include "books.h"
#include "research.h"
#include <QJsonArray>
#include <QTextCursor>
#include <array>
#include <functional>
class QPushButton;
class QLabel;

class QComboBox;
class QPlainTextEdit;
class QVBoxLayout;

class Assistant : public QObject {
    Q_OBJECT
public:
    Assistant(tsukihana::windows::WorkspaceWindow &host, Library &library,
              QVBoxLayout *layout, std::function<bool(QString)> capture);
    AiConfig config() const;
    void discuss(const Entry &entry);

signals:
    void configurationChanged();

private:
    void settings();
    void welcome(QVBoxLayout *layout);
    void refreshBooks();
    void refreshTopic();
    void prepareBook(bool userRequested);
    void switchMode(int index);
    void sizeQuestion(bool expanded);
    bool unchangedBookDraft() const;
    void updateAction();
    void hint();
    void showResult();
    void reset();
    void send();
    void answer(const QString &text, const QString &error);
    void setBusy(bool busy);
    void chat(const QString &prompt);
    void searchLibrary(const QString &query);

    tsukihana::windows::WorkspaceWindow &window;
    Library &library;
    Research *client;
    tsukihana::windows::DataBinding *fields;
    tsukihana::windows::Presentation *connection;
    QWidget *intro, *tools;
    QLabel *bookTitle, *emptyBookHint, *provider;
    QPushButton *talk;
    QList<Book> books;
    QString preparedBook;
    std::array<QTextCursor, 3> drafts;
    QPushButton *modelButton, *plus;
    QComboBox *topic;
    QPlainTextEdit *transcript, *input;
    QComboBox *mode;
    QLabel *status;
    QPushButton *run, *explain, *clear;
    QJsonArray history;
    QString question, evidence, pending;
    bool awaitingModel = false, explaining = false;
};
