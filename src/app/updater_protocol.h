#pragma once

#include "domain/catalog.h"

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>

class QIODevice;

// Canal local entre a janela (VxCardBinder) e o atualizador
// (VxCardBinderUpdater). Cada mensagem é um objeto JSON compacto numa linha.
//
// Janela -> atualizador ("cmd"):
//   hello      {library}            abre/atualiza a biblioteca e assina os eventos
//   update     {library}            "Atualizar" (Fontes de dados)
//   prioritize {library, ids}       cartas visíveis: detalhes primeiro
//   show       {}                   mostra a janela de progresso
// Atualizador -> janela ("event"), sempre com {library}:
//   state            {running}      sequência em andamento ou terminada
//   status           {stage, text}  progresso de uma etapa
//   catalogChanged   {}
//   raritiesUpdated  {language, rarity, ids}
//   raritiesChecked  {language}
//   cardDetails      {cards}        só os campos que a grade mostra
namespace updater {

// Nome do canal: um por pasta de dados (testes usam pastas próprias)
QString serverName();
// Caminho do executável do atualizador, ao lado do programa
QString executablePath();
// Argumento: biblioteca a atualizar já na abertura
inline constexpr char kLibraryOption[] = "library";
// Argumento: abre com a janela de progresso visível
inline constexpr char kShowOption[] = "show";

QByteArray encode(const QJsonObject &message);
// Lê as linhas completas já recebidas. Linhas inválidas são ignoradas.
QList<QJsonObject> readMessages(QIODevice *device);

// Cartas com detalhes novos, sem o JSON de origem (as variantes vão prontas)
QJsonArray cardsToJson(const QList<vx::domain::Card> &cards);
QList<vx::domain::Card> cardsFromJson(const QJsonArray &array);

QJsonArray toJson(const QStringList &values);
QStringList toStringList(const QJsonArray &array);

} // namespace updater
