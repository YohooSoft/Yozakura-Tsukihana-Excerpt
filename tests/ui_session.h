#pragma once

#include "pages.h"
#include <QComboBox>
#include <QDialog>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

#ifdef EXCERPT_USE_SDK
using ExcerptUi::FileDialog;
#else
#include <QFileDialog>
using FileDialog = QFileDialog;
#endif
using ExcerptUi::WorkspaceWindow;

namespace {
bool writeFile(const QString &path, const QByteArray &data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.flush();
}

struct Session {
    explicit Session(const QTemporaryDir &dir) : library(dir.filePath("zhailu.cau")) {}

    Library library;
    WorkspaceWindow window{"摘录"};

    void show()
    {
        buildPages(window, library);
        window.show();
    }

    QPlainTextEdit *body() { return window.findChild<QPlainTextEdit *>("text"); }
    QLineEdit *edit(const QString &name) { return window.findChild<QLineEdit *>(name); }
    QLabel *label(const QString &name) { return window.findChild<QLabel *>(name); }
    QPushButton *button(const QString &name) { return window.findChild<QPushButton *>(name); }
};

// Modal dialogs run their own event loop. Bound the wait even if the expected
// button disappears or a different dialog is shown.
template<class Action, class Respond>
bool answerSheets(WorkspaceWindow &window, Action action, Respond respond, int expected = 1)
{
    int answered = 0;
    bool failed = false;
    QTimer watchdog;
    QObject::connect(&watchdog, &QTimer::timeout, &window, [&] {
        failed = true;
        if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
            dialog->reject();
    });
    watchdog.start(4000);
    QPointer<QDialog> previous;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &window, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog || dialog == previous) return;
        auto *owner = dialog->parentWidget() ? dialog->parentWidget()->window() : nullptr;
        const bool nested = previous && owner == previous && previous->parentWidget() &&
                            previous->parentWidget()->window() == &window;
        previous = dialog;
        if (answered < expected && (owner == &window || nested) && respond(dialog)) {
            ++answered;
        } else {
            failed = true;
            dialog->reject();
        }
    });
    poll.start(10);
    action();
    return !failed && answered == expected;
}

enum class ShortText { NoPrompt, Cancel, Default, Sentence };

bool selectImport(WorkspaceWindow &window, QPushButton *button, const QString &path,
                  ShortText mode = ShortText::NoPrompt)
{
    return answerSheets(window, [&] { button->click(); }, [&](QDialog *dialog) {
        auto *picker = qobject_cast<FileDialog *>(dialog);
        if (!picker) {
            auto *choice = dialog->findChild<QComboBox *>();
            auto *action = dialog->findChild<QPushButton *>(
                mode == ShortText::Cancel ? "cancelImport" : "confirmImport");
            if (!choice || !action || choice->currentText() != "词语") return false;
            if (mode == ShortText::Sentence) choice->setCurrentText("句子");
            action->click();
            return true;
        }
        if (path.isEmpty()) {
            picker->reject();
            return true;
        }
#ifdef EXCERPT_USE_SDK
        auto *files = picker->findChild<QListView *>("fileEntries");
        const QFileInfo info(path);
        if (!files || !picker->setDirectory(info.absolutePath())) return false;
        auto *model = files->model();
        QModelIndex item;
        if (!QTest::qWaitFor([&] {
            for (int i = 0; i < model->rowCount(); ++i) {
                const auto index = model->index(i, 0);
                if (index.data().toString() == info.fileName()) {
                    item = index;
                    return true;
                }
            }
            return false;
        }, 2000)) return false;
        files->setCurrentIndex(item);
        picker->accept();
#else
        if (picker->acceptMode() != QFileDialog::AcceptOpen) return false;
        // Qt keeps an actively edited file name when selectFile() is called.
        picker->setFocus();
        picker->selectFile(path);
        if (picker->selectedFiles().value(0) != path) return false;
        dialog->accept();
#endif
        return true;
    }, mode == ShortText::NoPrompt ? 1 : 2);
}

bool decide(Session &session, const QString &action, bool accept = true)
{
    return answerSheets(session.window, [&] { session.button(action)->click(); }, [accept](QDialog *sheet) {
        auto *button = sheet->findChild<QPushButton *>(accept ? "dialogAccept" : "dialogCancel");
        if (!button) return false;
        button->click();
        return true;
    });
}
} // namespace
