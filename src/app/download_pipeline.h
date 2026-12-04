#pragma once

#include "domain/catalog.h"

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

// Sequência de downloads de um jogo (catálogo, detalhes, imagens). Vive na
// thread de downloads (DownloadThread) do atualizador, um programa à parte
// (VxCardBinderUpdater), com base e rede próprias: nada dela roda no processo
// da janela. A janela recebe só os resultados, pelo canal local.
class DownloadPipeline : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

public slots:
    // Começa (ou recomeça) a atualização. Etapa em andamento ignora o pedido.
    virtual void start() = 0;
    // Cartas visíveis na tela: os detalhes delas vêm primeiro.
    virtual void prioritize(const QStringList &cardIds) { Q_UNUSED(cardIds) }

signals:
    // stage: etapa que mudou (ex.: "Catálogo", "Imagens"); uma linha de
    // progresso por etapa na janela do atualizador
    void statusChanged(const QString &stage, const QString &message);
    // Catálogo gravado: a janela recarrega a grade
    void catalogChanged();
    void raritiesUpdated(const QString &language, const QString &rarity, const QStringList &cardIds);
    void raritiesChecked(const QString &language);
    void cardDetailsSaved(const QList<vx::domain::Card> &cards);
    // Última etapa da sequência terminou
    void finished();

protected:
    // Repassa o statusChanged(QString) de um serviço como o desta etapa
    template <typename Sender, typename Signal>
    void forwardStatus(Sender *sender, Signal signal, const QString &stage)
    {
        connect(sender, signal, this, [this, stage](const QString &message) { emit statusChanged(stage, message); });
    }
};

// Nomes das etapas, comuns aos jogos
namespace stages {
inline QString catalog() { return QStringLiteral("Catálogo"); }
inline QString translations() { return QStringLiteral("Português"); }
inline QString details() { return QStringLiteral("Detalhes das cartas"); }
inline QString images() { return QStringLiteral("Imagens"); }
inline QString extraImages() { return QStringLiteral("Imagens de outras fontes"); }
} // namespace stages
