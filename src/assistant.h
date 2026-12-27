#pragma once

#include "books.h"
#include "conversations.h"
#include "research.h"
#include <QTextCursor>
#include <array>
#include <functional>
class QPushButton;
class QLabel;
class BookReader;

class QComboBox;
class QPlainTextEdit;
class QVBoxLayout;

class Assistant : public QObject {
    Q_OBJECT
public:
    Assistant(ExcerptUi::WorkspaceWindow &host, Library &library,
              QVBoxLayout *layout, std::function<bool(QString)> capture);
    AiConfig config() const;
    void discuss(const Entry &entry);

signals:
    void configurationChanged();

private:
    enum Mode { Chat, Web, Local };
    void settings();
    void loadKey();
    void saveSettings(bool onlyThisSession);
    void showHistory();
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

    ExcerptUi::WorkspaceWindow &window;
    Library &library;
    Research *client;
    BookReader *reader;
    Conversations archive;
    Conversation conversation;
    ExcerptUi::DataBinding *fields;
    ExcerptUi::Presentation *connection;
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
    QPushButton *run, *explain, *clear, *browse;
    QLabel *keyStatus;
    QPushButton *saveConnection, *sessionOnly;
    int keyRevision = 0;
    bool keyEdited = false, loadingKey = false;
    QString question, evidence, pending;
    bool awaitingModel = false, explaining = false, batching = false;
};
