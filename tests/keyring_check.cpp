// Run with tools/test-keyring.sh in a disposable Linux desktop session.
#include "ui_session.h"
#include "credentials.h"
#include <QSettings>

int main(int argc, char **argv)
{
    if (argc != 2 || qEnvironmentVariable("EXCERPT_TEST_BUS") != "isolated" ||
        !QFileInfo::exists(QDir::home().filePath(".excerpt-test-profile"))) return 2;
    QApplication app(argc, argv);
    app.setOrganizationName("org.yohoosoft.test");
    app.setApplicationName("ExcerptKeyringCheck");
    const auto step = app.arguments().last();
    const auto endpoint = "https://model.invalid/" + qEnvironmentVariable("EXCERPT_TEST_SCOPE");
    const auto sample = QStringLiteral("disposable-test-key");
    const auto other = endpoint + "/other";
    const auto second = QStringLiteral("another-disposable-sample");
    QTemporaryDir dir;
    Session s(dir);
    if (!dir.isValid() || !s.library.load().isEmpty()) return 2;
    s.show();
    auto *address = s.edit("ai_endpoint");
    auto *key = s.edit("ai_key");
    if (!Credentials::available() || key->echoMode() != QLineEdit::Password) return 3;
    auto ready = [&] { return key->text() == sample; };
    auto switchTo = [&](const QString &url, const QString &expected, const QString &replacement) {
        return answerSheets(s.window, [&] { s.button("aiSettings")->click(); }, [&](QDialog *) {
            address->setText(url);
            address->editingFinished();
            if (!QTest::qWaitFor([&] { return s.button("saveSettings")->isEnabled(); }, 3000) ||
                key->text() != expected) return false;
            key->setText(replacement);
            s.button("saveSettings")->click();
            return true;
        });
    };
    if (step == "set" || step == "unavailable") {
        if (!key->text().isEmpty()) return 4;
        if (!answerSheets(s.window, [&] { s.button("aiSettings")->click(); }, [&](QDialog *sheet) {
            address->setText(endpoint);
            s.edit("ai_model")->setText("test-model");
            key->setText(sample);
            s.button("saveSettings")->click();
            if (step == "unavailable") {
                if (!QTest::qWaitFor([&] { return s.button("sessionOnly")->isVisible(); }, 3000))
                    return false;
                if (!sheet->isVisible() || !s.label("keyStatus")->text().contains("未能保存")) return false;
                s.button("sessionOnly")->click();
            }
            return true;
        })) return 5;
        if (!ready() || Credentials::remembered(endpoint) != (step == "set")) return 6;
    } else if (step == "missing") {
        if (address->text() != endpoint || Credentials::remembered(endpoint) || !key->text().isEmpty())
            return 7;
    } else if (step == "race") {
        address->setText(endpoint + "/changed");
        QTest::qWait(200);
        if (!key->text().isEmpty()) return 8;
    } else if (step == "set-second") {
        if (!QTest::qWaitFor(ready, 3000) || !switchTo(other, {}, second)) return 15;
        if (!Credentials::remembered(other) || !Credentials::remembered(endpoint)) return 16;
    } else if (step == "switch-back") {
        if (address->text() != other || !QTest::qWaitFor([&] { return key->text() == second; }, 3000))
            return 17;
        if (!switchTo(endpoint, sample, sample)) return 18;
    } else if (step == "remove-second") {
        if (!key->text().isEmpty() || !switchTo(other, second, {}) || Credentials::remembered(other))
            return 19;
    } else if (step == "presets") {
        auto *preset = s.window.findChild<QComboBox *>("ai_service");
        if (!preset) return 20;
        auto select = [&](const QString &name, const QString &expected, const QString &replacement) {
            return answerSheets(s.window, [&] { s.button("modelButton")->click(); }, [&](QDialog *) {
                preset->setCurrentText(name);
                // Choosing a preset does not emit editingFinished on the address field.
                if (!QTest::qWaitFor([&] { return s.button("saveSettings")->isEnabled(); }, 3000)
                    || key->text() != expected) return false;
                s.edit("ai_model")->setText("test-model");
                key->setText(replacement);
                s.button("saveSettings")->click();
                return true;
            });
        };
        if (!select("OpenAI", {}, sample) || !Credentials::remembered(address->text())) return 21;
        if (!select("本地模型", {}, {}) || Credentials::remembered(address->text())) return 22;
        if (!select("OpenAI", sample, {}) || Credentials::remembered(address->text())) return 23;
    } else {
        if (address->text() != endpoint || !QTest::qWaitFor(ready, 3000)) return 9;
        if (step == "remove") {
            const auto flags = QSettings().allKeys().filter("assistant/keys/");
            if (flags.size() != 2) return 13;
            if (!answerSheets(s.window, [&] { s.button("modelButton")->click(); }, [&](QDialog *) {
                key->clear();
                s.button("saveSettings")->click();
                return true;
            }) || Credentials::remembered(endpoint)) return 10;
            // Simulate stale local settings. A fresh vault lookup must find no item.
            for (const auto &flag : flags)
                if (!QSettings().contains(flag)) QSettings().setValue(flag, true);
            bool checked = false;
            Credentials::read(&app, endpoint, [&](const QString &value, const QString &) {
                checked = value.isEmpty() && !Credentials::remembered(endpoint);
            });
            if (!QTest::qWaitFor([&] { return checked; }, 3000)) return 14;
        } else if (step == "read") {
            address->setText(endpoint + "/different");
            if (!key->text().isEmpty()) return 11;
        } else return 2;
    }
    QSettings settings;
    settings.sync();
    for (const auto &name : settings.allKeys())
        if (settings.value(name).toString().contains(sample) ||
            settings.value(name).toString().contains(second)) return 12;
    qInfo().noquote() << "keyring" << step << "ok";
    return 0;
}
