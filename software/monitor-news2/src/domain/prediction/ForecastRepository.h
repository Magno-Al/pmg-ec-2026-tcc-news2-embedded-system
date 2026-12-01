#pragma once

#include "domain/prediction/HourlyVitals.h"

#include <QtGlobal>

#include <optional>
#include <vector>

struct ForecastRun
{
    qint64 at = 0;
    // vazio quando a hora não teve os dados que o modelo exige
    std::optional<double> probability;
    bool isAlert = false;
};

// O plantão em andamento, como gravado: o início, as horas já fechadas e as predições.
struct StoredShift
{
    qint64 startedAt = 0;
    std::vector<HourlyVitals> hours;
    std::vector<ForecastRun> runs;
};

// Persistência do que a predição precisa para continuar depois de um reinício do equipamento:
// o modelo usa a hora atual e a anterior, e perder as horas fechadas atrasaria a próxima
// predição em duas horas. Implementada em SQLite (infra).
class ForecastRepository
{
public:
    virtual ~ForecastRepository() = default;

    virtual void startShift(qint64 startedAt) = 0;
    virtual void finishShift() = 0;
    virtual void saveHour(const HourlyVitals& hour) = 0;
    virtual void saveRun(const ForecastRun& run) = 0;
    // o plantão iniciado e não finalizado, se houver
    virtual std::optional<StoredShift> openShift() const = 0;
};
