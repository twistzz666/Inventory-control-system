#ifndef DATABASEMANAGER_H
#define DATABASEMANAGER_H

#include <QString>

class DatabaseManager
{
public:
    bool initialize();
    QString lastError() const;

private:
    bool connect();
    bool ensureSchema();
    bool seedInitialData();

    QString m_lastError;
};

#endif // DATABASEMANAGER_H
