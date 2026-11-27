#pragma once

#include "domain/catalog.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>

namespace vx::catalog_sources {
class TcgdexClient;
}
namespace vx::storage {
class CatalogRepository;
}

namespace vx::services {

// Busca o detalhe completo de cada carta (/cards/{id}) e grava no banco
// conforme chega (regras R2 e R3).
//   - Cartas visíveis na tela vêm primeiro (prioritize).
//   - O resto vem em segundo plano, devagar, e retoma na próxima abertura,
//     pois o que falta é lido do banco.
//   - Detalhe com mais de 30 dias é buscado de novo.
class CardDetailCollector : public QObject
{
    Q_OBJECT

public:
    static constexpr int kStaleDays = 30;

    CardDetailCollector(catalog_sources::TcgdexClient *client,
                        storage::CatalogRepository *repository,
                        QStringList languages,
                        QObject *parent = nullptr);

public slots:
    void prioritize(const QStringList &cardIds);
    void startBackground();

signals:
    void cardDetailsSaved(const QList<vx::domain::Card> &cards);
    void statusChanged(const QString &message);

private:
    void pump();
    void startRequest(const domain::Card &card);
    void flush();
    void refillBackground();
    QString key(const domain::Card &card) const { return domain::catalogKey(card.language, card.id); }

    catalog_sources::TcgdexClient *m_client;
    storage::CatalogRepository *m_repository;
    QStringList m_languages;

    QList<domain::Card> m_priority;
    QList<domain::Card> m_background;
    QSet<QString> m_inFlightKeys;
    QHash<QString, int> m_failures;
    int m_inFlight = 0;
    bool m_backgroundEnabled = false;
    bool m_backgroundDone = false;

    QList<domain::Card> m_buffer;
    QTimer m_flushTimer;
    QTimer m_pauseTimer;
    QTimer m_backoffTimer; // espera quando a fonte responde 429/503
    int m_backoffMs = 0;
    int m_savedTotal = 0;
};

} // namespace vx::services
