# VxCardBinder

Catálogo e fichário virtual de cartas colecionáveis (TCG: Pokémon, Magic, Yu-Gi-Oh e outros) para Windows.

> **Status:** planejamento. Ainda não há código.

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

## Documentação

- [Estrutura inicial (proposta)](docs/estrutura-inicial.md): domínio, camadas, pastas e ordem de implementação.
- [Análise do VxReader](docs/analise-vxreader.md): estudo de referência de um app Qt existente.
- [Regras do catálogo](docs/regras-catalogo.md): de onde vêm os dados das cartas (português primeiro, inglês como reserva).

## Licença

GPL v3. Veja [LICENSE](LICENSE).
