#pragma once

#include "foundation/libraries.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QPointer>
#include <QTimer>
#include <QWidget>

class QCheckBox;
class QGridLayout;
class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSystemTrayIcon;
class QVBoxLayout;
class UpdaterService;

// Progresso numérico tirado do texto de status ("Coleções: 12 de 80",
// "... 45% de 120 MB", "20 salvos nesta sessão, 300 pendentes").
struct StageProgress
{
    int value = 0;
    int maximum = 0; // 0: sem número (barra "ocupada")
    bool complete = false;

    static StageProgress parse(const QString &message);
};

// Janela de progresso do atualizador: uma caixa por biblioteca, uma linha por
// etapa (barra + último status) e o histórico. Fechar esconde na bandeja; a
// atualização continua.
class ProgressWindow : public QWidget
{
    Q_OBJECT

public:
    explicit ProgressWindow(UpdaterService *service, QWidget *parent = nullptr);
    ~ProgressWindow() override;

    // Configuração "Mostrar ao iniciar"
    static bool showOnStart();
    // Ao abrir pelo VxCardBinder: minimizada, sem tirar o foco do catálogo
    void showMinimizedWithoutFocus();
    void showAndRaise();

signals:
    void quitRequested();

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    struct StageRow
    {
        QLabel *name = nullptr;
        QProgressBar *bar = nullptr;
        QLabel *text = nullptr;
        QString message;
        QString logged;
        QElapsedTimer loggedAt;
        bool dirty = false;
    };
    struct LibraryBox
    {
        QString name;
        QLabel *state = nullptr;
        QGridLayout *grid = nullptr;
        QHash<QString, StageRow *> stages;
        bool running = false;
    };

    void addLibrary(const vx::foundation::LibraryInfo &info);
    void onStatus(const QString &libraryId, const QString &stage, const QString &message);
    void onRunning(const QString &libraryId, bool running);
    void flush();
    void updateSummary();
    void appendLog(const QString &line);
    StageRow *stageRow(LibraryBox &box, const QString &stage);

    UpdaterService *m_service;
    QVBoxLayout *m_libraries = nullptr;
    QLabel *m_summary = nullptr;
    QLabel *m_empty = nullptr;
    QPlainTextEdit *m_log = nullptr;
    QCheckBox *m_showOnStart = nullptr;
    QPushButton *m_updateButton = nullptr;
    QSystemTrayIcon *m_tray = nullptr;
    QHash<QString, LibraryBox> m_boxes;
    QTimer m_flush;
    bool m_quitting = false;
};
