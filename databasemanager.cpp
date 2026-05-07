#include "databasemanager.h"

#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>

namespace {
const char *kDriverName = "QPSQL";
}

bool DatabaseManager::initialize()
{
    if (!connect()) {
        return false;
    }
    if (!ensureSchema()) {
        return false;
    }
    return seedInitialData();
}

QString DatabaseManager::lastError() const
{
    return m_lastError;
}

bool DatabaseManager::connect()
{
    const QString host = qEnvironmentVariable("DB_HOST", "127.0.0.1");
    const int port = qEnvironmentVariableIntValue("DB_PORT");
    const int effectivePort = (port == 0) ? 5432 : port;
    const QString dbName = qEnvironmentVariable("DB_NAME", "warehouse");
    const QString user = qEnvironmentVariable("DB_USER", "warehouse_user");
    const QString password = qEnvironmentVariable("DB_PASSWORD", "warehouse_pass");

    QSqlDatabase db;
    if (QSqlDatabase::contains()) {
        db = QSqlDatabase::database();
    } else {
        db = QSqlDatabase::addDatabase(kDriverName);
    }

    db.setHostName(host);
    db.setPort(effectivePort);
    db.setDatabaseName(dbName);
    db.setUserName(user);
    db.setPassword(password);
    db.setConnectOptions("connect_timeout=5");

    if (!db.open()) {
        m_lastError = db.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::ensureSchema()
{
    QSqlQuery query(QSqlDatabase::database());
    const QStringList statements = {
        "CREATE TABLE IF NOT EXISTS categories ("
        "id SERIAL PRIMARY KEY,"
        "name TEXT NOT NULL UNIQUE,"
        "description TEXT NOT NULL DEFAULT ''"
        ");",

        "CREATE TABLE IF NOT EXISTS suppliers ("
        "id SERIAL PRIMARY KEY,"
        "name TEXT NOT NULL,"
        "phone TEXT NOT NULL DEFAULT '',"
        "email TEXT NOT NULL DEFAULT '',"
        "address TEXT NOT NULL DEFAULT '',"
        "inn TEXT NOT NULL DEFAULT ''"
        ");",

        "CREATE TABLE IF NOT EXISTS employees ("
        "id SERIAL PRIMARY KEY,"
        "full_name TEXT NOT NULL,"
        "position TEXT NOT NULL DEFAULT '',"
        "login TEXT UNIQUE NOT NULL,"
        "password_hash TEXT NOT NULL DEFAULT '',"
        "role TEXT NOT NULL DEFAULT 'кладовщик'"
        ");",

        "CREATE TABLE IF NOT EXISTS products ("
        "id SERIAL PRIMARY KEY,"
        "name TEXT NOT NULL UNIQUE,"
        "category_id INTEGER REFERENCES categories(id) ON DELETE SET NULL,"
        "unit TEXT NOT NULL DEFAULT 'шт',"
        "min_quantity INTEGER NOT NULL DEFAULT 0 CHECK (min_quantity >= 0),"
        "price NUMERIC(12,2) NOT NULL DEFAULT 0 CHECK (price >= 0),"
        "quantity INTEGER NOT NULL DEFAULT 0 CHECK (quantity >= 0)"
        ");",

        "CREATE TABLE IF NOT EXISTS income_orders ("
        "id SERIAL PRIMARY KEY,"
        "supplier_id INTEGER REFERENCES suppliers(id) ON DELETE SET NULL,"
        "employee_id INTEGER REFERENCES employees(id) ON DELETE SET NULL,"
        "created_at TIMESTAMP NOT NULL DEFAULT NOW(),"
        "note TEXT NOT NULL DEFAULT ''"
        ");",

        "CREATE TABLE IF NOT EXISTS income_order_items ("
        "id SERIAL PRIMARY KEY,"
        "order_id INTEGER NOT NULL REFERENCES income_orders(id) ON DELETE CASCADE,"
        "product_id INTEGER NOT NULL REFERENCES products(id) ON DELETE RESTRICT,"
        "quantity INTEGER NOT NULL CHECK (quantity > 0),"
        "unit_price NUMERIC(12,2) NOT NULL CHECK (unit_price >= 0)"
        ");",

        "CREATE TABLE IF NOT EXISTS expense_orders ("
        "id SERIAL PRIMARY KEY,"
        "destination TEXT NOT NULL,"
        "employee_id INTEGER REFERENCES employees(id) ON DELETE SET NULL,"
        "created_at TIMESTAMP NOT NULL DEFAULT NOW(),"
        "note TEXT NOT NULL DEFAULT ''"
        ");",

        "CREATE TABLE IF NOT EXISTS expense_order_items ("
        "id SERIAL PRIMARY KEY,"
        "order_id INTEGER NOT NULL REFERENCES expense_orders(id) ON DELETE CASCADE,"
        "product_id INTEGER NOT NULL REFERENCES products(id) ON DELETE RESTRICT,"
        "quantity INTEGER NOT NULL CHECK (quantity > 0)"
        ");",

        "CREATE TABLE IF NOT EXISTS audit_log ("
        "id SERIAL PRIMARY KEY,"
        "created_at TIMESTAMP NOT NULL DEFAULT NOW(),"
        "actor TEXT NOT NULL DEFAULT 'system',"
        "action TEXT NOT NULL,"
        "entity TEXT NOT NULL,"
        "entity_id INTEGER,"
        "details TEXT NOT NULL DEFAULT ''"
        ");",

        "CREATE INDEX IF NOT EXISTS idx_audit_log_created_at "
        "ON audit_log(created_at DESC);"
    };

    for (const QString &statement : statements) {
        if (!query.exec(statement)) {
            m_lastError = query.lastError().text();
            return false;
        }
    }

    return true;
}

bool DatabaseManager::seedInitialData()
{
    QSqlQuery query(QSqlDatabase::database());
    const QStringList statements = {
        "INSERT INTO categories(name, description) VALUES"
        "('Электроника', 'Электроника и устройства'),"
        "('Офис', 'Канцелярские товары'),"
        "('Хозтовары', 'Хозяйственные товары')"
        "ON CONFLICT (name) DO NOTHING;",

        "INSERT INTO suppliers(name, phone, email, address, inn) VALUES"
        "('ТехСнаб', '+7-900-100-00-01', 'sales@tehsnab.ru', 'Москва', '7701000001'),"
        "('ОфисМаркет', '+7-900-100-00-02', 'info@ofismarket.ru', 'Москва', '7701000002'),"
        "('ДомТовары', '+7-900-100-00-03', 'contact@domtovary.ru', 'Москва', '7701000003')"
        "ON CONFLICT DO NOTHING;",

        "INSERT INTO employees(full_name, position, login, password_hash, role) VALUES"
        "('Администратор', 'Администратор', 'admin', 'admin', 'администратор'),"
        "('Кладовщик', 'Кладовщик', 'kladovshik', 'kladovshik', 'кладовщик')"
        "ON CONFLICT (login) DO NOTHING;",

        "INSERT INTO products(name, category_id, unit, min_quantity, price, quantity)"
        "SELECT 'Ноутбук Lenovo ThinkBook', c.id, 'шт', 5, 65000, 12 FROM categories c WHERE c.name='Электроника'"
        "ON CONFLICT (name) DO NOTHING;",

        "INSERT INTO products(name, category_id, unit, min_quantity, price, quantity)"
        "SELECT 'Клавиатура Logitech K120', c.id, 'шт', 10, 1500, 25 FROM categories c WHERE c.name='Электроника'"
        "ON CONFLICT (name) DO NOTHING;",

        "INSERT INTO products(name, category_id, unit, min_quantity, price, quantity)"
        "SELECT 'Бумага А4, пачка', c.id, 'пачка', 20, 450, 40 FROM categories c WHERE c.name='Офис'"
        "ON CONFLICT (name) DO NOTHING;",

        "INSERT INTO products(name, category_id, unit, min_quantity, price, quantity)"
        "SELECT 'Чистящее средство 1л', c.id, 'бутылка', 15, 320, 18 FROM categories c WHERE c.name='Хозтовары'"
        "ON CONFLICT (name) DO NOTHING;"
    };

    for (const QString &statement : statements) {
        if (!query.exec(statement)) {
            m_lastError = query.lastError().text();
            return false;
        }
    }
    return true;
}
