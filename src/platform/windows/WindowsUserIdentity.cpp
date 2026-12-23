#include "platform/UserIdentity.h"

#include <QByteArray>
#include <QString>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <sddl.h>

namespace Platform {

QString currentUserToken()
{
    HANDLE token = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        DWORD size = 0;
        GetTokenInformation(token, TokenUser, nullptr, 0, &size);
        if (size > 0) {
            QByteArray buffer(static_cast<int>(size), 0);
            if (GetTokenInformation(token, TokenUser, buffer.data(), size, &size)) {
                const auto *user = reinterpret_cast<const TOKEN_USER *>(buffer.constData());
                LPWSTR sidString = nullptr;
                if (ConvertSidToStringSidW(user->User.Sid, &sidString)) {
                    const QString result = QString::fromWCharArray(sidString);
                    LocalFree(sidString);
                    CloseHandle(token);
                    return result;
                }
            }
        }
        CloseHandle(token);
    }
    const QString fallback = qEnvironmentVariable("USERNAME");
    return fallback.isEmpty() ? QStringLiteral("default") : fallback;
}

} // namespace Platform
