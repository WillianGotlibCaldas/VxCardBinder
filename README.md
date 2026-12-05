# VxCardBinder

**Catálogo, coleção e montagem de decks de cartas colecionáveis para Windows,
em português e sem depender de conta ou servidor.**

O VxCardBinder baixa o catálogo oficial de cartas de cada jogo, guarda tudo no
seu computador e deixa você registrar as cartas que possui, montar decks e
avaliar esses decks com análises e simulações feitas localmente.

Jogos suportados hoje: **Pokémon TCG** (físico e TCG Pocket) e
**Magic: The Gathering**.

> Versão atual: **1.1.0** — [baixar o instalador](https://github.com/WillianGotlibCaldas/VxCardBinder/releases/latest)
> · veja as [Novidades](CHANGELOG.md).

## Funcionalidades

### Catálogo em português
- Cartas, coleções e imagens em português sempre que existirem, com o inglês
  como reserva para o que ainda não foi traduzido.
- Busca por nome em português ou em inglês, sem diferenciar acentos.
- Exibição em galeria ou em lista, com símbolos de coleção, mana, tipo e raridade.
- Atualização do catálogo e das imagens em segundo plano, por um programa
  separado, sem travar a janela principal.

### Coleção
- Registro das cartas que você possui, com a quantidade por acabamento.
- Telas **Minha coleção** e **Editar Coleção**.
- Biblioteca de imagens própria, guardada aos poucos conforme é baixada.

### Decks
- Lista e editor de decks com as regras de montagem de cada jogo
  (formatos e cores do Magic; regras do Pokémon TCG).
- Painel de análise com quatro abas:
  - **Resumo**: estatísticas e composição do deck.
  - **Avaliação**: nota geral e por aspecto, curva de mana, fontes de cada cor,
    probabilidades da mão inicial e pontos fortes e fracos com sugestões do que fazer.
  - **Simulação**: o deck é jogado sozinho milhares de vezes para medir
    mulligans, mana travada, excesso de terrenos e o turno em que consegue atacar.
  - **Sugestões**: cartas que completam linhas de evolução, Energia ou cores
    que faltam, seguem o tema ou a tribo do deck e aparecem junto nos seus
    outros decks. Um clique adiciona a carta.
- Toda a análise roda no seu computador: sem IA e sem internet.

### Uma biblioteca por jogo
- Cada jogo tem sua própria coleção, decks e imagens.
- Tela inicial com um card por jogo, mostrando quantos decks e cartas você tem.
- Troca de jogo em **Arquivo › Biblioteca**, sem reiniciar o programa.

## Fontes de dados

| Jogo | Fontes |
|---|---|
| Pokémon TCG | [TCGdex](https://tcgdex.dev), [pokemon-tcg-data](https://github.com/PokemonTCG/pokemon-tcg-data), [pokemon-tcg-pocket-database](https://github.com/flibustier/pokemon-tcg-pocket-database) |
| Magic: The Gathering | [Scryfall](https://scryfall.com) (cartas e imagens) e [MTGJSON](https://mtgjson.com) (nomes em português) |

As regras de prioridade entre fontes e idiomas estão em
[Regras do catálogo](docs/regras-catalogo.md).

## Instalação

Baixe o instalador `VxCardBinder-v<versão>.<build>-win64.exe` da
[página de Releases](https://github.com/WillianGotlibCaldas/VxCardBinder/releases/latest)
e execute.
O instalador está em português e inglês, cria atalho no Menu Iniciar (e,
se escolhido, na Área de Trabalho) e atualiza uma versão anterior sem apagar
a coleção, os decks ou as imagens do usuário.

O catálogo e as imagens das cartas de cada jogo já vêm no instalador. O
programa abre pronto para usar, sem baixar a biblioteca inteira. A
atualização busca só o que saiu depois.

Os dados ficam em duas pastas:

- `%APPDATA%\VxCardBinder\<jogo>\user.db`: coleção e decks.
- `%LOCALAPPDATA%\VxCardBinder\<jogo>\`: catálogo (`catalog.db`) e imagens
  baixadas depois da instalação.

## Tecnologia

| Item | Escolha |
|---|---|
| Linguagem | C++20 |
| Framework | Qt 6 (Widgets, Network, Sql, Svg) |
| Build | CMake + Ninja + MSVC 2022 |
| Banco de dados | SQLite local |
| Testes | Qt Test + CTest |
| Plataforma | Windows x64 |

## Compilar a partir do código

Requisitos: Qt 6.12 (MSVC 2022 64-bit) em `C:\Qt` e Visual Studio com MSVC.
Os presets de build estão em [CMakePresets.json](CMakePresets.json).

### Gerar o instalador

Requer também o [Inno Setup 6](https://jrsoftware.org/isdl.php).

```bat
ci\win\create_installer.cmd [numero_do_build] [semente]
```

O script compila o preset `release`, junta o Qt com o `windeployqt`, inclui o
Visual C++ Redistributable e gera
`ci\win\Output\VxCardBinder-v<versão>.<build>-win64.exe`.
A versão vem do arquivo [VERSION](VERSION).

A semente de cada jogo (`ci\win\installer_contents\seed\<jogo>\catalog.db` e
`images.pack`) é gerada pelo `VxSeedBuilder` a partir da biblioteca do
computador que monta o instalador. A ferramenta baixa as imagens que faltam e
as converte para WebP. Ela roda quando a semente falta ou com o argumento
`semente`. A primeira vez leva horas, e as seguintes só baixam o que é novo.
Para rodar só a ferramenta:

```bat
build\release\bin\VxSeedBuilder.exe ci\win\installer_contents\seed [jogo...] [--paralelo N] [--sem-download]
```

O ícone (`src/app/VxCardBinder.ico`) é gerado por `ci\win\gerar_icone.ps1`.

## Documentação

- [Estrutura inicial](docs/estrutura-inicial.md): domínio, camadas, pastas e ordem de implementação.
- [Regras do catálogo](docs/regras-catalogo.md): de onde vêm os dados das cartas e onde ficam guardados.
- [Análise do VxReader](docs/analise-vxreader.md): estudo de referência de um app Qt existente.

## Licença

GPL v3. Veja [LICENSE](LICENSE).

Pokémon e Magic: The Gathering são marcas de seus respectivos donos. O
VxCardBinder é um projeto independente, sem vínculo com eles.
