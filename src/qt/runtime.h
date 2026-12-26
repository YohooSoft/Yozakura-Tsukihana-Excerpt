#pragma once

#include <QApplication>
#include <QWidget>
#include <functional>

namespace ExcerptUi {

struct FileTarget {
    QString path;
    bool overwrite = false;
    explicit operator bool() const { return !path.isEmpty(); }
};

struct Files {
    static bool readBytes(const QString &path, QByteArray &bytes, QString *error = nullptr);
    static bool writeBytes(const FileTarget &target, const QByteArray &bytes, QString *error = nullptr);
};

namespace FileDialog {
struct Filter {
    QString name;
    QStringList extensions;
};
QString openFile(QWidget *parent, const QString &initial, const QList<Filter> &filters);
FileTarget saveFile(QWidget *parent, const QString &initial, const QList<Filter> &filters);
}

enum class InstanceMode { Single };
struct ApplicationInfo {
    QString id, name;
    InstanceMode instances = InstanceMode::Single;
};

class Application final : public QApplication {
    Q_OBJECT
public:
    Application(int &argc, char **argv, const ApplicationInfo &info);
    int run(const std::function<QWidget *()> &create);

signals:
    void started();
};

} // namespace ExcerptUi
