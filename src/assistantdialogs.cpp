#include "assistant.h"
#include "credentials.h"
#include "pagewidgets.h"

#include <QComboBox>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QSettings>
#include <QSignalBlocker>
#include <QUrl>
#include <QVBoxLayout>

using namespace ExcerptUi;
using namespace PageWidgets;

namespace {
const QString openAiEndpoint = QStringLiteral("https://api.openai.com/v1");
const QString localEndpoint = QStringLiteral("http://localhost:11434/v1");

QString keyHelp()
{
    return Credentials::available()
        ? "密钥按模型地址存入系统密钥环。清空密钥并点「完成」可删除。"
        : "此版本缺少 QtKeychain，密钥只能在本次运行中使用。";
}
}

void Assistant::showHistory()
{
    if (input->isReadOnly()) return;
    Presentation sheet(Presentation::Kind::Sheet, &window);
    sheet.setWindowTitle("历史对话");
    sheet.setFixedSize(qBound(300,window.width()-32,600), qBound(350,window.height()-50,510));
    auto *layout = new QVBoxLayout(&sheet);
    layout->addWidget(label("历史对话", 14, true));
    auto *list = named(new QListWidget, "historyList");
    list->setAccessibleName("按最近更新排序");
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setTextElideMode(Qt::ElideRight);
    layout->addWidget(list, 2);
    auto *preview = named(new QPlainTextEdit, "historyPreview");
    preview->setReadOnly(true);
    preview->setAccessibleName("对话内容");
    layout->addWidget(preview, 3);
    auto *notice = named(label({}), "historyNotice");
    layout->addWidget(notice);
    auto *bar = new QHBoxLayout;
    auto *remove = button("删除", "deleteChat");
    Tahoe::setButtonStyle(*remove, Tahoe::Button::Plain);
    remove->setAutoDefault(false);
    auto *close = button("关闭", "closeHistory");
    auto *resume = button("继续对话", "resumeChat", true);
    resume->setDefault(true);
    bar->addWidget(remove);
    bar->addStretch();
    bar->addWidget(close);
    bar->addWidget(resume);
    layout->addLayout(bar);
    connect(close, &QPushButton::clicked, &sheet, &QDialog::reject);
    auto selected = [list] {
        return list->currentItem() ? list->currentItem()->data(Qt::UserRole).toString() : QString();
    };
    auto update = [&] {
        const auto id = selected();
        const auto chat = archive.read(id);
        preview->setPlainText(chat ? chat->transcript() : QString());
        remove->setEnabled(!id.isEmpty());
        resume->setEnabled(chat && chat->endpoint == config().endpoint);
        if (id.isEmpty()) notice->setText("暂无已保存的对话。");
        else if (!chat) notice->setText("无法读取这份本机记录，原文件已保留。");
        else if (!resume->isEnabled())
            notice->setText("仅供查看。继续前请切回原服务 " + chat->endpoint);
        else notice->setText("继续时使用当前模型。只有再次发送才会联网。");
    };
    for (const auto &id : archive.list()) {
        auto *entry = new QListWidgetItem(archive.caption(id), list);
        entry->setData(Qt::UserRole, id);
    }
    list->setCurrentRow(0);
    connect(list, &QListWidget::currentRowChanged, &sheet, update);
    connect(remove, &QPushButton::clicked, &sheet, [&] {
        const auto id = selected();
        if (id.isEmpty() || !Dialogs::confirm(&sheet, "删除这段对话？",
            "将永久删除本机记录。已经保存到摘录库的内容不受影响。", "删除", true)) return;
        if (!archive.remove(id)) {
            notice->setText("删除失败，请检查本机文件权限。");
            return;
        }
        if (conversation.id == id) reset();
        delete list->takeItem(list->currentRow());
        update();
    });
    connect(resume, &QPushButton::clicked, &sheet, [&] {
        const auto chat = archive.read(selected());
        if (!chat || chat->endpoint != config().endpoint) return update();
        if (!drafts[Chat].document()->isEmpty() && !Dialogs::confirm(&sheet, "带上当前草稿？",
                "输入框的内容将保留在选中的对话里，不会自动发送。", "继续")) return;
        reset();
        conversation = *chat;
        mode->setCurrentIndex(Chat);
        transcript->setPlainText(chat->transcript());
        transcript->moveCursor(QTextCursor::End);
        showResult();
        status->setText("已打开本机记录，可继续追问。");
        sheet.accept();
    });
    update();
    sheet.run();
}

void Assistant::settings()
{
    auto *footer = new QWidget;
    auto *foot = new QVBoxLayout(footer);
    foot->setContentsMargins(2,0,4,0);
    provider = label({});
    provider->setContentsMargins(12,0,0,0);
    auto *settingsButton = button("⚙  设置", "aiSettings");
    auto settingsFont = settingsButton->font();
    settingsFont.setPixelSize(14);
    settingsButton->setFont(settingsFont);
    Tahoe::setButtonStyle(*settingsButton,Tahoe::Button::Plain);
    foot->addWidget(provider);
    foot->addWidget(settingsButton,0,Qt::AlignLeft);
    window.setSidebarFooter(footer);
    connection = new Presentation(Presentation::Kind::Sheet, &window);
    connection->setWindowTitle("连接设置");
    auto *layout = new QVBoxLayout(connection);
    layout->addWidget(label("连接设置",14,true));
    auto *group = new SettingsGroup;
    auto *service = named(new QComboBox, "ai_service");
    service->setAccessibleName("服务预设");
    service->addItem("OpenAI", openAiEndpoint);
    service->addItem("本地模型", localEndpoint);
    service->addItem("自定义", QString());
    group->add("服务预设", service);
    QSettings settings;
    for (const auto &key : QStringList{"endpoint", "model", "key", "search"}) {
        const bool secret = key == "key";
        auto *edit = named(new QLineEdit, "ai_" + key);
        QString title;
        if (key == "endpoint") {
            title = "模型地址";
            edit->setPlaceholderText("OpenAI 兼容接口地址");
        } else if (key == "model") {
            title = "模型";
            edit->setPlaceholderText("服务中的模型名称");
        } else if (secret) {
            title = "API 密钥";
            edit->setEchoMode(QLineEdit::Password);
            edit->setPlaceholderText("云端必填，本地可留空");
            edit->setClearButtonEnabled(true);
        } else {
            title = "搜索地址";
            edit->setPlaceholderText("可选，SearXNG 地址");
        }
        edit->setAccessibleName(title);
        if (!secret) edit->setText(settings.value("assistant/" + key).toString());
        if (key == "endpoint") connect(edit, &QLineEdit::editingFinished, this, &Assistant::loadKey);
        fields->bind(key, *edit, "text");
        group->add(title, edit);
    }
    layout->addWidget(group);
    keyStatus = named(label(keyHelp()), "keyStatus");
    layout->addWidget(keyStatus);
    auto *bar = new QHBoxLayout;
    sessionOnly = button("仅本次使用", "sessionOnly");
    sessionOnly->hide();
    saveConnection = button("完成", "saveSettings", true);
    bar->addStretch();
    bar->addWidget(sessionOnly);
    bar->addWidget(saveConnection);
    layout->addLayout(bar);
    connect(saveConnection, &QPushButton::clicked, this, [this] { saveSettings(false); });
    connect(sessionOnly, &QPushButton::clicked, this, [this] { saveSettings(true); });
    auto open = [this,group,layout] {
        if (input->isReadOnly()) {
            window.setCurrentPage("assistant");
            status->setText("请先等待当前请求结束，或点击停止。");
            return;
        }
        connection->setFixedWidth(qBound(280,window.width()-30,460));
        const auto margins = layout->contentsMargins();
        const int available = connection->width() - margins.left() - margins.right();
        group->setMinimumHeight(group->heightForWidth(available));
        layout->invalidate();
        connection->setFixedHeight(layout->totalHeightForWidth(connection->width()));
        const auto before = config();
        const auto search = fields->value("search");
        const auto edited = keyEdited;
        loadKey();
        connection->run();
        if (connection->result() != QDialog::Accepted) {
            fields->setValue("endpoint", before.endpoint);
            fields->setValue("model", before.model);
            fields->setValue("search", search);
            fields->setValue("key", before.key);
            keyEdited = edited;
            loadKey();
        } else if (!conversation.turns.isEmpty() && conversation.endpoint != config().endpoint) {
            reset();
        }
        hint();
    };
    connect(modelButton,&QPushButton::clicked,this,open);
    connect(settingsButton,&QPushButton::clicked,this,open);
    // The endpoint is the source of truth. Opening the sheet, restoring a
    // cancelled edit or typing a custom address must not reapply defaults.
    auto update = [this, service] {
        const auto cfg = config();
        const auto &model = cfg.model;
        const auto host = QUrl(cfg.endpoint).host();
        const auto preset = service->findData(cfg.endpoint);
        const QSignalBlocker block(service);
        service->setCurrentIndex(preset < 0 ? service->findData(QString()) : preset);
        const auto title = model.isEmpty() ? "设置模型" : model;
        const int limit = window.isCompact() ? 72 : 169;
        modelButton->setText(modelButton->fontMetrics().elidedText(title, Qt::ElideRight,limit));
        modelButton->setMaximumWidth(modelButton->fontMetrics().horizontalAdvance(modelButton->text())+24);
        modelButton->setToolTip(title);
        const auto name = host.isEmpty() || preset < 0 ? host : service->currentText();
        auto caption = name;
        if (!name.isEmpty() && !model.isEmpty()) caption += " · ";
        caption += model;
        provider->setText(provider->fontMetrics().elidedText(caption,Qt::ElideRight,174));
        provider->setToolTip(host.isEmpty() || model.isEmpty() ? caption : host + " · " + model);
        provider->setVisible(!caption.isEmpty());
    };
    connect(&window,&WorkspaceWindow::compactChanged,this,update);
    connect(fields, &DataBinding::valueChanged, this, [this,update](const QString &key) {
        if (key == "endpoint" || key == "key") {
            ++keyRevision;
            loadingKey = false;
            saveConnection->setEnabled(true);
            sessionOnly->hide();
            keyStatus->setText(keyHelp());
            keyEdited = true;
        }
        if (key == "endpoint") {
            fields->setValue("key", QString());
            keyEdited = false;
            if (!connection->isVisible() && !conversation.turns.isEmpty() &&
                conversation.endpoint != config().endpoint) reset();
        }
        if (key == "endpoint" || key == "model") update();
        if (key == "endpoint" || key == "model" || key == "key") emit configurationChanged();
    });
    connect(service, &QComboBox::currentIndexChanged, this, [this, service] {
        const auto endpoint = service->currentData().toString();
        fields->setValue("endpoint", endpoint);
        fields->setValue("model", endpoint == openAiEndpoint ? QStringLiteral("gpt-5.4-mini") : QString());
        // A preset changes the address without the line edit losing focus.
        loadKey();
    });
    update();
    loadKey();
}

void Assistant::loadKey()
{
    const auto cfg = config();
    if (keyEdited || loadingKey || !cfg.key.isEmpty() || !Credentials::remembered(cfg.endpoint)) return;
    const auto revision = ++keyRevision;
    loadingKey = true;
    saveConnection->setEnabled(false);
    keyStatus->setText("正在读取系统密钥环…");
    Credentials::read(this, cfg.endpoint, [this,revision](const QString &key, const QString &error) {
        // A late reply must never replace a manual edit or follow an endpoint change.
        if (revision != keyRevision) return;
        loadingKey = false;
        saveConnection->setEnabled(true);
        if (!error.isEmpty()) {
            keyStatus->setText(error);
            return;
        }
        fields->setValue("key", key);
        keyEdited = false;
    });
}

void Assistant::saveSettings(bool onlyThisSession)
{
    const auto cfg = config();
    const auto search = fields->value("search").toString().trimmed();
    for (const auto &address : {cfg.endpoint, search}) {
        if (address.isEmpty()) continue;
        if (const auto error = Research::addressError(address); !error.isEmpty()) {
            keyStatus->setText(error);
            return;
        }
    }
    if (!cfg.key.isEmpty()) {
        if (const auto error = Research::validate(cfg); !error.isEmpty()) {
            keyStatus->setText(error);
            return;
        }
    }
    auto finish = [this,onlyThisSession](const QString &, const QString &error) {
        connection->setEnabled(true);
        if (!error.isEmpty()) {
            keyStatus->setText(error + " 本次使用不会更改已存密钥。");
            sessionOnly->show();
            return;
        }
        QSettings settings;
        for (const auto &field : {"endpoint", "model", "search"})
            settings.setValue(QString("assistant/") + field, fields->value(field).toString().trimmed());
        settings.sync();
        if (settings.status() != QSettings::NoError) {
            keyStatus->setText("连接设置未保存，请检查本机配置目录。");
            return;
        }
        keyEdited = onlyThisSession;
        keyStatus->setText(onlyThisSession ? "新密钥仅本次使用，系统密钥环未更改。" : keyHelp());
        sessionOnly->hide();
        connection->accept();
    };
    if (onlyThisSession || !keyEdited) return finish({}, {});
    connection->setEnabled(false);
    keyStatus->setText("正在更新系统密钥环…");
    Credentials::write(this, cfg.endpoint, cfg.key, finish);
}
