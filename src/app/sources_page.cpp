#include "sources_page.h"

#include <QDateTime>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QTableWidget>
#include <QTimeZone>
#include <QVBoxLayout>

namespace {

enum Column { PriorityColumn, SourceColumn, ProvidesColumn, LicenseColumn, CountColumn, FetchColumn, ColumnCount };

} // namespace

SourcesSnapshot SourcesSnapshot::from(const SourcesDescription &description)
{
    return {description.notice(), description.rows(), description.pending()};
}

SourcesPage::SourcesPage(bool hasSources, QWidget *parent)
    : QWidget(parent)
    , m_hasSources(hasSources)
    , m_table(new QTableWidget(this))
    , m_updateButton(new QPushButton(tr("Atualizar"), this))
    , m_pending(new QLabel(this))
    , m_notice(new QLabel(this))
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

    m_notice->setWordWrap(true);
    m_notice->setEnabled(false); // texto mais apagado

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(12);
    layout->addLayout(titleBar);
    layout->addWidget(intro);
    layout->addWidget(m_table, 1);
    layout->addWidget(m_pending);
    layout->addWidget(m_notice);
}

void SourcesPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (m_stale)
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

QString SourcesPage::formatNumber(int value)
{
    return QLocale().toString(value);
}

void SourcesPage::refresh()
{
    if (!m_hasSources)
        return;
    // Contar é caro: só para a página visível
    m_stale = !isVisible();
    if (m_stale)
        return;
    if (!m_updating)
        m_pending->setText(tr("Contando cartas e imagens..."));
    emit snapshotRequested();
}

void SourcesPage::showSnapshot(const SourcesSnapshot &snapshot)
{
    m_notice->setText(snapshot.notice);
    m_lastPending = snapshot.pending;
    const QList<SourceRow> &rows = snapshot.rows;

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
    if (m_updating || !m_hasSources)
        return;
    const QStringList &lines = m_lastPending;
    m_pending->setText(lines.isEmpty()
                           ? tr("Nada faltando: catálogo, detalhes e imagens completos.")
                           : tr("Faltando:\n") + lines.join(u'\n'));
}
