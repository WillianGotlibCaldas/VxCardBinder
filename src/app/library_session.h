#pragma once

#include "foundation/libraries.h"

#include <QObject>
#include <QString>

#include <memory>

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

private:
    struct Parts;
    explicit LibrarySession(std::unique_ptr<Parts> parts);
    std::unique_ptr<Parts> m_parts;
};

// Mantém uma biblioteca aberta por vez e troca entre elas pelo menu Arquivo,
// sem reiniciar o programa. A última escolha fica gravada nas configurações.
class LibrarySwitcher : public QObject
{
public:
    explicit LibrarySwitcher(QObject *parent = nullptr);
    ~LibrarySwitcher() override;

    // Biblioteca da última execução (ou a primeira da lista).
    static QString savedLibraryId();

    // Abre a biblioteca. Se outra estiver aberta, ela só é fechada depois que
    // a nova abrir; deck não salvo na atual pode cancelar a troca.
    bool switchTo(const QString &libraryId);

    LibrarySession *current() const { return m_session.get(); }

private:
    std::unique_ptr<LibrarySession> m_session;
};
