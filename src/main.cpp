#include "pages.h"
#include <QCommandLineParser>
#include <QDir>
#include <QBuffer>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <memory>

using namespace ExcerptUi;
Q_LOGGING_CATEGORY(startup, "excerpt.startup", QtInfoMsg)

int main(int argc, char **argv)
{
    ApplicationInfo info{"org.yohoosoft.Excerpt", "摘录"};
    info.instances = InstanceMode::Single;
    Application app(argc, argv, info);
    QCommandLineParser cli;
    cli.addHelpOption();
    cli.addOption({"preview", "保存预览图后退出（独立实例）", "image"});
    cli.addOption({"preview-width", "预览宽度 360–4096", "width", "1120"});
    cli.addOption({"preview-theme", "预览主题 light 或 dark", "theme"});
    cli.addOption({"preview-page", "预览页面 library、capture、assistant、batch、review、progress", "page", "library"});
    cli.process(app);
    const bool preview = cli.isSet("preview");
    const int width = cli.value("preview-width").toInt();
    const QString theme = cli.value("preview-theme");
    if (preview && (width < 360 || width > 4096 || QFileInfo(cli.value("preview")).suffix().toLower() != "png" ||
                    (!theme.isEmpty() && theme != "light" && theme != "dark")))
        return 2;

    app.setPalette(Tahoe::palette(preview && !theme.isEmpty() ? theme == "dark" :
                                  app.palette().window().color().lightness() < 128));
    std::unique_ptr<Library> library;
    auto create = [&]() -> WorkspaceWindow * {
        auto window = std::make_unique<WorkspaceWindow>("摘录");
        auto startupError = [&](const QString &title, const QString &reason) {
            qCritical().noquote() << title << reason;
            if (app.platformName() != "offscreen") Dialogs::error(window.get(), title, reason);
        };
        auto dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (dir.isEmpty() || !QDir().mkpath(dir)) {
            startupError("无法创建摘录目录", dir);
            return nullptr;
        }
        library = std::make_unique<Library>(QDir(dir).filePath("zhailu.cau"));
        if (auto error = library->load(); !error.isEmpty()) {
            startupError("无法读取摘录库", error);
            return nullptr;
        }
        buildPages(*window, *library);
        return window.release();
    };
    QObject::connect(&app, &Application::started, &app, [&] {
        qCDebug(startup) << "excerpt-ready" << library->entries().size();
    });
    if (!preview) return app.run(create);
    // A preview must never activate a running window or read the user's library.
    QTemporaryDir temp;
    if (!temp.isValid()) return 1;
    // A preview also uses disposable connection settings, without a keychain lookup.
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temp.path());
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, temp.path());
    Library samples(temp.filePath("zhailu.cau"));
    if (!samples.load().isEmpty()) return 1;
    const QList<Entry> examples = {
        {"这个妹妹我曾见过的。","初见","红楼梦","曹雪芹","句子",{},"贾宝玉",{"古典文学","人物对话"},"I’ve met this girl before.","英语"},
        {"满纸荒唐言，一把辛酸泪。","开篇","《红楼梦》","曹雪芹","句子",""},
        {"世事洞明皆学问，人情练达即文章。","处世","红楼梦","曹雪芹","句子",""},
        {"行到水穷处，坐看云起时。","山水","终南别业","王维","句子","走到溪水的尽头，坐下来静观云起。"},
        {"松风吹解带，山月照弹琴。","山水","酬张少府","王维","句子",""},
        {"疏影横斜水清浅，暗香浮动月黄昏。","咏物","山园小梅","林逋","句子",""},
        {"云销雨霁，彩彻区明。","秋景","滕王阁序","王勃","句子",""},
        {"清欢","生活","浣溪沙","苏轼","词语","清淡的欢愉。"},
        {"纸上得来终觉浅，绝知此事要躬行。","学习","冬夜读书示子聿","陆游","句子",""}
    };
    for (const auto &entry : examples)
        if (!samples.add(entry).isEmpty()) return 1;
    WorkspaceWindow window("摘录");
    buildPages(window, samples);
    if (!window.setCurrentPage(cli.value("preview-page"))) return 2;
    window.resize(width, 710);
    window.show();
    QTimer::singleShot(400, &window, [&] {
        QBuffer buffer;
        QString error;
        const bool saved = buffer.open(QIODevice::WriteOnly) &&
            window.grab().save(&buffer, "PNG") &&
            Files::writeBytes({cli.value("preview"), false}, buffer.data(), &error);
        if (!saved) qWarning().noquote() << "无法创建预览图" << error;
        app.exit(saved ? 0 : 1);
    });
    return app.exec();
}
