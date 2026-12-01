#include "infra/prediction/XgboostJsonPredictor.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <cmath>

namespace
{

// nomes dos sinais vitais no metadata.json, na ordem de ModelVital
constexpr std::array<const char*, ModelVitalCount> VitalNames = {
    "Resp", "O2Sat", "SBP", "HR", "Temp", "FiO2"
};

std::optional<QJsonObject> readJsonObject(const QString& path, QString& error)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly))
    {
        error = QStringLiteral("não abre %1: %2").arg(path, file.errorString());
        return std::nullopt;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if(!document.isObject())
    {
        error = QStringLiteral("JSON inválido em %1: %2").arg(path, parseError.errorString());
        return std::nullopt;
    }
    return document.object();
}

bool hasExpectedFeatureNames(const QJsonArray& names)
{
    if(names.size() != PredictionFeatureCount)
    {
        return false;
    }
    for(int index = 0; index < PredictionFeatureCount; ++index)
    {
        if(names[index].toString() != QLatin1String(PredictionFeatureNames[size_t(index)]))
        {
            return false;
        }
    }
    return true;
}

// base_score vem como texto, ex. "[5E-1]"
float baseScore(const QJsonObject& learnerParameters)
{
    QString text = learnerParameters.value(QStringLiteral("base_score")).toString();
    text.remove(QLatin1Char('[')).remove(QLatin1Char(']'));
    return text.toFloat();
}

}

std::unique_ptr<XgboostJsonPredictor> XgboostJsonPredictor::load(
    const QString& modelPath,
    const QString& metadataPath,
    QString& error
)
{
    const std::optional<QJsonObject> metadata = readJsonObject(metadataPath, error);
    if(!metadata)
    {
        return nullptr;
    }
    if(!hasExpectedFeatureNames(metadata->value(QStringLiteral("feature_names")).toArray()))
    {
        error = QStringLiteral("metadata.json com features diferentes das esperadas");
        return nullptr;
    }
    const std::optional<QJsonObject> model = readJsonObject(modelPath, error);
    if(!model)
    {
        return nullptr;
    }
    const QJsonObject learner = model->value(QStringLiteral("learner")).toObject();
    const QString objective =
        learner.value(QStringLiteral("objective")).toObject().value(QStringLiteral("name"))
            .toString();
    if(objective != QLatin1String("binary:logistic"))
    {
        error = QStringLiteral("objetivo %1 não suportado").arg(objective);
        return nullptr;
    }
    if(!hasExpectedFeatureNames(learner.value(QStringLiteral("feature_names")).toArray()))
    {
        error = QStringLiteral("modelo com features diferentes das esperadas");
        return nullptr;
    }

    std::unique_ptr<XgboostJsonPredictor> predictor(new XgboostJsonPredictor);
    const float base = baseScore(learner.value(QStringLiteral("learner_model_param")).toObject());
    if(base <= 0.0f || base >= 1.0f)
    {
        error = QStringLiteral("base_score fora de (0, 1)");
        return nullptr;
    }
    predictor->m_baseMargin = std::log(base / (1.0f - base));

    const QJsonArray trees = learner.value(QStringLiteral("gradient_booster")).toObject()
        .value(QStringLiteral("model")).toObject().value(QStringLiteral("trees")).toArray();
    for(const QJsonValue& treeValue : trees)
    {
        const QJsonObject tree = treeValue.toObject();
        const QJsonArray left = tree.value(QStringLiteral("left_children")).toArray();
        const QJsonArray right = tree.value(QStringLiteral("right_children")).toArray();
        const QJsonArray features = tree.value(QStringLiteral("split_indices")).toArray();
        const QJsonArray conditions = tree.value(QStringLiteral("split_conditions")).toArray();
        const QJsonArray defaultLeft = tree.value(QStringLiteral("default_left")).toArray();
        std::vector<Node> nodes(size_t(left.size()));
        for(int index = 0; index < left.size(); ++index)
        {
            Node& node = nodes[size_t(index)];
            node.left = left[index].toInt();
            node.right = right[index].toInt();
            node.feature = features[index].toInt();
            node.value = float(conditions[index].toDouble());
            node.isDefaultLeft = defaultLeft[index].toInt() != 0;
            const bool isLeaf = node.left < 0;
            if(!isLeaf && (node.feature < 0 || node.feature >= PredictionFeatureCount))
            {
                error = QStringLiteral("nó com feature %1 fora do vetor").arg(node.feature);
                return nullptr;
            }
        }
        predictor->m_trees.push_back(std::move(nodes));
    }
    if(predictor->m_trees.empty())
    {
        error = QStringLiteral("modelo sem árvores");
        return nullptr;
    }

    ModelContract& contract = predictor->m_contract;
    const QJsonObject ranges = metadata->value(QStringLiteral("plausible_ranges")).toObject();
    for(ModelVital vital : AllModelVitals)
    {
        const QJsonArray range =
            ranges.value(QLatin1String(VitalNames[size_t(vital)])).toArray();
        if(range.size() != 2)
        {
            error = QStringLiteral("metadata.json sem faixa plausível de %1")
                        .arg(QLatin1String(VitalNames[size_t(vital)]));
            return nullptr;
        }
        contract.plausibleRanges[size_t(vital)] = {range[0].toDouble(), range[1].toDouble()};
    }
    contract.roomAirInspiredOxygenFraction =
        metadata->value(QStringLiteral("room_air_fio2")).toDouble(0.21);
    contract.inspiredOxygenFillLimitHours =
        metadata->value(QStringLiteral("fio2_ffill_limit")).toInt(4);
    contract.alertThreshold = metadata->value(QStringLiteral("threshold")).toDouble(0.5);
    contract.horizonHours = metadata->value(QStringLiteral("horizon_hours")).toInt(6);
    return predictor;
}

double XgboostJsonPredictor::probability(const PredictionFeatures& features) const
{
    float margin = m_baseMargin;
    for(const std::vector<Node>& tree : m_trees)
    {
        int32_t index = 0;
        while(tree[size_t(index)].left >= 0)
        {
            const Node& node = tree[size_t(index)];
            const float value = features[size_t(node.feature)];
            if(std::isnan(value))
            {
                index = node.isDefaultLeft ? node.left : node.right;
            }
            else
            {
                index = value < node.value ? node.left : node.right;
            }
        }
        margin += tree[size_t(index)].value;
    }
    return 1.0f / (1.0f + std::exp(-margin));
}
