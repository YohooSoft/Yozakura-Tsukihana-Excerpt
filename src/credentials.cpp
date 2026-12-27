#include "credentials.h"
#include "research.h"

#include <QCryptographicHash>
#include <QSettings>
#ifdef EXCERPT_KEYCHAIN
#include <qt6keychain/keychain.h>
#endif

namespace {
QString slotName(const QString &endpoint)
{
    // Bind to the full address (including path and port), never a host-wide credential.
    return QCryptographicHash::hash(endpoint.trimmed().toUtf8(), QCryptographicHash::Sha256).toHex();
}

QString flag(const QString &endpoint)
{
    return "assistant/keys/" + slotName(endpoint);
}

#ifdef EXCERPT_KEYCHAIN
const QString service = QStringLiteral("org.yohoosoft.Excerpt");

void run(QObject *owner, QKeychain::Job *job, const QString &endpoint,
         std::function<void(QKeychain::Error)> done)
{
    job->setInsecureFallback(false);
    job->setKey(slotName(endpoint));
    QObject::connect(job, &QKeychain::Job::finished, owner, [job, done] { done(job->error()); });
    job->start();
}
#endif
} // namespace

bool Credentials::available()
{
#ifdef EXCERPT_KEYCHAIN
    return true;
#else
    return false;
#endif
}

bool Credentials::remembered(const QString &endpoint)
{
    return Research::addressError(endpoint).isEmpty() && QSettings().value(flag(endpoint), false).toBool();
}

void Credentials::read(QObject *owner, const QString &endpoint, Callback done)
{
    if (!remembered(endpoint)) return done({}, {});
#ifdef EXCERPT_KEYCHAIN
    auto *job = new QKeychain::ReadPasswordJob(service);
    run(owner, job, endpoint, [=](QKeychain::Error error) {
        if (error == QKeychain::EntryNotFound) QSettings().remove(flag(endpoint));
        if (error != QKeychain::NoError || job->textData().isEmpty())
            return done({}, "未能读取密钥，请解锁系统密钥环或重新填写。");
        done(job->textData(), {});
    });
#else
    Q_UNUSED(owner);
    done({}, "当前构建缺少 QtKeychain，无法读取已保存的密钥。");
#endif
}

void Credentials::write(QObject *owner, const QString &endpoint, const QString &key, Callback done)
{
    const bool clear = key.isEmpty();
    if (clear && !remembered(endpoint)) return done({}, {});
    if (const auto error = Research::addressError(endpoint); !error.isEmpty()) return done({}, error);
#ifdef EXCERPT_KEYCHAIN
    QKeychain::Job *job;
    if (clear) {
        job = new QKeychain::DeletePasswordJob(service);
    } else {
        auto *write = new QKeychain::WritePasswordJob(service);
        write->setTextData(key);
        job = write;
    }
    run(owner, job, endpoint, [=](QKeychain::Error error) {
        if (error != QKeychain::NoError && !(clear && error == QKeychain::EntryNotFound))
            return done({}, clear ? "系统密钥环未能删除密钥。" : "系统密钥环未能保存密钥。");
        QSettings settings;
        if (clear) settings.remove(flag(endpoint));
        else settings.setValue(flag(endpoint), true);
        settings.sync();
        done({}, settings.status() == QSettings::NoError ? QString() : "未能更新本机密钥设置。");
    });
#else
    Q_UNUSED(owner);
    done({}, "当前构建缺少 QtKeychain，无法更新系统密钥环。");
#endif
}
