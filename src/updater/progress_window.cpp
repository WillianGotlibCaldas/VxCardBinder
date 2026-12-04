#include "progress_window.h"

#include "download_pipeline.h"
#include "updater_service.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QSettings>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTime>
#include <QVBoxLayout>

namespace {

const QString kShowOnStartKey = QStringLiteral("updater/showOnStart");
constexpr int kFlushMs = 250;
// Mesma etapa no histórico no máximo uma vez a cada tanto
constexpr int kLogIntervalMs = 1500;
constexpr int kMaxLogLines = 2000;

int toNumber(QString digits)
{
    digits.remove(u'.');
    return digits.toInt();
}

// Etapas que seguem em segundo plano enquanto a janela do catálogo está
// aberta: não ficam "concluídas" só porque a sequência terminou
bool isBackgroundStage(const QString &stage)
{
    return stage == stages::details() || stage == stages::images();
}

} // namespace

StageProgress StageProgress::parse(const QString &message)
{
    static const QRegularExpression percent(QStringLiteral(R"((\d+)\s*%)"));
    static const QRegularExpression ofTotal(QStringLiteral(R"((\d[\d.]*)\s+de\s+(\d[\d.]*))"));
    static const QRegularExpression queued(
        QStringLiteral(R"((\d[\d.]*)\s[^,]*,\s*(\d[\d.]*)\s+(?:na fila|pendentes))"));
    static const QRegularExpression done(QStringLiteral(R"(completa|completos|instaladas|ganharam)"),
                                         QRegularExpression::CaseInsensitiveOption);

    StageProgress progress;
    if (const QRegularExpressionMatch byPercent = percent.match(message); byPercent.hasMatch()) {
        progress.value = std::clamp(toNumber(byPercent.captured(1)), 0, 100);
        progress.maximum = 100;
    } else if (const QRegularExpressionMatch byTotal = ofTotal.match(message); byTotal.hasMatch()) {
        progress.maximum = toNumber(byTotal.captured(2));
        progress.value = std::clamp(toNumber(byTotal.captured(1)), 0, progress.maximum);
    } else if (const QRegularExpressionMatch byQueue = queued.match(message); byQueue.hasMatch()) {
        const int doneCount = toNumber(byQueue.captured(1));
        const int left = toNumber(byQueue.captured(2));
        progress.value = doneCount;
        progress.maximum = doneCount + left;
        progress.complete = left == 0;
    }
    if (done.match(message).hasMatch())
        progress.complete = true;
    if (progress.complete && progress.maximum == 0)
        progress.value = progress.maximum = 1;
    return progress;
}

ProgressWindow::ProgressWindow(UpdaterService *service, QWidget *parent)
    : QWidget(parent)
    , m_service(service)
{
    setWindowTitle(tr("VxCardBinder — Atualizador"));
    setWindowIcon(style()->standardIcon(QStyle::SP_BrowserReload));
    resize(620, 520);

    auto *layout = new QVBoxLayout(this);
    m_summary = new QLabel(tr("Aguardando o VxCardBinder..."), this);
    m_summary->setWordWrap(true);
    QFont summaryFont = m_summary->font();
    summaryFont.setBold(true);
    m_summary->setFont(summaryFont);
    layout->addWidget(m_summary);

    m_libraries = new QVBoxLayout;
    m_empty = new QLabel(tr("Nenhuma biblioteca aberta ainda."), this);
    m_libraries->addWidget(m_empty);
    layout->addLayout(m_libraries);

    layout->addWidget(new QLabel(tr("Histórico"), this));
    m_log = new QPlainTextEdit(this);
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(kMaxLogLines);
    m_log->setLineWrapMode(QPlainTextEdit::NoWrap);
    layout->addWidget(m_log, 1);

    auto *buttons = new QHBoxLayout;
    m_showOnStart = new QCheckBox(tr("Mostrar esta janela ao abrir o VxCardBinder"), this);
    m_showOnStart->setChecked(showOnStart());
    connect(m_showOnStart, &QCheckBox::toggled, this,
            [](bool checked) { QSettings().setValue(kShowOnStartKey, checked); });
    buttons->addWidget(m_showOnStart);
    buttons->addStretch();
    m_updateButton = new QPushButton(tr("Atualizar agora"), this);
    connect(m_updateButton, &QPushButton::clicked, m_service, &UpdaterService::updateAll);
    buttons->addWidget(m_updateButton);
    auto *hide = new QPushButton(tr("Ocultar"), this);
    connect(hide, &QPushButton::clicked, this, &QWidget::close);
    buttons->addWidget(hide);
    layout->addLayout(buttons);

    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        m_tray = new QSystemTrayIcon(windowIcon(), this);
        auto *menu = new QMenu(this);
        menu->addAction(tr("Mostrar progresso"), this, &ProgressWindow::showAndRaise);
        menu->addAction(tr("Atualizar agora"), m_service, &UpdaterService::updateAll);
        menu->addSeparator();
        menu->addAction(tr("Sair do atualizador"), this, [this] {
            m_quitting = true;
            emit quitRequested();
        });
        m_tray->setContextMenu(menu);
        connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
            if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick)
                showAndRaise();
        });
        m_tray->show();
    }

    connect(m_service, &UpdaterService::libraryOpened, this, &ProgressWindow::addLibrary);
    connect(m_service, &UpdaterService::statusChanged, this, &ProgressWindow::onStatus);
    connect(m_service, &UpdaterService::runningChanged, this, &ProgressWindow::onRunning);
    connect(m_service, &UpdaterService::showRequested, this, &ProgressWindow::showAndRaise);
    connect(m_service, &UpdaterService::clientsChanged, this, &ProgressWindow::updateSummary);

    // Status chegam aos montes (uma imagem por vez): a tela é redesenhada
    // poucas vezes por segundo
    m_flush.setInterval(kFlushMs);
    connect(&m_flush, &QTimer::timeout, this, &ProgressWindow::flush);
    m_flush.start();
    appendLog(tr("Atualizador iniciado."));
}

ProgressWindow::~ProgressWindow()
{
    for (LibraryBox &box : m_boxes)
        qDeleteAll(box.stages);
}

bool ProgressWindow::showOnStart()
{
    return QSettings().value(kShowOnStartKey, true).toBool();
}

void ProgressWindow::showMinimizedWithoutFocus()
{
    // Abre minimizada, sem roubar o foco da janela do catálogo; restaurada,
    // fica no canto inferior direito
    if (const QScreen *screen = QGuiApplication::primaryScreen()) {
        const QRect area = screen->availableGeometry();
        move(area.right() - width() - 24, area.bottom() - height() - 48);
    }
    // showMinimized() direto não basta: o Windows mostra normal a primeira
    // janela do processo. Mostra sem ativar e minimiza em seguida.
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    show();
    setWindowState(windowState() | Qt::WindowMinimized);
    setAttribute(Qt::WA_ShowWithoutActivating, false);
}

void ProgressWindow::showAndRaise()
{
    if (isMinimized())
        showNormal();
    show();
    raise();
    activateWindow();
}

void ProgressWindow::closeEvent(QCloseEvent *event)
{
    if (m_tray && !m_quitting) {
        // A atualização continua; o ícone na bandeja traz a janela de volta
        hide();
        event->ignore();
        return;
    }
    event->accept();
    if (!m_quitting) {
        m_quitting = true;
        emit quitRequested();
    }
}

void ProgressWindow::addLibrary(const vx::foundation::LibraryInfo &info)
{
    if (m_boxes.contains(info.id))
        return;
    m_empty->hide();
    auto *group = new QGroupBox(info.name, this);
    auto *grid = new QGridLayout(group);
    grid->setColumnStretch(2, 1);
    auto *state = new QLabel(tr("Começando..."), group);
    grid->addWidget(state, 0, 0, 1, 3);
    m_libraries->addWidget(group);

    LibraryBox box;
    box.name = info.name;
    box.state = state;
    box.grid = grid;
    m_boxes.insert(info.id, box);
    appendLog(tr("%1: atualização iniciada.").arg(info.name));
}

ProgressWindow::StageRow *ProgressWindow::stageRow(LibraryBox &box, const QString &stage)
{
    if (StageRow *row = box.stages.value(stage))
        return row;
    auto *row = new StageRow;
    QWidget *parent = box.state->parentWidget();
    row->name = new QLabel(stage, parent);
    row->bar = new QProgressBar(parent);
    row->bar->setFixedWidth(140);
    row->bar->setRange(0, 0);
    row->bar->setTextVisible(true);
    row->text = new QLabel(parent);
    row->text->setTextInteractionFlags(Qt::TextSelectableByMouse);
    row->text->setMinimumWidth(200);
    const int line = box.grid->rowCount();
    box.grid->addWidget(row->name, line, 0);
    box.grid->addWidget(row->bar, line, 1);
    box.grid->addWidget(row->text, line, 2);
    box.stages.insert(stage, row);
    return row;
}

void ProgressWindow::onStatus(const QString &libraryId, const QString &stage, const QString &message)
{
    auto it = m_boxes.find(libraryId);
    if (it == m_boxes.end())
        return;
    StageRow *row = stageRow(*it, stage);
    row->message = message;
    row->dirty = true;
}

void ProgressWindow::onRunning(const QString &libraryId, bool running)
{
    auto it = m_boxes.find(libraryId);
    if (it == m_boxes.end())
        return;
    LibraryBox &box = *it;
    box.running = running;
    // Barras sem número passam de "ocupada" para "concluído" (e vice-versa)
    for (auto stage = box.stages.cbegin(); stage != box.stages.cend(); ++stage)
        (*stage)->dirty = true;
    if (running) {
        box.state->setText(tr("Atualizando..."));
    } else {
        box.state->setText(tr("Catálogo em dia. Detalhes e imagens seguem em segundo plano enquanto o "
                              "VxCardBinder estiver aberto."));
        appendLog(tr("%1: sequência de atualização concluída.").arg(box.name));
    }
    flush();
    updateSummary();
}

void ProgressWindow::flush()
{
    for (auto box = m_boxes.begin(); box != m_boxes.end(); ++box) {
        for (auto it = box->stages.begin(); it != box->stages.end(); ++it) {
            StageRow *row = *it;
            if (!row->dirty)
                continue;
            row->dirty = false;
            StageProgress progress = StageProgress::parse(row->message);
            if (!box->running && !isBackgroundStage(it.key()) && progress.maximum == 0) {
                progress.complete = true;
                progress.value = progress.maximum = 1;
            }
            row->bar->setRange(0, progress.maximum);
            row->bar->setValue(progress.value);
            row->bar->setFormat(progress.maximum == 0 ? QString()
                                : progress.complete ? tr("concluído")
                                                    : QStringLiteral("%p%"));
            row->text->setText(row->message);
            row->text->setToolTip(row->message);

            const bool due = !row->loggedAt.isValid() || row->loggedAt.elapsed() >= kLogIntervalMs
                             || progress.complete;
            if (row->message != row->logged && due && !row->message.isEmpty()) {
                appendLog(QStringLiteral("%1 · %2: %3").arg(box->name, it.key(), row->message));
                row->logged = row->message;
                row->loggedAt.start();
            } else if (row->message != row->logged) {
                row->dirty = true; // fica para o próximo ciclo
            }
        }
    }
}

void ProgressWindow::updateSummary()
{
    QStringList running;
    for (const LibraryBox &box : std::as_const(m_boxes)) {
        if (box.running)
            running.append(box.name);
    }
    QString summary;
    if (!running.isEmpty())
        summary = tr("Atualizando: %1").arg(running.join(QStringLiteral(", ")));
    else if (m_boxes.isEmpty())
        summary = tr("Aguardando o VxCardBinder...");
    else
        summary = tr("Catálogo atualizado.");
    if (m_service->clientCount() == 0 && !m_boxes.isEmpty())
        summary += tr(" O VxCardBinder está fechado: o atualizador fecha sozinho ao terminar.");
    m_summary->setText(summary);
    m_updateButton->setEnabled(running.size() < m_boxes.size());
    if (m_tray)
        m_tray->setToolTip(tr("VxCardBinder — Atualizador\n%1").arg(summary));
}

void ProgressWindow::appendLog(const QString &line)
{
    m_log->appendPlainText(QStringLiteral("[%1] %2").arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss")),
                                                          line));
}
