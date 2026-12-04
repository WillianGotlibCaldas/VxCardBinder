#pragma once

#include "foundation/libraries.h"

#include <QByteArray>
#include <QObject>
#include <QString>

#include <functional>
#include <memory>
#include <vector>

class GameServices;
class MainWindow;

// Uma biblioteca aberta: base própria, repositórios, imagens, módulo do jogo e
// a janela. Destruir a sessão fecha tudo, na ordem inversa da criação.
class LibrarySession
{
public:
    // Abre a base da biblioteca (criando-a, se for nova) e monta a janela.
    // Em caso de erro devolve nullptr e preenche error.
    static std::unique_ptr<LibrarySession> open(const vx::foundation::LibraryInfo &info, QString *error);
    ~LibrarySession();

    LibrarySession(const LibrarySession &) = delete;
    LibrarySession &operator=(const LibrarySession &) = delete;

    const vx::foundation::LibraryInfo &info() const;
    MainWindow *window() const;

    // Liga o módulo do jogo à janela e começa a atualização do catálogo.
    void start();

    // Fechar sem travar a janela: esconde a janela, desliga as threads dela e
    // pede que terminem. stopped é chamado (na thread da janela) quando as
    // duas terminarem; só então a sessão pode ser destruída sem esperar uma
    // leitura do catálogo em andamento.
    void stopAsync(std::function<void()> stopped);

private:
    struct Parts;
    explicit LibrarySession(std::unique_ptr<Parts> parts);
    std::unique_ptr<Parts> m_parts;
};

// Mantém uma biblioteca aberta por vez e troca entre elas pelo menu Arquivo,
// sem reiniciar o programa. A última escolha fica gravada nas configurações.
class LibrarySwitcher : public QObject
{
    Q_OBJECT

public:
    explicit LibrarySwitcher(QObject *parent = nullptr);
    ~LibrarySwitcher() override;

    // Biblioteca da última execução (ou a primeira da lista).
    static QString savedLibraryId();

    // Abre a biblioteca. Se outra estiver aberta, ela só é fechada depois que
    // a nova abrir; deck não salvo na atual pode cancelar a troca.
    // geometry: posição e tamanho da janela nova quando não há outra aberta
    // (vindo da tela inicial, a janela abre onde ela estava).
    bool switchTo(const QString &libraryId, const QByteArray &geometry = {});

    // Fecha a biblioteca aberta para voltar à tela inicial. Emite
    // homeRequested antes de fechar, para a tela inicial aparecer antes de a
    // janela da biblioteca sumir. false: o usuário cancelou (deck não salvo).
    bool goHome();

    LibrarySession *current() const { return m_session.get(); }
    // Sessões fechadas que ainda esperam as threads terminarem
    int closingCount() const { return int(m_closing.size()); }

signals:
    // A tela inicial deve aparecer; geometry é a da janela que vai fechar.
    void homeRequested(const QByteArray &geometry);

private:
    // Tira a sessão de cena sem travar: destruída quando as threads terminam
    void retire(std::unique_ptr<LibrarySession> session);
    // Reabrir uma biblioteca ainda fechando: espera ela terminar antes, pois
    // as conexões com a base têm o mesmo nome
    void finishClosing(const QString &libraryId);

    std::unique_ptr<LibrarySession> m_session;
    std::vector<std::unique_ptr<LibrarySession>> m_closing;
};
