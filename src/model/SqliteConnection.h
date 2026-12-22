#pragma once

#include <QSqlDatabase>
#include <QString>

/**
 * @brief Owns one short-lived QSQLITE connection for a store operation.
 *
 * Applies the shared DNote database conventions: owner-only permissions, WAL,
 * busy timeout and foreign key enforcement.
 */
class SqliteConnection
{
public:
    /**
     * @brief Opens databasePath and configures connection pragmas.
     * @param databasePath SQLite file to open.
     * @param error Optional output for the failure reason.
     */
    SqliteConnection(const QString &databasePath, QString *error);

    /**
     * @brief Closes and unregisters the Qt connection.
     */
    ~SqliteConnection();

    SqliteConnection(const SqliteConnection &) = delete;
    SqliteConnection &operator=(const SqliteConnection &) = delete;

    /**
     * @brief Returns whether the database opened successfully.
     */
    bool isOpen() const { return m_open; }

    /**
     * @brief Returns the open database connection.
     */
    QSqlDatabase &db() { return m_db; }

private:
    QString m_name;
    QSqlDatabase m_db;
    bool m_added = false;
    bool m_open = false;
};
