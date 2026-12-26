#include "runtime.h"
#include "widgets.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <memory>

namespace ExcerptUi {
namespace {
bool fail(QString *error, const QString &message)
{
    if (error) *error = message;
    return false;
}

QString filterText(const QList<FileDialog::Filter> &filters)
{
    QStringList options;
    for (const auto &filter : filters) {
        QStringList globs;
        for (const auto &ext : filter.extensions) globs << "*." + ext;
        options << filter.name + " (" + globs.join(' ') + ')';
    }
    return options.join(";;");
}
}

bool Files::readBytes(const QString &path, QByteArray &bytes, QString *error)
{
    if (!QFileInfo(path).isFile()) return fail(error, "请选择可读取的文件。");
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return fail(error, file.errorString());
    const auto data = file.readAll();
    if (file.error() != QFileDevice::NoError) return fail(error, file.errorString());
    bytes = data;
    return true;
}

bool Files::writeBytes(const FileTarget &target, const QByteArray &bytes, QString *error)
{
    const QFileInfo info(target.path);
    if (!target || info.isSymLink() || (info.exists() && !info.isFile()))
        return fail(error, "请选择常规文件作为保存目标。");
    if (target.overwrite) {
        QSaveFile file(target.path);
        file.setDirectWriteFallback(false);
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
            return fail(error, file.errorString());
        return true;
    }
    // Create-only saves must never replace a file that appeared after selection.
    if (info.exists()) return fail(error, "文件已存在，请选择新文件名。");
    QTemporaryFile file(info.absoluteDir().filePath(".excerpt-XXXXXX"));
    if (!file.open() || file.write(bytes) != bytes.size() || !file.flush())
        return fail(error, file.errorString());
    file.close();
    if (file.error() != QFileDevice::NoError || !file.rename(target.path))
        return fail(error, file.errorString());
    file.setAutoRemove(false);
    return true;
}

QString FileDialog::openFile(QWidget *parent, const QString &initial, const QList<Filter> &filters)
{
    return QFileDialog::getOpenFileName(parent, "打开文件", initial, filterText(filters));
}

FileTarget FileDialog::saveFile(QWidget *parent, const QString &initial, const QList<Filter> &filters)
{
    QFileDialog picker(parent, "另存为", initial, filterText(filters));
    picker.setAcceptMode(QFileDialog::AcceptSave);
    picker.setOption(QFileDialog::DontConfirmOverwrite);
    picker.setDefaultSuffix(QFileInfo(initial).suffix());
    if (picker.exec() != QDialog::Accepted) return {};
    const QString path = picker.selectedFiles().value(0);
    if (path.isEmpty()) return {};
    const bool overwrite = QFileInfo::exists(path);
    if (overwrite && !Dialogs::confirm(parent, "替换已有文件？", path, "替换", true)) return {};
    return {path, overwrite};
}

Application::Application(int &argc, char **argv, const ApplicationInfo &info)
    : QApplication(argc, argv)
{
    setOrganizationName(info.id.section('.', 0, -2));
    setApplicationName(info.id);
    setApplicationDisplayName(info.name);
}

int Application::run(const std::function<QWidget *()> &create)
{
    const auto dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    auto failure = [](const QString &message) {
        qCritical().noquote() << message;
        if (platformName() != "offscreen") Dialogs::error(nullptr, "无法启动摘录", message);
        return 1;
    };
    if (dir.isEmpty() || !QDir().mkpath(dir)) return failure("无法创建摘录目录。");

    // The file lock owns the instance. Only its holder can retire a stale socket.
    // Keep the socket name short even for long application data paths.
    const auto scope = QCryptographicHash::hash(QDir(dir).canonicalPath().toUtf8(),
                                                QCryptographicHash::Sha256).toHex().left(24);
    const auto name = "Excerpt-" + QString::fromLatin1(scope);
    QLockFile lock(QDir(dir).filePath(".excerpt.lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(250)) {
        if (lock.error() != QLockFile::LockFailedError) return failure("无法锁定摘录目录。");
        QLocalSocket activation;
#ifdef Q_OS_LINUX
        activation.setSocketOptions(QLocalSocket::AbstractNamespaceOption);
#endif
        activation.connectToServer(name);
        if (!activation.waitForConnected(1500)) return failure("已有摘录窗口正在启动，请稍后再试。");
        activation.disconnectFromServer();
        return 0;
    }
    QLocalServer listener;
#ifdef Q_OS_LINUX
    // No filesystem entry, including when TMPDIR exceeds the Unix socket limit.
    listener.setSocketOptions(QLocalServer::AbstractNamespaceOption);
#else
    listener.setSocketOptions(QLocalServer::UserAccessOption);
    QLocalServer::removeServer(name);
#endif
    if (!listener.listen(name)) return failure("无法启动本机窗口通信。");
    std::unique_ptr<QWidget> window(create());
    if (!window) return 1;
    connect(&listener, &QLocalServer::newConnection, window.get(), [&] {
        while (auto *client = listener.nextPendingConnection()) client->deleteLater();
        if (window->isMinimized()) window->showNormal();
        window->raise();
        window->activateWindow();
    });
    window->show();
    emit started();
    return exec();
}
} // namespace ExcerptUi
