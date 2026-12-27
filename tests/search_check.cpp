// Opt-in end-to-end check. Never read a user's settings, library or model credentials.
#include "ui_session.h"
#include <QSettings>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QTemporaryDir temporary;
    if (!temporary.isValid()) return 2;
    app.setOrganizationName("org.yohoosoft.test");
    app.setApplicationName("ExcerptSearchCheck");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temporary.path());
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, temporary.path());
    Session session(temporary);
    if (!session.library.load().isEmpty()) return 2;
    session.show();
    session.window.setCurrentPage("assistant");
    auto *mode = session.window.findChild<QComboBox *>("aiMode");
    auto *input = session.window.findChild<QPlainTextEdit *>("question");
    mode->setCurrentIndex(mode->findText("联网查资料"));
    if (mode->currentIndex() != 1 || !session.edit("ai_search")->text().isEmpty() ||
        !session.edit("ai_endpoint")->text().isEmpty()) return 2;
    input->setPlainText("Unicode");
    session.button("send")->click();
    if (!QTest::qWaitFor([&] { return !input->isReadOnly(); }, 26000)) return 3;
    const auto result = session.window.findChild<QPlainTextEdit *>("conversation")->toPlainText();
    const auto wiki = result.count("（中文维基百科）");
    const auto crossref = result.count("（Crossref）");
    qInfo() << "Unicode | Wikipedia" << wiki << "| Crossref" << crossref;
    if (!wiki || !crossref || !result.contains("https://zh.wikipedia.org/?curid=") ||
        !result.contains("https://doi.org/") || !session.button("explain")->isVisible()) {
        qWarning().noquote() << session.label("aiStatus")->text();
        return 1;
    }
    return 0;
}
