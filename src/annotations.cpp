#include "annotations.h"
#include "pagewidgets.h"
#include <QCheckBox>
#include <QComboBox>
#include <QPlainTextEdit>
#include <QSettings>
#include <QVBoxLayout>
#include <limits>

using namespace PageWidgets;
using namespace tsukihana::windows;

GenerationInput GenerationOptions::input(const Entry &entry) const
{
    return {entry.text, tags && (replace || entry.tags.isEmpty()),
            translation && (replace || entry.translation.trimmed().isEmpty())};
}

std::optional<GenerationOptions> askGeneration(QWidget &window, const AiConfig &config,
                                              int count, bool automatic)
{
    Presentation sheet(Presentation::Kind::Sheet, &window);
    const QString title = automatic ? "录入时自动生成" : "生成标签与译文";
    sheet.setWindowTitle(title);
    auto *layout = new QVBoxLayout(&sheet);
    layout->addWidget(label(title, 14, true));
    const auto scope = automatic
        ? QString("本次运行中，在添加页停止输入 1.5 秒后自动发送正文。只补空白，切换模型会关闭自动生成。")
        : QString("最多发送 %1 条正文，结果可修改，保存后才会写入摘录库。").arg(count);
    layout->addWidget(label(scope));
    layout->addWidget(label("接收服务  " + config.endpoint + "\n模型  " + config.model));
    auto *tags = named(new QCheckBox("标签"), "generateTags");
    auto *translate = named(new QCheckBox("译文"), "generateTranslation");
    tags->setChecked(true);
    translate->setChecked(true);
    auto *choices = new QHBoxLayout;
    choices->addWidget(tags);
    choices->addWidget(translate);
    choices->addStretch();
    layout->addLayout(choices);

    auto *language = named(new QComboBox, "targetLanguage");
    language->setEditable(true);
    language->setInsertPolicy(QComboBox::NoInsert);
    language->setAccessibleName("译成");
    language->addItems({"简体中文", "繁体中文", "英语", "日语", "韩语", "法语", "德语", "西班牙语"});
    language->lineEdit()->setMaxLength(40);
    language->setCurrentText(QSettings().value("assistant/translationLanguage","简体中文").toString());
    auto *line = new QHBoxLayout;
    auto *target = new QLabel("译成");
    target->setBuddy(language);
    line->addWidget(target);
    line->addWidget(language,1);
    layout->addLayout(line);
    auto *replace = named(new QCheckBox("替换已填写的所选内容"),"replaceGenerated");
    layout->addWidget(replace);
    replace->setVisible(!automatic);

    auto *actions = new QHBoxLayout;
    auto *accept = button(automatic ? "开启" : "生成", "dialogAccept", true);
    auto *back = button("取消", "dialogCancel");
    actions->addStretch();
    actions->addWidget(back);
    actions->addWidget(accept);
    layout->addLayout(actions);
    auto update = [=] {
        const bool translating = translate->isChecked();
        const auto value = language->currentText().trimmed();
        language->setEnabled(translating);
        target->setEnabled(translating);
        const bool valid = !value.isEmpty() && !value.contains('|') && !value.contains('\r') && !value.contains('\n');
        accept->setEnabled((tags->isChecked() || translating) && (!translating || valid));
    };
    QObject::connect(tags, &QCheckBox::toggled, &sheet, update);
    QObject::connect(translate, &QCheckBox::toggled, &sheet, update);
    QObject::connect(language, &QComboBox::currentTextChanged, &sheet, update);
    QObject::connect(back, &QPushButton::clicked, &sheet, &QDialog::reject);
    QObject::connect(accept, &QPushButton::clicked, &sheet, &QDialog::accept);
    update();
    sheet.setFixedWidth(qBound(280,window.width()-30,440));
    sheet.setFixedHeight(layout->totalHeightForWidth(sheet.width()));
    if (sheet.run() != QDialog::Accepted || !accept->isEnabled()) return std::nullopt;
    const auto value = language->currentText().trimmed();
    if (translate->isChecked()) QSettings().setValue("assistant/translationLanguage", value);
    return GenerationOptions{tags->isChecked(), translate->isChecked(),
                             !automatic && replace->isChecked(), value};
}

AnnotationEditor::AnnotationEditor(DataBinding &binding, bool batch) : fields(binding)
{
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(0,0,0,0);
    const auto m = Tahoe::layoutMetrics(*this);
    box->setSpacing(m.controlGap);
    auto *bar = new QHBoxLayout;
    toggle = named(new Disclosure("标签与译文"), batch ? "batchNotes" : "notes");
    bar->addWidget(toggle);
    bar->addStretch();
    if (!batch) {
        automatic = named(new QCheckBox("自动"), "autoGenerate");
        automatic->setAccessibleName("录入时自动生成");
        automatic->setToolTip("在当前会话中自动生成标签或译文");
        bar->addWidget(automatic);
    }
    generate = button(batch ? "AI 批量生成" : "AI 生成", batch ? "batchGenerate" : "generate");
    generate->setToolTip(batch ? "为勾选项生成标签或译文" : "用 AI 生成标签或译文");
    bar->addWidget(generate);
    box->addLayout(bar);

    auto *panel = new QWidget;
    auto *content = new QVBoxLayout(panel);
    content->setContentsMargins(0,0,0,0);
    content->setSpacing(m.labelGap);
    auto *tags = named(new QLineEdit, batch ? "batchTags" : "tags");
    tags->setAccessibleName("标签");
    tags->setPlaceholderText("标签，用逗号分隔");
    tags->setMaxLength(std::numeric_limits<int>::max());
    fields.bind("tags", *tags, "text");
    content->addWidget(tags);
    caption = named(label("译文"),batch ? "batchTranslationLabel" : "translationLabel");
    content->addWidget(caption);
    auto *translation = named(new QPlainTextEdit, batch ? "batchTranslation" : "translation");
    translation->setTabChangesFocus(true);
    translation->setAccessibleName("译文");
    translation->setPlaceholderText("输入译文或用 AI 生成，可换行");
    translation->setFixedHeight(translation->fontMetrics().lineSpacing()*3 + 16);
    caption->setBuddy(translation);
    content->addWidget(translation);
    fields.bind("translation",*translation,"plainText");
    fields.setValue("translationLanguage",QString());
    connect(&fields,&DataBinding::valueChanged,this,[this](const QString &key, const QVariant &value) {
        if (key == "translationLanguage")
            caption->setText(value.toString().isEmpty() ? "译文" : "译文 · " + value.toString());
        if (key == "translation" && value.toString().trimmed().isEmpty())
            fields.setValue("translationLanguage",QString());
    });
    toggle->setContent(panel);
    box->addWidget(panel);
}

void AnnotationEditor::display(const Entry &entry)
{
    fields.setValue("tags",entry.tags.join("，"));
    fields.setValue("translation",entry.translation);
    fields.setValue("translationLanguage",entry.translationLanguage);
}

void AnnotationEditor::read(Entry &entry) const
{
    entry.tags = parseTags(fields.value("tags").toString());
    entry.translation = fields.value("translation").toString();
    entry.translationLanguage = entry.translation.trimmed().isEmpty()
        ? QString() : fields.value("translationLanguage").toString();
}

void AnnotationEditor::reset()
{
    display({});
    toggle->setChecked(false);
}

void AnnotationEditor::expand()
{
    toggle->setChecked(true);
}

void AnnotationEditor::setRunning(bool running)
{
    generate->setText(running ? "停止" : "AI 生成");
}

CaptureGeneration::CaptureGeneration(WorkspaceWindow &host, Assistant &ai, DataBinding &data,
                                     AnnotationEditor &view, QLabel &message)
    : QObject(&host), window(host), assistant(ai), draft(data), editor(view), status(message)
{
    delay.setSingleShot(true);
    delay.setInterval(1500);
    connect(editor.automatic,&QCheckBox::toggled,this,&CaptureGeneration::modeChanged);
    connect(editor.generate,&QPushButton::clicked,this,&CaptureGeneration::manual);
    connect(&generator,&Generator::finished,this,&CaptureGeneration::apply);
    connect(&delay,&QTimer::timeout,this,[this] { run(automaticOptions); });
    connect(&assistant,&Assistant::configurationChanged,this,[this] {
        cancel();
        editor.automatic->setChecked(false);
    });
    connect(&window,&WorkspaceWindow::currentPageChanged,this,[this](const QString &id) {
        if (id != "capture") delay.stop();
        else if (pending) queue();
    });
    connect(&draft,&DataBinding::valueChanged,this,[this](const QString &key) {
        if (applying) return;
        if (key == "tags") {
            autoTags = false;
            tagsEdited = true;
        } else if (key == "translation") {
            autoTranslation = false;
            translationEdited = true;
        } else if (key == "text") {
            cancel();
            // Manual edits and one-off generations never belong to the automatic refresh.
            if (autoTags) draft.setValue("tags",QString());
            if (autoTranslation) draft.setValue("translation",QString());
            queue();
        }
    });
}

bool CaptureGeneration::configured() const
{
    const auto error = Research::validate(assistant.config());
    if (error.isEmpty()) return true;
    status.setText("请先在设置中配置模型。" + error);
    return false;
}

void CaptureGeneration::modeChanged(bool enabled)
{
    cancel();
    autoTags = autoTranslation = false;
    if (!enabled) return status.setText("已关闭自动生成。");
    if (configured()) {
        const auto options = askGeneration(window,assistant.config(),1,true);
        if (options) {
            automaticOptions = *options;
            status.setText("已开启自动生成，仅本次运行有效。");
            queue();
            return;
        }
    }
    QSignalBlocker block(editor.automatic);
    editor.automatic->setChecked(false);
}

void CaptureGeneration::manual()
{
    if (generator.busy()) return cancel();
    delay.stop();
    pending = false;
    if (draft.value("text").toString().trimmed().isEmpty())
        return status.setText("请先填写正文。");
    if (!configured()) return;
    const auto options = askGeneration(window,assistant.config(),1);
    if (options) run(*options);
}

void CaptureGeneration::queue()
{
    pending = editor.automatic->isChecked() &&
        !draft.value("text").toString().trimmed().isEmpty() && draft.error("text").isEmpty();
    if (pending && window.currentPageId() == "capture") delay.start();
}

void CaptureGeneration::run(const GenerationOptions &options)
{
    delay.stop();
    const bool automatic = pending;
    pending = false;
    Entry entry;
    entry.text = draft.value("text").toString();
    editor.read(entry);
    const auto item = options.input(entry);
    if (!item.tags && !item.translation) {
        if (!automatic) {
            editor.expand();
            status.setText("所选内容已填写。需要重新生成时可选择替换。");
        }
        return;
    }
    if (!draft.error("text").isEmpty()) return status.setText(draft.error("text"));
    if (!configured() || generator.busy()) return;
    tagsEdited = translationEdited = false;
    activeLanguage = options.language;
    automaticRun = automatic;
    editor.setRunning(true);
    status.setText("正在生成…");
    generator.start(assistant.config(),{item},activeLanguage);
}

void CaptureGeneration::apply(const QList<GenerationResult> &results, const QString &error)
{
    editor.setRunning(false);
    if (!error.isEmpty()) return status.setText(error);
    if (results.size() != 1) return status.setText("模型返回的条数有误。");
    const auto &result = results.first();
    applying = true;
    if (!tagsEdited && !result.tags.isEmpty()) {
        draft.setValue("tags",result.tags.join("，"));
        autoTags = automaticRun;
    }
    if (!translationEdited && !result.translation.isEmpty()) {
        draft.setValue("translation",result.translation);
        draft.setValue("translationLanguage",activeLanguage);
        autoTranslation = automaticRun;
    }
    applying = false;
    editor.expand();
    const bool kept = (tagsEdited && !result.tags.isEmpty()) ||
                      (translationEdited && !result.translation.isEmpty());
    status.setText(kept ? "已保留你的修改，请核对后保存。" : "请核对生成的内容后保存。");
}

void CaptureGeneration::cancel()
{
    delay.stop();
    pending = false;
    generator.cancel();
}

bool CaptureGeneration::readyToSave()
{
    if (delay.isActive()) run(automaticOptions);
    if (!generator.busy()) return true;
    status.setText("请等待生成完成，或停止生成后保存。");
    return false;
}
