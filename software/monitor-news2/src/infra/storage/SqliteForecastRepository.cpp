#include "infra/storage/SqliteForecastRepository.h"

#include <QDebug>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>

namespace
{

constexpr std::array<const char*, ModelVitalCount> VitalColumns = {
    "respiratory_rate",
    "oxygen_saturation",
    "systolic_pressure",
    "heart_rate",
    "temperature",
    "inspired_oxygen_fraction"
};

QVariant toVariant(const std::optional<double>& value)
{
    return value ? QVariant(*value) : QVariant();
}

std::optional<double> toOptional(const QVariant& value)
{
    return value.isNull() ? std::nullopt : std::optional<double>(value.toDouble());
}

bool execute(QSqlQuery& query)
{
    if(!query.exec())
    {
        qWarning().noquote() << "SQLite:" << query.lastError().text();
        return false;
    }
    return true;
}

}

std::unique_ptr<SqliteForecastRepository> SqliteForecastRepository::open(
    const QString& path,
    QString& error
)
{
    const QString connectionName =
        QStringLiteral("forecast-") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    {
        QSqlDatabase database =
            QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
        database.setDatabaseName(path);
        if(!database.open())
        {
            error = database.lastError().text();
        }
        const QStringList schema = {
            QStringLiteral("CREATE TABLE IF NOT EXISTS shift ("
                           "id INTEGER PRIMARY KEY, started_at INTEGER NOT NULL, "
                           "finished_at INTEGER)"),
            QStringLiteral("CREATE TABLE IF NOT EXISTS block ("
                           "shift_id INTEGER NOT NULL REFERENCES shift(id), "
                           "block_start INTEGER NOT NULL, respiratory_rate REAL, "
                           "oxygen_saturation REAL, systolic_pressure REAL, heart_rate REAL, "
                           "temperature REAL, inspired_oxygen_fraction REAL)"),
            QStringLiteral("CREATE TABLE IF NOT EXISTS run ("
                           "shift_id INTEGER NOT NULL REFERENCES shift(id), "
                           "at INTEGER NOT NULL, probability REAL, "
                           "is_alert INTEGER NOT NULL DEFAULT 0)")
        };
        for(const QString& statement : schema)
        {
            QSqlQuery query(database);
            if(error.isEmpty() && !query.exec(statement))
            {
                error = query.lastError().text();
            }
        }
    }
    if(!error.isEmpty())
    {
        QSqlDatabase::removeDatabase(connectionName);
        return nullptr;
    }
    return std::unique_ptr<SqliteForecastRepository>(new SqliteForecastRepository(connectionName));
}

SqliteForecastRepository::SqliteForecastRepository(QString connectionName)
    : m_connectionName(std::move(connectionName))
{
}

SqliteForecastRepository::~SqliteForecastRepository()
{
    {
        QSqlDatabase database = QSqlDatabase::database(m_connectionName, false);
        database.close();
    }
    QSqlDatabase::removeDatabase(m_connectionName);
}

std::optional<qint64> SqliteForecastRepository::openShiftId() const
{
    QSqlQuery query(QSqlDatabase::database(m_connectionName));
    query.prepare(QStringLiteral(
        "SELECT id FROM shift WHERE finished_at IS NULL ORDER BY id DESC LIMIT 1"
    ));
    if(!execute(query) || !query.next())
    {
        return std::nullopt;
    }
    return query.value(0).toLongLong();
}

void SqliteForecastRepository::startShift(qint64 startedAt)
{
    finishShift();
    QSqlQuery query(QSqlDatabase::database(m_connectionName));
    query.prepare(QStringLiteral("INSERT INTO shift (started_at) VALUES (?)"));
    query.addBindValue(startedAt);
    execute(query);
}

void SqliteForecastRepository::finishShift()
{
    QSqlQuery query(QSqlDatabase::database(m_connectionName));
    query.prepare(QStringLiteral(
        "UPDATE shift SET finished_at = strftime('%s', 'now') * 1000 WHERE finished_at IS NULL"
    ));
    execute(query);
}

void SqliteForecastRepository::saveBlock(const VitalsBlock& block)
{
    const std::optional<qint64> shiftId = openShiftId();
    if(!shiftId)
    {
        return;
    }
    QSqlQuery query(QSqlDatabase::database(m_connectionName));
    query.prepare(QStringLiteral(
        "INSERT INTO block (shift_id, block_start, respiratory_rate, oxygen_saturation, "
        "systolic_pressure, heart_rate, temperature, inspired_oxygen_fraction) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?)"
    ));
    query.addBindValue(*shiftId);
    query.addBindValue(block.start);
    for(ModelVital vital : AllModelVitals)
    {
        query.addBindValue(toVariant(block[vital]));
    }
    execute(query);
}

void SqliteForecastRepository::saveRun(const ForecastRun& run)
{
    const std::optional<qint64> shiftId = openShiftId();
    if(!shiftId)
    {
        return;
    }
    QSqlQuery query(QSqlDatabase::database(m_connectionName));
    query.prepare(QStringLiteral(
        "INSERT INTO run (shift_id, at, probability, is_alert) VALUES (?, ?, ?, ?)"
    ));
    query.addBindValue(*shiftId);
    query.addBindValue(run.at);
    query.addBindValue(toVariant(run.probability));
    query.addBindValue(run.isAlert ? 1 : 0);
    execute(query);
}

std::optional<StoredShift> SqliteForecastRepository::openShift() const
{
    const std::optional<qint64> shiftId = openShiftId();
    if(!shiftId)
    {
        return std::nullopt;
    }
    const QSqlDatabase database = QSqlDatabase::database(m_connectionName);
    StoredShift shift;

    QSqlQuery started(database);
    started.prepare(QStringLiteral("SELECT started_at FROM shift WHERE id = ?"));
    started.addBindValue(*shiftId);
    if(!execute(started) || !started.next())
    {
        return std::nullopt;
    }
    shift.startedAt = started.value(0).toLongLong();

    QStringList columns;
    for(const char* column : VitalColumns)
    {
        columns << QLatin1String(column);
    }
    QSqlQuery blocks(database);
    blocks.prepare(QStringLiteral("SELECT block_start, %1 FROM block WHERE shift_id = ? "
                                  "ORDER BY block_start").arg(columns.join(QStringLiteral(", "))));
    blocks.addBindValue(*shiftId);
    if(execute(blocks))
    {
        while(blocks.next())
        {
            VitalsBlock block;
            block.start = blocks.value(0).toLongLong();
            for(ModelVital vital : AllModelVitals)
            {
                block[vital] = toOptional(blocks.value(1 + int(vital)));
            }
            shift.blocks.push_back(block);
        }
    }

    QSqlQuery runs(database);
    runs.prepare(QStringLiteral(
        "SELECT at, probability, is_alert FROM run WHERE shift_id = ? ORDER BY at"
    ));
    runs.addBindValue(*shiftId);
    if(execute(runs))
    {
        while(runs.next())
        {
            shift.runs.push_back(
                {runs.value(0).toLongLong(), toOptional(runs.value(1)), runs.value(2).toBool()}
            );
        }
    }
    return shift;
}
