#pragma once

#include <QJsonArray>
#include <QMap>
#include <QObject>
#include <QStringList>
#include <QTimer>

class QNetworkAccessManager;
class QNetworkReply;
class QUrl;

struct AiConfig {
    QString endpoint, model, key;
};

class Research : public QObject {
    Q_OBJECT

public:
    explicit Research(QObject *parent = nullptr);
    static QString addressError(const QString &address);
    static QString validate(const AiConfig &config);
    void chat(const AiConfig &config, const QJsonArray &messages);
    void search(const QString &query, const QString &searxUrl);
    void cancel();

signals:
    void finished(const QString &text, const QString &error);

private:
    friend class ResearchTest;
    enum class Source { Chat, Wikipedia, Crossref, Searx };

    void searchBoth(const QString &query, QUrl wikipedia, QUrl crossref);
    void request(Source source, const QUrl &url, const QByteArray &body = {}, const QString &key = {});
    void complete(QNetworkReply *reply, QString error = {});
    void collect(Source source, const QJsonObject &response, QString error);

    QNetworkAccessManager *network_;
    QTimer deadline_;
    QMap<QNetworkReply *, Source> pending_;
    QMap<Source, QStringList> results_;
    QStringList errors_;
};
