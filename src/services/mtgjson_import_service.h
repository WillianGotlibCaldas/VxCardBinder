#pragma once

#include "catalog_sources/mtgjson_client.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QStringList>

namespace vx::storage {
class CatalogRepository;
}

namespace vx::services {

// Completa o português de Magic com o MTGJSON (regra R1), depois da Scryfall:
//   1. Lista de coleções (SetList.json), renovada a cada kSetListDays dias:
//      nomes das coleções em português e quais foram impressas em português.
//   2. Para cada coleção impressa em português em que a Scryfall tem menos
//      cartas em português que na impressão padrão, baixa o arquivo da
//      coleção uma vez e grava nomes e tipos em português.
// Grava no idioma kLanguage ("pt-mtgjson"), sem imagens: a imagem vem do
// próximo idioma que a tenha.
class MtgjsonImportService : public QObject
{
    Q_OBJECT

public:
    static const QString kLanguage;
    static constexpr int kSetListDays = 7;

    MtgjsonImportService(catalog_sources::MtgjsonClient *client, storage::CatalogRepository *repository,
                         QObject *parent = nullptr);

    bool isRunning() const { return m_running; }

    // Coleções que precisam do arquivo do MTGJSON. Pública para teste.
    // `ptCounts`/`defaultCounts`: cartas por coleção da Scryfall (pt e en)
    static QStringList setsToImport(const QList<catalog_sources::MtgjsonSetInfo> &sets,
                                    const QHash<QString, int> &ptCounts,
                                    const QHash<QString, int> &defaultCounts, const QStringList &alreadyImported);

public slots:
    void start();

signals:
    void statusChanged(const QString &message);
    void catalogChanged();
    void finished(bool ok, const QString &summary);

private:
    void onSetList(const QList<catalog_sources::MtgjsonSetInfo> &sets);
    void saveSetNames();
    void nextSet();
    void onSet(const QString &code, const QByteArray &body, const QString &error);
    void finish();

    catalog_sources::MtgjsonClient *m_client;
    storage::CatalogRepository *m_repository;
    bool m_running = false;
    QString m_version;
    QList<catalog_sources::MtgjsonSetInfo> m_sets;
    QStringList m_pending;
    int m_total = 0;
    int m_done = 0;
    int m_cards = 0;
    int m_failures = 0;
    QElapsedTimer m_sinceNotify;
};

} // namespace vx::services
