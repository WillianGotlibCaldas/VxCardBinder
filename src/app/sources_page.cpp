#include "sources_page.h"

#include "storage/catalog_repository.h"
#include "storage/image_repository.h"

#include <QDateTime>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QTableWidget>
#include <QTimeZone>
#include <QVBoxLayout>

namespace {

// Detalhe mais velho que isto é buscado de novo (CardDetailCollector::kStaleDays)
constexpr int kDetailStaleDays = 30;

enum Column { PriorityColumn, SourceColumn, ProvidesColumn, LicenseColumn, CountColumn, FetchColumn, ColumnCount };

// Uma linha da tabela. `count` e `fetched` já vêm formatados.
struct SourceRow
{
    QString priority;
    QString name;
    QString url;
    QString provides;
    QString license;
    QString count;
    QString fetched;
};

QString number(int value)
{
    return QLocale().toString(value);
}

} // namespace

SourcesPage::SourcesPage(vx::storage::CatalogRepository *catalog, vx::storage::ImageRepository *images,
                         QWidget *parent)
    : QWidget(parent)
    , m_catalog(catalog)
    , m_images(images)
    , m_table(new QTableWidget(this))
    , m_updateButton(new QPushButton(tr("Atualizar"), this))
    , m_pending(new QLabel(this))
{
    auto *title = new QLabel(tr("Fontes de dados"), this);
    QFont titleFont = title->font();
    titleFont.setPointSize(titleFont.pointSize() + 8);
    titleFont.setBold(true);
    title->setFont(titleFont);

    // Atualizar: consulta as fontes e completa o que falta (coleções e cartas
    // novas, detalhes, imagens). O andamento aparece na barra de status.
    m_updateButton->setToolTip(tr("Consulta as fontes de novo e completa o que estiver faltando"));
    m_updateButton->setMinimumWidth(110);
    connect(m_updateButton, &QPushButton::clicked, this, [this] {
        setUpdating(true);
        emit updateRequested();
    });
    auto *titleBar = new QHBoxLayout;
    titleBar->addWidget(title);
    titleBar->addStretch();
    titleBar->addWidget(m_updateButton);

    m_pending->setWordWrap(true);
    m_pending->setTextFormat(Qt::PlainText);

    auto *intro = new QLabel(
        tr("De onde vêm as cartas, coleções e imagens do VxCardBinder. Para cada carta usa-se a fonte de "
           "menor número que a tenha; se ela não tiver imagem, a imagem vem da próxima fonte que tenha."),
        this);
    intro->setWordWrap(true);

    m_table->setColumnCount(ColumnCount);
    m_table->setHorizontalHeaderLabels(
        {tr("Ordem"), tr("Fonte"), tr("O que fornece"), tr("Licença"), tr("No VxCardBinder"), tr("Última busca")});
    m_table->verticalHeader()->setVisible(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionMode(QAbstractItemView::NoSelection);
    m_table->setFocusPolicy(Qt::NoFocus);
    m_table->setWordWrap(true);
    m_table->setAlternatingRowColors(true);
    QHeaderView *header = m_table->horizontalHeader();
    header->setSectionResizeMode(QHeaderView::ResizeToContents);
    header->setSectionResizeMode(ProvidesColumn, QHeaderView::Stretch);
    m_table->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);

    auto *notice = new QLabel(
        tr("Pokémon e os nomes e imagens das cartas pertencem à Nintendo, Creatures Inc. e GAME FREAK. "
           "O VxCardBinder não é afiliado a eles nem às fontes acima."),
        this);
    notice->setWordWrap(true);
    notice->setEnabled(false); // texto mais apagado

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(12);
    layout->addLayout(titleBar);
    layout->addWidget(intro);
    layout->addWidget(m_table, 1);
    layout->addWidget(m_pending);
    layout->addWidget(notice);

    refresh();
}

QString SourcesPage::formatFetchDate(const QString &utc)
{
    QDateTime when = QDateTime::fromString(utc, QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    if (!when.isValid())
        return QStringLiteral("—");
    when.setTimeZone(QTimeZone::UTC);
    return when.toLocalTime().toString(QStringLiteral("dd/MM/yyyy HH:mm"));
}

void SourcesPage::refresh()
{
    const vx::storage::CatalogRepository::SourceStatistics stats = m_catalog->sourceStatistics();
    const QHash<QString, int> images = m_images->countCardImagesBySource();

    // Cartas, coleções e imagens já baixadas de um idioma do catálogo
    auto catalogCount = [&](const QString &language, const QString &imageKey) {
        QString text = tr("%1 cartas, %2 coleções")
                           .arg(number(stats.cardsByLanguage.value(language)),
                                number(stats.setsByLanguage.value(language)));
        if (!imageKey.isEmpty())
            text += tr("\n%1 imagens baixadas").arg(number(images.value(imageKey)));
        return text;
    };

    // Pacote de imagens do TCG Pocket: versão e quantidade instaladas
    const QJsonObject pack = QJsonDocument::fromJson(m_catalog->sourceDocument(
        QStringLiteral("pocketdb-images"), QStringLiteral("en"), QStringLiteral("installed"), {})).object();
    const QDateTime packDate = m_catalog->sourceDocumentFetchedAt(
        QStringLiteral("pocketdb-images"), QStringLiteral("en"), QStringLiteral("installed"), {});
    const QString packCount = pack.isEmpty()
        ? tr("Ainda não instalado")
        : tr("Versão %1, %2 imagens instaladas")
              .arg(pack.value(u"tag").toString(), number(pack.value(u"images").toInt()));

    const QString tcgdexUrl = QStringLiteral("https://tcgdex.dev");
    const QString pocketDbUrl = QStringLiteral("https://github.com/flibustier/pokemon-tcg-pocket-database");
    const QList<SourceRow> rows = {
        {QStringLiteral("1"), tr("TCGdex (pt-br)"), tcgdexUrl,
         tr("Cartas e coleções do TCG Pocket em português, com imagens."), QStringLiteral("MIT"),
         catalogCount(QStringLiteral("pt-br"), QStringLiteral("tcgdex/pt-br")),
         formatFetchDate(stats.lastFetchByLanguage.value(QStringLiteral("pt-br")))},
        {QStringLiteral("2"), tr("Base comunitária do TCG Pocket"), pocketDbUrl,
         tr("Cartas, coleções e raridades do TCG Pocket em português, mais completa que o TCGdex."),
         QStringLiteral("MIT"), catalogCount(QStringLiteral("pt-pocketdb"), {}),
         formatFetchDate(stats.lastFetchByLanguage.value(QStringLiteral("pt-pocketdb")))},
        {QStringLiteral("3"), tr("TCGdex (pt)"), tcgdexUrl,
         tr("Cartas e coleções do TCG físico em português, com imagens, detalhes e acabamentos."),
         QStringLiteral("MIT"), catalogCount(QStringLiteral("pt"), QStringLiteral("tcgdex/pt")),
         formatFetchDate(stats.lastFetchByLanguage.value(QStringLiteral("pt")))},
        {QStringLiteral("4"), tr("TCGdex (en)"), tcgdexUrl,
         tr("Inglês, para o que falta em português. Também os preços do TCGplayer, usados para saber os "
            "acabamentos (B/F/RF) quando o TCGdex não os informa."),
         QStringLiteral("MIT"), catalogCount(QStringLiteral("en"), QStringLiteral("tcgdex/en")),
         formatFetchDate(stats.lastFetchByLanguage.value(QStringLiteral("en")))},
        {QStringLiteral("5"), tr("pokemontcg.io"), QStringLiteral("https://github.com/PokemonTCG/pokemon-tcg-data"),
         tr("Imagens (em inglês) de cartas físicas que o TCGdex não tem."), tr("Sem licença declarada"),
         tr("%1 cartas ligadas\n%2 imagens baixadas")
             .arg(number(stats.extraImagesBySource.value(QStringLiteral("pokemontcg"))),
                  number(images.value(QStringLiteral("pokemontcg/en"))
                         + images.value(QStringLiteral("scrydex/en")))),
         formatFetchDate(stats.lastDocumentBySource.value(QStringLiteral("pokemontcg")))},
        {QStringLiteral("6"), tr("Pacote de imagens do TCG Pocket"), pocketDbUrl + QStringLiteral("/releases"),
         tr("Imagens (em inglês) das cartas do TCG Pocket que nenhuma outra fonte tem. Baixado uma vez "
            "por versão da base comunitária."),
         QStringLiteral("MIT"), packCount,
         packDate.isValid() ? packDate.toLocalTime().toString(QStringLiteral("dd/MM/yyyy HH:mm"))
                            : QStringLiteral("—")},
    };

    m_table->clearContents();
    m_table->setRowCount(int(rows.size()));
    for (int r = 0; r < rows.size(); ++r) {
        const SourceRow &row = rows.at(r);
        auto *priority = new QTableWidgetItem(row.priority);
        priority->setTextAlignment(Qt::AlignCenter);
        m_table->setItem(r, PriorityColumn, priority);

        // Nome com o endereço da fonte, que abre no navegador
        auto *link = new QLabel(QStringLiteral("<a href=\"%1\">%2</a>").arg(row.url.toHtmlEscaped(),
                                                                            row.name.toHtmlEscaped()));
        link->setTextFormat(Qt::RichText);
        link->setOpenExternalLinks(true);
        link->setToolTip(row.url);
        link->setContentsMargins(6, 4, 6, 4);
        m_table->setCellWidget(r, SourceColumn, link);

        m_table->setItem(r, ProvidesColumn, new QTableWidgetItem(row.provides));
        m_table->setItem(r, LicenseColumn, new QTableWidgetItem(row.license));
        m_table->setItem(r, CountColumn, new QTableWidgetItem(row.count));
        m_table->setItem(r, FetchColumn, new QTableWidgetItem(row.fetched));
    }
    m_table->resizeRowsToContents();
    updatePending();
}

void SourcesPage::setUpdating(bool updating)
{
    m_updating = updating;
    m_updateButton->setEnabled(!updating);
    m_updateButton->setText(updating ? tr("Atualizando...") : tr("Atualizar"));
    if (updating)
        m_pending->setText(tr("Consultando as fontes... o andamento aparece na barra de status."));
    else
        refresh();
}

void SourcesPage::updatePending()
{
    if (m_updating)
        return;
    // Mesmos idiomas do TCGdex usados em main.cpp (regra R1)
    const QStringList tcgdexLanguages = {QStringLiteral("pt-br"), QStringLiteral("pt"), QStringLiteral("en")};
    int setsToSync = 0;
    for (const QString &language : tcgdexLanguages)
        setsToSync += int(m_catalog->setsNeedingCardSync(language).size());
    const int detailsMissing = m_catalog->countCardsNeedingDetail(tcgdexLanguages, kDetailStaleDays);
    const int withoutImage = m_catalog->countCardsWithoutAnyImage();

    QStringList lines;
    if (setsToSync > 0)
        lines << tr("• %1 coleções com cartas novas ou incompletas").arg(number(setsToSync));
    if (detailsMissing > 0)
        lines << tr("• %1 cartas sem o detalhe completo (raridade, acabamentos, preços)").arg(number(detailsMissing));
    if (withoutImage > 0)
        lines << tr("• %1 cartas sem imagem em nenhuma fonte").arg(number(withoutImage));
    m_pending->setText(lines.isEmpty()
                           ? tr("Nada faltando: catálogo, detalhes e imagens completos.")
                           : tr("Faltando:\n") + lines.join(u'\n'));
}
