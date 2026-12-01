#pragma once

#include "domain/prediction/DeteriorationPredictor.h"

#include <QString>

#include <cstdint>
#include <memory>
#include <vector>

// Inferência do XGBoost exportado pelo machine_learning (edge/model/xgb_news2.json e
// metadata.json) direto em C++, sem Python nem a biblioteca xgboost no equipamento. O modelo é
// um gbtree binary:logistic: a margem é a soma das folhas de cada árvore mais a margem do
// base_score, e a probabilidade é a sigmoide dela. Em cada nó, x < limiar vai para a esquerda.
// A conta é feita em float, como no XGBoost, para dar a mesma probabilidade.
class XgboostJsonPredictor : public DeteriorationPredictor
{
public:
    // nulo, com o motivo em error, se os arquivos não abrem ou não são o modelo esperado
    // (objetivo, número e ordem das features)
    static std::unique_ptr<XgboostJsonPredictor> load(
        const QString& modelPath,
        const QString& metadataPath,
        QString& error
    );

    const ModelContract& contract() const override { return m_contract; }
    double probability(const PredictionFeatures& features) const override;

    int treeCount() const { return int(m_trees.size()); }

private:
    struct Node
    {
        int32_t left = -1;
        int32_t right = -1;
        int32_t feature = 0;
        // limiar nos nós internos; valor da folha nas folhas
        float value = 0.0f;
        bool isDefaultLeft = false;
    };

    XgboostJsonPredictor() = default;

    std::vector<std::vector<Node>> m_trees;
    float m_baseMargin = 0.0f;
    ModelContract m_contract;
};
