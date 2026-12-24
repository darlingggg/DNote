#include "SqliteConnection.h"

#include <QFile>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

namespace {

void setError(QString *error, const QString &message)
{
    if (error)
        *error = message;
}

} // namespace

SqliteConnection::SqliteConnection(const QString &databasePath, QString *error)
    : m_name(QStringLiteral("dnote_store_%1")
                 .arg(QUuid::createUuid().toString(QUuid::WithoutBraces)))
{
    if (!QSqlDatabase::isDriverAvailable(QStringLiteral("QSQLITE"))) {
        setError(error, QStringLiteral("SQLite 驱动不可用"));
        return;
    }
    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_name);
    m_added = true;
    m_db.setDatabaseName(databasePath);
    if (!m_db.open()) {
        setError(error, QStringLiteral("无法打开数据库 %1: %2")
                           .arg(databasePath, m_db.lastError().text()));
        return;
    }
#ifndef Q_OS_WIN
    // Notes are private: keep them readable by the owner only.
    QFile::setPermissions(databasePath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif
    QSqlQuery pragma(m_db);
    pragma.exec(QStringLiteral("PRAGMA journal_mode = WAL"));
    pragma.exec(QStringLiteral("PRAGMA synchronous = NORMAL"));
    pragma.exec(QStringLiteral("PRAGMA busy_timeout = 5000"));
    pragma.exec(QStringLiteral("PRAGMA foreign_keys = ON"));
    m_open = true;
}

SqliteConnection::~SqliteConnection()
{
    if (m_db.isValid()) {
        m_db.close();
        m_db = QSqlDatabase();
    }
    if (m_added)
        QSqlDatabase::removeDatabase(m_name);
}
