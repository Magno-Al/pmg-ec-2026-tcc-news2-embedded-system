#pragma once

#include <QFile>
#include <QList>
#include <QString>
#include <QStringList>

// Linhas de um CSV de tests/data, sem o cabeçalho; campos vazios ficam como texto vazio.
inline QList<QStringList> readCsvFixture(const QString& fileName)
{
    QFile file(QStringLiteral(MONITOR_NEWS2_SOURCE_DIR "/tests/data/") + fileName);
    QList<QStringList> rows;
    if(!file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return rows;
    }
    file.readLine();
    while(!file.atEnd())
    {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if(!line.isEmpty())
        {
            rows.append(line.split(QLatin1Char(',')));
        }
    }
    return rows;
}

inline QString modelFile(const QString& fileName)
{
    return QStringLiteral(MONITOR_NEWS2_SOURCE_DIR "/model/") + fileName;
}
