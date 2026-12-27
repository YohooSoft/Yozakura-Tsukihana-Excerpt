#include "research.h"

#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QUrl>
#include <utility>

namespace {
constexpr qint64 maxResponse = 2 * 1024 * 1024;

bool tooLarge(QNetworkReply *reply)
{
    return reply->bytesAvailable() > maxResponse
        || reply->header(QNetworkRequest::ContentLengthHeader).toLongLong() > maxResponse;
}

bool local(const QUrl &url)
{
    return url.host() == "localhost" || QHostAddress(url.host()).isLoopback();
}

bool webUrl(const QUrl &url)
{
    return url.isValid() && (url.scheme() == "https" || url.scheme() == "http")
        && !url.host().isEmpty() && !url.authority().contains('@') && url.port() != 0;
}

QString validateEndpoint(const QUrl &url)
{
    if (!webUrl(url) || url.hasQuery() || url.hasFragment())
        return "请输入完整的服务地址，不要包含账号、密码、查询参数或片段。";
    if (url.scheme() != "https" && !local(url))
        return "远程服务须使用 HTTPS，只有 localhost 或回环 IP 可使用 HTTP。";
    return {};
}

QUrl endpoint(const QString &base, const QString &suffix)
{
    QUrl url(base.trimmed(), QUrl::StrictMode);
    QString path = url.path(QUrl::FullyEncoded);
    while (path.endsWith('/')) path.chop(1);
    if (!path.endsWith(suffix)) path += suffix;
    url.setPath(path, QUrl::StrictMode);
    return url;
}

QString plainText(QString value, qsizetype limit)
{
    // Wikipedia snippets contain highlights and Crossref abstracts can contain JATS.
    static const QRegularExpression tags("<[/A-Za-z!][^<>]*>");
    value = value.left(4096).replace(tags, " ").replace("&nbsp;", " ").replace("&#39;", "'")
                .replace("&quot;", "\"").replace("&lt;", "<").replace("&gt;", ">")
                .replace("&amp;", "&").simplified();
    if (value.size() > limit) {
        value.truncate(limit);
        if (value.back().isHighSurrogate()) value.chop(1);
        value += "…";
    }
    return value;
}

QString httpError(QNetworkReply *reply, bool chat)
{
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status >= 300 && status < 400)
        return "服务要求重定向，已停止请求。请填写最终接口地址。";
    if (status == 401 || status == 403)
        return chat ? "认证失败，请检查 API 密钥和模型访问权限。"
                    : "服务拒绝访问，请检查接口权限及 JSON 支持。";
    if (status == 429) return "请求过于频繁或额度已用完，请稍后再试。";
    if (status >= 400)
        return QString("服务返回 HTTP %1，请检查接口设置后重试。").arg(status);
    if (reply->error() == QNetworkReply::SslHandshakeFailedError)
        return "安全连接失败，请检查服务器证书。";
    if (reply->error() != QNetworkReply::NoError || status < 200)
        return "请求失败，请检查网络和服务地址。";
    return {};
}
} // namespace

Research::Research(QObject *parent)
    : QObject(parent), network_(new QNetworkAccessManager(this))
{
    deadline_.setSingleShot(true);
    connect(&deadline_, &QTimer::timeout, this, [this] {
        const auto replies = pending_.keys();
        for (auto *reply : replies) complete(reply, "请求超时，请稍后重试。");
    });
}

QString Research::addressError(const QString &address)
{
    return validateEndpoint(QUrl(address.trimmed(), QUrl::StrictMode));
}

QString Research::validate(const AiConfig &config)
{
    const QUrl url(config.endpoint.trimmed(), QUrl::StrictMode);
    const QString error = validateEndpoint(url);
    if (!error.isEmpty()) return error;
    if (config.model.trimmed().isEmpty()) return "请填写模型名称。";
    if (config.key.isEmpty() && !local(url)) return "请填写远程服务的 API 密钥。";
    for (const auto ch : config.key) {
        if (ch.unicode() < 33 || ch.unicode() > 126)
            return "API 密钥中包含空格、换行或无效字符。";
    }
    return {};
}

void Research::chat(const AiConfig &config, const QJsonArray &messages)
{
    if (!pending_.isEmpty()) return;
    const QString error = validate(config);
    if (!error.isEmpty()) return emit finished({}, error);
    if (messages.isEmpty()) return emit finished({}, "请输入要发送的内容。");
    const QJsonObject data{{"model", config.model.trimmed()}, {"messages", messages}, {"stream", false}};
    request(Source::Chat, endpoint(config.endpoint, "/chat/completions"),
            QJsonDocument(data).toJson(QJsonDocument::Compact), config.key);
}

void Research::search(const QString &query, const QString &searxUrl)
{
    if (!pending_.isEmpty()) return;
    const QString terms = query.trimmed();
    if (terms.isEmpty()) return emit finished({}, "请输入检索关键词。");
    if (searxUrl.trimmed().isEmpty())
        return searchBoth(terms, QUrl("https://zh.wikipedia.org/w/api.php"),
                          QUrl("https://api.crossref.org/works"));

    const QString error = validateEndpoint(QUrl(searxUrl.trimmed(), QUrl::StrictMode));
    if (!error.isEmpty()) return emit finished({}, error);
    auto url = endpoint(searxUrl, "/search");
    url.setQuery("q=" + QString::fromLatin1(QUrl::toPercentEncoding(terms)) + "&format=json",
                 QUrl::StrictMode);
    request(Source::Searx, url);
}

void Research::searchBoth(const QString &query, QUrl wikipedia, QUrl crossref)
{
    const QString encoded = QString::fromLatin1(QUrl::toPercentEncoding(query));
    wikipedia.setQuery("action=query&list=search&format=json&srlimit=3&srprop=snippet&srsearch="
                           + encoded, QUrl::StrictMode);
    crossref.setQuery("rows=3&select=title,abstract,DOI,URL,container-title&query=" + encoded,
                      QUrl::StrictMode);
    request(Source::Wikipedia, wikipedia);
    request(Source::Crossref, crossref);
}

void Research::request(Source source, const QUrl &url, const QByteArray &body, const QString &key)
{
    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
    req.setRawHeader("Accept", "application/json");
    req.setRawHeader("User-Agent", "Excerpt/1.0 (https://github.com/YohooSoft/Yozakura-Tsukihana-Excerpt)");
    network_->setProxy(local(url) ? QNetworkProxy::NoProxy : QNetworkProxy::DefaultProxy);
    QNetworkReply *reply;
    if (source == Source::Chat) {
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        if (!key.isEmpty()) req.setRawHeader("Authorization", "Bearer " + key.toLatin1());
        reply = network_->post(req, body);
    } else {
        reply = network_->get(req);
    }
    if (pending_.isEmpty()) deadline_.start(source == Source::Chat ? 120000 : 20000);
    pending_.insert(reply, source);
    reply->setReadBufferSize(maxResponse + 1);
    auto checkSize = [this, reply] {
        if (pending_.contains(reply) && tooLarge(reply)) complete(reply);
    };
    // Let Qt finish processing a simultaneous transport error before aborting.
    connect(reply, &QNetworkReply::metaDataChanged, this, checkSize, Qt::QueuedConnection);
    connect(reply, &QNetworkReply::readyRead, this, checkSize);
    connect(reply, &QNetworkReply::finished, this, [this, reply] { complete(reply); });
}

void Research::complete(QNetworkReply *reply, QString error)
{
    const Source source = pending_.take(reply);
    if (pending_.isEmpty()) deadline_.stop();
    if (tooLarge(reply)) error = "服务返回的内容过大，请缩小请求范围。";
    reply->disconnect(this);
    if (reply->isRunning()) reply->abort();
    reply->deleteLater();

    // Error bodies can echo headers or prompt data. Report only locally produced errors.
    if (error.isEmpty()) error = httpError(reply, source == Source::Chat);
    QJsonObject json;
    if (error.isEmpty()) {
        const auto doc = QJsonDocument::fromJson(reply->read(maxResponse + 1));
        if (!doc.isObject()) error = "服务未返回有效的 JSON 对象，请检查接口地址。";
        else if (doc.object().contains("error")) error = "服务返回错误，请检查配置或稍后再试。";
        else json = doc.object();
    }
    if (source != Source::Chat) return collect(source, json, error);

    QString text;
    if (error.isEmpty()) {
        const auto choice = json.value("choices").toArray().at(0).toObject();
        const auto reason = choice.value("finish_reason").toString();
        if (reason == "length" || reason == "content_filter")
            return emit finished({}, "模型未完整返回结果，请检查长度限制或服务策略后重试。");
        text = choice.value("message").toObject().value("content").toString().trimmed();
        if (text.isEmpty()) error = "模型未返回文字，请检查模型名称和 Chat Completions 接口。";
        const QString key = QString::fromLatin1(reply->request().rawHeader("Authorization").mid(7));
        if (!key.isEmpty()) text.replace(key, "[已隐藏密钥]");
    }
    emit finished(text, error);
}

void Research::collect(Source source, const QJsonObject &response, QString error)
{
    QJsonValue rows;
    QString label;
    if (source == Source::Wikipedia) {
        label = "中文维基百科";
        rows = response.value("query").toObject().value("search");
    } else if (source == Source::Crossref) {
        label = "Crossref";
        rows = response.value("message").toObject().value("items");
    } else {
        label = "SearXNG";
        rows = response.value("results");
    }
    if (error.isEmpty() && !rows.isArray()) error = "返回的数据不含检索结果。";
    if (!error.isEmpty()) errors_.append(label + " · " + error);

    const auto entries = rows.toArray();
    for (const auto &entry : entries) {
        const auto row = entry.toObject();
        QString title = row.value("title").toString();
        QString summary;
        QUrl url;
        if (source == Source::Wikipedia) {
            summary = row.value("snippet").toString();
            const auto page = row.value("pageid").toInteger();
            if (page <= 0) continue;
            url = QUrl(QString("https://zh.wikipedia.org/?curid=%1").arg(page));
        } else if (source == Source::Crossref) {
            title = row.value("title").toArray().at(0).toString();
            summary = row.value("abstract").toString();
            if (summary.isEmpty()) summary = row.value("container-title").toArray().at(0).toString();
            url = QUrl(row.value("URL").toString(), QUrl::StrictMode);
            const auto doi = row.value("DOI").toString();
            if (!webUrl(url) && !doi.isEmpty()) {
                url = QUrl("https://doi.org");
                url.setPath('/' + doi);
            }
        } else {
            summary = row.value("content").toString();
            url = QUrl(row.value("url").toString(), QUrl::StrictMode);
        }
        title = plainText(title, 160);
        if (title.isEmpty() || !webUrl(url) || url.toEncoded().size() > 2048) continue;
        summary = plainText(summary, 360);
        if (summary.isEmpty()) summary = "来源未提供摘要。";
        results_[source].append(title + "（" + label + "）\n" + summary + '\n'
                                + url.toString(QUrl::FullyEncoded));
        if (results_[source].size() == (source == Source::Searx ? 6 : 3)) break;
    }
    if (!pending_.isEmpty()) return;

    QStringList numbered;
    for (const auto &group : std::as_const(results_)) {
        for (const auto &entry : group)
            numbered.append(QString("[%1] ").arg(numbered.size() + 1) + entry);
    }
    results_.clear();
    const QString warning = errors_.join('\n');
    errors_.clear();
    if (numbered.isEmpty())
        return emit finished({}, warning.isEmpty() ? "没有找到相关资料，请换个关键词。" : warning);
    if (!warning.isEmpty()) numbered.append(warning);
    emit finished(numbered.join("\n\n"), {});
}

void Research::cancel()
{
    if (pending_.isEmpty()) return;
    deadline_.stop();
    for (auto *reply : pending_.keys()) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    pending_.clear();
    results_.clear();
    errors_.clear();
    emit finished({}, "已取消。");
}
