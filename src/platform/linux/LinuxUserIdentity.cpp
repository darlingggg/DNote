#include "platform/UserIdentity.h"

#include <unistd.h>

namespace Platform {

QString currentUserToken()
{
    return QString::number(static_cast<qulonglong>(getuid()));
}

} // namespace Platform
