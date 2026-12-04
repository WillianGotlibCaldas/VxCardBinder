# VxCardBinder

Catálogo e fichário virtual de cartas colecionáveis (TCG: Pokémon, Magic, Yu-Gi-Oh e outros) para Windows.

> **Status:** em desenvolvimento. Bibliotecas de Pokémon e Magic: The Gathering,
> cada uma com base própria; troca em **Arquivo › Biblioteca**.

## Ideia

- Catálogo de cartas por jogo e por coleção/expansão.
- Registro das cartas que você possui: quantidade, idioma, condição, foil, preço pago.
- Fichários virtuais com páginas e bolsos, como um álbum físico.
- Lista de desejos.

## Tecnologia

| Item | Escolha |
|---|---|
| Linguagem | C++20 |
| Framework | Qt 6 (Widgets + QML) |
| Build | CMake + Ninja + MSVC 2022 |
| Banco de dados | SQLite local |
| Testes | Qt Test + CTest |
| Plataforma | Windows x64 |

## Instalador (Windows)

Requisitos: Qt 6.12 (MSVC 2022 64-bit) em `C:\Qt`, Visual Studio com MSVC e
[Inno Setup 6](https://jrsoftware.org/isdl.php).

```bat
ci\win\create_installer.cmd [numero_do_build]
```

O script compila o preset `release`, junta o Qt com o `windeployqt`, inclui o
Visual C++ Redistributable e gera `ci\win\Output\VxCardBinder-v<versão>.<build>-win64.exe`.
A versão vem do arquivo [VERSION](VERSION). O instalador fica em português e
inglês, cria atalho no Menu Iniciar (e, se escolhido, na Área de Trabalho),
substitui uma versão anterior e nunca apaga a coleção, os decks ou as imagens
do usuário (`%APPDATA%\VxCardBinder` e `%LOCALAPPDATA%\VxCardBinder`).

O ícone (`src/app/VxCardBinder.ico`) é gerado por `ci\win\gerar_icone.ps1`.

## Documentação

- [Estrutura inicial (proposta)](docs/estrutura-inicial.md): domínio, camadas, pastas e ordem de implementação.
- [Análise do VxReader](docs/analise-vxreader.md): estudo de referência de um app Qt existente.
- [Regras do catálogo](docs/regras-catalogo.md): de onde vêm os dados das cartas (português primeiro, inglês como reserva).

## Licença

GPL v3. Veja [LICENSE](LICENSE).
