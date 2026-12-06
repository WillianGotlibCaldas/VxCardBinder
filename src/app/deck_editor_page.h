#pragma once

#include "analysis/deck_recommender.h"
#include "domain/deck.h"

#include <QHash>
#include <QList>
#include <QWidget>

#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListView;
class QModelIndex;
class QProgressBar;
class QPushButton;
class QSlider;
class QTimer;
class QToolButton;

namespace vx::storage {
class DeckRepository;
}
namespace vx::ui {
class CardDelegate;
class CardListModel;
class DeckAnalysisView;
class DeckCardProxy;
class DeckContents;
class ImageCache;
}

// Montagem de um deck:
//   topo                : voltar, nome do deck, tamanho das cartas e "Salvar"
//   esquerda, em cima   : cartas no deck (contador [-] [+] em cada uma)
//   esquerda, embaixo   : cartas da coleção; clique coloca uma cópia no deck
//   direita (abas)      : Resumo (estatísticas e regras do formato),
//                         Avaliação, Simulação e Sugestões (DeckAnalysisView)
// Nada é salvo sozinho: "Salvar" (Ctrl+S) grava nome e cartas. Ao sair com
// alterações pendentes, pergunta se quer salvar.
class DeckEditorPage : public QWidget
{
    Q_OBJECT

public:
    // Resposta à pergunta "salvar antes de sair?"
    enum class LeaveChoice { Save, Discard, Cancel };

    DeckEditorPage(vx::storage::DeckRepository *decks, vx::ui::CardListModel *cards, vx::ui::ImageCache *images,
                   QWidget *parent = nullptr);

    // `created`: deck novo; o nome fica selecionado para digitar
    void openDeck(qint64 deckId, bool created);

    // Tipos das cartas (categoria, estágio, legalidade...), lidos do JSON de
    // todas as cartas pela thread de leitura (CatalogLoader). Depois da
    // primeira chamada, abrir um deck não lê mais a base na thread da janela
    // (segundos em Magic). Sem chamada (testes), openDeck lê na hora.
    void setCardTypes(const vx::domain::DeckCardTypes &types);

    bool hasUnsavedChanges() const { return m_dirty; }
    // Grava nome e cartas; false se der erro (as alterações continuam pendentes)
    bool save();
    // Antes de sair da tela: sem alterações, true. Com alterações, pergunta;
    // true se pode sair (salvou ou descartou), false se cancelou.
    bool confirmLeave();

    // Tamanho das cartas nas duas grades, em % do tamanho normal
    static constexpr int kMinCardScale = 40;
    static constexpr int kMaxCardScale = 130;
    static constexpr int kDefaultCardScale = 70;
    void setCardScale(int percent);
    int cardScale() const;

    // Troca a caixa de diálogo da pergunta (testes)
    void setLeavePrompt(std::function<LeaveChoice()> prompt) { m_leavePrompt = std::move(prompt); }

signals:
    void backRequested();
    void statusMessage(const QString &message);

protected:
    // Ctrl + roda do mouse sobre as cartas muda o tamanho
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QWidget *createHeader();
    QWidget *createStatsPanel();
    QWidget *createCollectionBar();
    QWidget *createIconFilterBar(QWidget *parent);
    void updateIconFilters(); // botões marcados -> filtros da coleção
    // Símbolos de Magic baixados: troca o desenho próprio pelo símbolo
    void refreshIconFilters();
    // Magic: ícone do tipo de carta nas linhas das estatísticas
    void refreshStatIcons();
    void setCollectionNewestFirst(bool newest); // ordem da coleção + texto do botão
    void addFromCollection(const QModelIndex &index);
    void step(const QModelIndex &index, int delta);
    void addCard(const QModelIndex &catalogIndex);
    // Lê na hora o tipo das cartas que a leitura completa ainda não trouxe
    void ensureCardTypes(const QStringList &cardIds);
    void updateStats();
    // Cartas do deck para a análise (cópias dos acabamentos somadas)
    QList<vx::analysis::DeckEntry> deckEntries() const;
    // Cartas do catálogo que podem ser sugeridas (montada sob demanda)
    const QList<vx::analysis::Candidate> &suggestionCandidates();
    void setDirty(bool dirty);
    void showNotice(const QString &text);
    LeaveChoice askToSave();

    vx::storage::DeckRepository *m_decks;
    vx::ui::CardListModel *m_cards;
    vx::ui::DeckContents *m_contents;
    vx::ui::DeckCardProxy *m_deckProxy;
    vx::ui::DeckCardProxy *m_collectionProxy;
    qint64 m_deckId = 0;
    bool m_dirty = false; // nome ou cartas mudaram e ainda não foram salvos
    // Tipos vindos da thread de leitura (setCardTypes)
    vx::domain::DeckCardTypes m_cardTypes;
    bool m_cardTypesFromLoader = false;
    QString m_savedName;
    std::function<LeaveChoice()> m_leavePrompt;

    QLineEdit *m_nameEdit = nullptr;
    QSlider *m_scaleSlider = nullptr;
    QLabel *m_scaleValue = nullptr;
    QPushButton *m_saveButton = nullptr;
    QLabel *m_unsavedLabel = nullptr;
    QListView *m_deckView = nullptr;
    QListView *m_collectionView = nullptr;
    vx::ui::CardDelegate *m_deckDelegate = nullptr;
    vx::ui::CardDelegate *m_collectionDelegate = nullptr;
    QLabel *m_emptyDeckHint = nullptr;
    QComboBox *m_formatBox = nullptr;
    vx::domain::DeckFormat m_savedFormat = vx::domain::DeckFormat::Standard;
    QLabel *m_totalLabel = nullptr;
    QProgressBar *m_totalBar = nullptr;
    QLabel *m_statusLabel = nullptr;   // "Deck válido" / "Deck incompleto"
    QLabel *m_problemsLabel = nullptr; // o que falta para o deck valer
    QHash<QString, QLabel *> m_statValues;     // valor de cada linha, por chave
    QHash<QString, QList<QWidget *>> m_statRows; // bolinha, nome e valor
    QLabel *m_notice = nullptr;
    QLabel *m_collectionCount = nullptr;
    QLineEdit *m_search = nullptr;
    // Filtros por ícone da coleção: tipos elementais e grupos (marcáveis)
    QList<QToolButton *> m_elementButtons;
    QList<QToolButton *> m_kindButtons;
    vx::ui::ImageCache *m_images = nullptr;
    QToolButton *m_clearFilters = nullptr;
    QToolButton *m_orderButton = nullptr; // mais antigas / mais novas primeiro
    QCheckBox *m_showAll = nullptr;
    QCheckBox *m_onlyFormat = nullptr;
    QTimer *m_noticeTimer = nullptr;

    // Painel de análise (Resumo, Avaliação, Simulação, Sugestões)
    vx::ui::DeckAnalysisView *m_analysisView = nullptr;
    QList<vx::analysis::Candidate> m_candidates;
    QHash<QString, QString> m_candidateNames; // id -> nome (coocorrência)
    bool m_candidatesValid = false;
};
