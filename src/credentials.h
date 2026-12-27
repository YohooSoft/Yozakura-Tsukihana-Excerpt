#pragma once

#include <QString>
#include <functional>

class QObject;

namespace Credentials {
// The only settings entry is a per-endpoint flag. No credential is kept by this module.
bool available();
bool remembered(const QString &endpoint);
using Callback = std::function<void(const QString &key, const QString &error)>;
void read(QObject *owner, const QString &endpoint, Callback done);
// An explicitly emptied field removes the saved key for this endpoint.
void write(QObject *owner, const QString &endpoint, const QString &key, Callback done);
} // namespace Credentials
