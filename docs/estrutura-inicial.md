# VxCardBinder — Estrutura inicial (proposta)

Status: **rascunho para discussão**. Nenhum código foi criado ainda.

## 1. Decisões tomadas

| Tema | Decisão |
|---|---|
| Propósito | Catálogo e fichário virtual de cartas colecionáveis (TCG: Pokémon, Magic, Yu-Gi-Oh etc.) |
| Linguagem | C++20 |
| Framework | Qt 6 (versão LTS mais recente disponível) |
| Plataforma | Só Windows (x64). Qt permite abrir para Linux/macOS no futuro |
| Interface | Widgets (janela, menus, diálogos) + QML (grade de cartas e páginas do fichário) |
| Executáveis | Um app só. O núcleo fica separado da interface |
| Build | CMake + Ninja + MSVC 2022 |
| Banco de dados | SQLite local via `QtSql` |
| Licença | GPL v3 |
| Repositório | GitHub `WillianGotlibCaldas/VxCardBinder` (privado), branch `Master` |
| Planejamento | ClickUp |

Referência de estudo: [analise-vxreader.md](analise-vxreader.md). A estrutura abaixo foi pensada do zero para este projeto.

---

## 2. Conceitos do domínio

Antes da estrutura de pastas, os "objetos" que o programa manipula:

| Conceito | O que é |
|---|---|
| **Jogo** (`Game`) | O TCG: Pokémon, Magic, Yu-Gi-Oh. Define regras de raridade, numeração etc. |
| **Coleção/Expansão** (`Set`) | Um lançamento do jogo (ex.: "Scarlet & Violet — 151"), com lista de cartas |
| **Carta** (`Card`) | A carta de catálogo: nome, número, raridade, imagem, tipo |
| **Exemplar** (`OwnedCard`) | Uma carta que o usuário possui: quantidade, idioma, condição, foil, preço pago |
| **Fichário** (`Binder`) | O álbum virtual do usuário |
| **Página** (`BinderPage`) | Uma página do fichário, com grade de bolsos (3×3, 4×3...) |
| **Bolso** (`Slot`) | Uma posição na página; vazio ou com um exemplar |
| **Lista de desejos** (`Wishlist`) | Cartas que o usuário quer obter |

Essa separação entre **Carta** (catálogo) e **Exemplar** (posse) é a base do modelo de dados.

---

## 3. Camadas

Cada camada só conhece as de baixo. A interface nunca fala direto com o banco.

```
 ┌─────────────────────────────────────────────┐
 │ app        main.cpp, janela principal        │  executável
 ├─────────────────────────────────────────────┤
 │ ui         Widgets + QML, view models         │  depende de Qt Widgets/Quick
 ├─────────────────────────────────────────────┤
 │ services   casos de uso: adicionar carta,     │  sem GUI
 │            montar fichário, importar catálogo │
 ├──────────────────────┬──────────────────────┤
 │ storage              │ catalog_sources       │  sem GUI
 │ SQLite, migrações,   │ importadores de       │
 │ repositórios         │ catálogo (arquivo/API)│
 ├──────────────────────┴──────────────────────┤
 │ domain     tipos puros: Card, Binder, Slot... │  só QtCore
 ├─────────────────────────────────────────────┤
 │ foundation versão, caminhos, log, utilidades  │  só QtCore
 └─────────────────────────────────────────────┘
```

Regras:
- `domain` e `foundation` não dependem de nada além de `QtCore`. São fáceis de testar.
- `storage` traduz `domain` ↔ SQLite. Nenhuma SQL fora dele.
- `services` orquestra regras de negócio. É o que a interface chama.
- `ui` não contém regra de negócio, só apresentação.

---

## 4. Estrutura de pastas proposta

```
VxCardBinder/
├── CMakeLists.txt            # raiz: projeto, versão, Qt, add_subdirectory
├── CMakePresets.json         # presets de configuração (debug/release)
├── VERSION                   # versão única (semver)
├── CHANGELOG.md
├── README.md
├── LICENSE                   # GPL v3
├── .clang-format
├── .editorconfig
├── .gitignore
│
├── cmake/                    # funções CMake próprias (opções de compilador, deploy)
│
├── src/
│   ├── foundation/           # lib estática
│   ├── domain/               # lib estática
│   ├── storage/              # lib estática
│   │   └── migrations/       #   scripts SQL numerados (001_inicial.sql, ...)
│   ├── catalog_sources/      # lib estática
│   ├── services/             # lib estática
│   ├── ui/                   # lib estática
│   │   ├── widgets/          #   janelas e diálogos
│   │   ├── qml/              #   telas QML (grade, fichário)
│   │   └── viewmodels/       #   ponte C++ ↔ QML
│   └── app/                  # executável VxCardBinder.exe
│
├── resources/
│   ├── icons/                # SVG
│   ├── themes/               # temas claro/escuro
│   └── translations/         # .ts (pt_BR primeiro)
│
├── tests/                    # um teste por camada/assunto (Qt Test)
│   ├── domain/
│   ├── storage/
│   └── services/
│
├── installer/                # script do instalador Windows
├── scripts/                  # formatação, deploy local
├── docs/                     # documentação (este arquivo)
└── .github/workflows/        # CI
```

Diferenças em relação ao VxReader, de propósito:
- Todo código próprio fica em `src/`, separado de recursos, testes e instalador.
- Uma pasta por **camada**, e não por app, porque há um app só.
- Migrações do banco em arquivos SQL versionados, desde a primeira versão.
- `CMakePresets.json` para não precisar lembrar os parâmetros de build.

---

## 5. Dados e arquivos do usuário

| Item | Local proposto |
|---|---|
| Banco SQLite | `%APPDATA%\VxCardBinder\<jogo>\collection.db` |
| Biblioteca de imagens das cartas | `%LOCALAPPDATA%\VxCardBinder\<jogo>\library\images\` |
| Downloads das fontes | `%LOCALAPPDATA%\VxCardBinder\<jogo>\downloads\` |
| Configurações | `QSettings` em formato INI, em `%APPDATA%\VxCardBinder\` |
| Log | `%LOCALAPPDATA%\VxCardBinder\logs\` |

Separar `APPDATA` (dados do usuário, importantes) de `LOCALAPPDATA` (cache, pode ser apagado) facilita backup.

### Bibliotecas por jogo

Um único programa, uma biblioteca por cardgame (`<jogo>` = `pokemon`, `magic`).
Cada biblioteca tem base, imagens, coleção, decks e fontes próprios; nada é
compartilhado entre jogos. A troca é feita em **Arquivo › Biblioteca**, sem
reiniciar; a última escolha fica em `QSettings` (`library/current`).

| Onde | O quê |
|---|---|
| `foundation/libraries` | Lista de bibliotecas (id e nome) |
| `foundation/app_paths` | Pastas por jogo e migração do layout antigo |
| `app/LibrarySession` | Uma biblioteca aberta: base, repositórios, imagens, módulo do jogo e janela |
| `app/LibrarySwitcher` | Troca de biblioteca; a anterior só fecha depois que a nova abre |
| `app/GameServices` | Módulo do jogo: fontes, regras de idioma, sequência de atualização |
| `updater/` (`VxCardBinderUpdater.exe`) | Atualizador: programa à parte, com janela de progresso (ver abaixo) |
| `app/DownloadThread` + `DownloadPipeline` | Sequência de downloads de uma biblioteca, dentro do atualizador |
| `app/UpdaterClient` + `app/updater_protocol` | Canal local entre a janela e o atualizador |
| `app/CatalogLoader`, `app/ImageThread` | Leitura do catálogo e imagens da janela fora da thread dela |
| `app/pokemon_services.cpp` | Módulo Pokémon (TCGdex, base do Pocket, pokemontcg.io) |
| `app/magic_services.cpp` | Módulo Magic (Scryfall, MTGJSON) |
| `app/SourcesPage` + `SourcesDescription` | "Fontes de dados": cada módulo descreve as suas fontes |
| `domain::Game`, `DeckRules` (`domain/deck.h`) | Regras de deck, formatos, cores e grupos de carta por jogo |

Jogo sem módulo próprio abre com catálogo vazio e sem "Fontes de dados".
Para um jogo novo: incluir em `libraries()`, escrever o módulo e ligá-lo em
`createGameServices`; se tiver regras de deck próprias, um valor em
`domain::Game` com formatos (`gameFormats`), regras (`deckRules`), cores
(`gameElements`) e grupos (`DeckCardProxy::kindFilters`).

Atualizador em processo separado (`VxCardBinderUpdater.exe`, ao lado do
`VxCardBinder.exe`): a janela o abre ao iniciar (`UpdaterClient`) e não divide
CPU, memória nem thread com ele. Ele roda a sequência de atualização de cada
biblioteca pedida (`GameServices::createDownloads`) numa `DownloadThread`,
com conexão própria à base (`vx_<id>_downloads`), rede própria e uma
`ImageLibrary` só para as imagens em segundo plano, com prioridade de
processo abaixo do normal.

- Janela de progresso própria: uma linha por etapa (catálogo, português,
  detalhes, imagens...) com barra e último status, histórico e "Atualizar
  agora". Fechar esconde no ícone da bandeja; "Sair do atualizador" encerra.
  "Mostrar esta janela ao abrir o VxCardBinder" fica nas configurações.
- Canal local (`QLocalSocket`, uma linha JSON por mensagem, ver
  `updater_protocol.h`): a janela assina a biblioteca aberta (`hello`), pede
  "Atualizar" (`update`) e prioridade para as cartas visíveis (`prioritize`);
  recebe catálogo alterado, raridades, detalhes e o estado da sequência.
  Arquivo > "Progresso da atualização..." mostra a janela do atualizador.
- Um atualizador por pasta de dados (trava `updater.lock` em
  `%LOCALAPPDATA%\VxCardBinder`). Se ele cair, a janela continua e o reabre.
- Fecha sozinho quando nenhuma janela está conectada e nenhuma sequência
  está em andamento. Fechar a janela no meio da atualização não a interrompe.
- Também calcula os acabamentos das cartas (coluna `cards.variants`) a partir
  do JSON de origem, em lotes, depois de cada gravação: a leitura do catálogo
  na janela não abre os JSONs (15 s -> ~2,5 s na Magic).

As imagens que a janela exibe continuam vindo da `ImageThread` da janela.
As regras de idioma (`configureCatalog`) valem para todos os catálogos.
Diagnóstico: `VX_STALL_LOG=<arquivo>` grava cada travada da janela acima de
50 ms.

A janela também não lê a base nem o disco na própria thread. Cada parte
abaixo tem thread e conexão próprias:

| Thread | Conexão | O que faz |
|---|---|---|
| `DownloadThread` (atualizador) | `vx_<id>_downloads` | Atualização do catálogo, detalhes e imagens em segundo plano |
| `CatalogLoader` | `vx_<id>_reader` | Lê o catálogo, as coleções do menu, os índices do modelo e os tipos de carta do editor de decks; conta os números de "Fontes de dados" |
| `ImageThread` | `vx_<id>_images` | Imagens que a janela pede: procura, baixa, grava e decodifica |

- `CatalogLoader` lê de novo quando o atualizador avisa que o catálogo
  mudou, no máximo uma vez por minuto, e só entrega à janela um catálogo
  diferente do anterior. Na Magic (100 mil cartas) a leitura leva ~2,5 s;
  aplicar na janela, uma pausa de ~0,1 s (índices do modelo já prontos).
- Tipos das cartas para o editor de decks (`DeckRepository::loadCardTypes`,
  JSON de todas as cartas) também saem da thread de leitura, logo depois de
  cada catálogo novo: abrir um deck não lê a base na janela.
- `ImageCache` sem biblioteca pede por sinal (`imageRequested`) e recebe a
  imagem pronta (`deliverImage`); símbolos que chegam juntos são avisados
  em lote (`setSymbolsReady`).
- "Fontes de dados" pede os números ao aparecer (`snapshotRequested`) e
  recebe tudo de uma vez (`SourcesSnapshot`).

Decks de Magic:

| Formato | Cartas | Cópias por nome |
|---|---|---|
| Padrão, Pioneer, Modern, Legacy, Vintage, Pauper | 60 ou mais | 4 |
| Commander | exatamente 100 | 1 |
| Livre | 60 ou mais | 4 |

Terrenos básicos e cartas com "A deck can have any number of cards named"
não têm limite de cópias. A legalidade vem de `legalities` da Scryfall
("restricted" conta como permitida). Grupos pelo tipo principal da frente:
criatura, planeswalker, batalha, terreno, mágica instantânea, feitiço,
artefato, encantamento.

Instalações anteriores (tudo na raiz, só Pokémon) são migradas na primeira
execução: `collection.db`, `library\` e `downloads\` vão para a pasta `pokemon\`,
sem sobrescrever o que já existir lá.

---

## 6. Ferramentas

| Ferramenta | Uso |
|---|---|
| Qt 6 + Qt Creator ou VS Code | Desenvolvimento |
| CMake + Ninja + MSVC 2022 | Build |
| Qt Test + CTest | Testes |
| clang-format | Formatação |
| windeployqt | Juntar DLLs do Qt para distribuição |
| Inno Setup 6 | Instalador (`ci/win/create_installer.cmd`) |
| GitHub Actions | CI (formatação, build, testes) |
| Log | `QLoggingCategory` do próprio Qt, gravando em arquivo (sem biblioteca extra) |

---

## 7. Ordem sugerida de implementação

1. Esqueleto: CMake raiz, `foundation`, `app` com janela vazia, um teste, CI.
2. `domain`: tipos `Game`, `Set`, `Card`, `OwnedCard`, `Binder`, `BinderPage`, `Slot`.
3. `storage`: banco SQLite, migração inicial, repositórios.
4. `services`: adicionar/remover exemplar, criar fichário, colocar carta em bolso.
5. `ui`: lista de coleções, grade de cartas (QML), visão de fichário (QML).
6. `catalog_sources`: importar catálogo de cartas (fonte a definir).
7. Instalador e primeira versão `0.1.0`.

---

## 8. Em aberto

1. **Fonte do catálogo**: digitação manual, arquivo CSV/JSON, ou API pública por jogo
   (verificar termos de uso e licença das imagens de cada API).
2. **Jogos suportados na v0.1**: um só ou vários?
3. **Instalador**: Inno Setup ou WiX.
4. **Versão exata do Qt** a instalar.
