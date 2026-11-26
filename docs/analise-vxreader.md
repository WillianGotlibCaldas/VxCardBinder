# Análise do VxReader (referência de estudo)

Documento de estudo da estrutura do projeto `C:\8 - Projetos\Pessoal\VxReader` (versão 1.0.9).
O objetivo é entender **como** um programa desktop completo foi montado, para servir de base
nas decisões do VxCardBinder. Nada aqui deve ser copiado: é só referência de arquitetura e ferramentas.

> O VxReader é um fork do YACReader, licenciado sob **GPL v3**. Copiar código dele obrigaria o
> VxCardBinder a também ser GPL v3. Estudar a estrutura e as ideias não tem essa implicação.

---

## 1. O que é o programa

Leitor e gerenciador de quadrinhos/mangás. O repositório gera **três executáveis** que
compartilham bibliotecas internas:

| Aplicação | Papel |
|---|---|
| `VxReader` | Leitor de quadrinhos (janela de leitura de páginas) |
| `VxReaderLibrary` | Gerenciador de biblioteca (catálogo, capas, busca, edição de metadados) |
| `VxReaderLibraryServer` | Servidor HTTP sem interface (headless), serve a biblioteca para apps móveis |

---

## 2. Linguagens

| Linguagem | Onde é usada | Volume aproximado |
|---|---|---|
| **C++20** | Todo o núcleo e as interfaces | ~780 `.cpp` + ~830 `.h` (inclui terceiros) |
| **QML** (Qt Quick, declarativa, parecida com JSON + JavaScript) | Partes visuais modernas do `VxReaderLibrary` (grade de capas, painel de informações) | 17 arquivos em `VxReaderLibrary/qml/` |
| **GLSL** (shaders) | Efeito 3D de "coverflow" (capas em perspectiva), compilado via Qt RHI | `common/rhi/` |
| **Objective-C++** (`.mm`) | Integrações específicas de macOS (PDFKit, toolbar nativa) | poucos arquivos |
| **C** | Código de terceiros (7zip, unarr, libarchive) | `compressed_archive/` |
| **CMake** | Sistema de build | `CMakeLists.txt` em cada pasta + `cmake/*.cmake` |
| **JSON** | Definição de temas visuais (cores, estilos) | `*/themes/builtin_*.json` |
| **Inno Setup script** (`.iss`) | Instalador do Windows | `ci/win/build_installer_qt6.iss` |
| **Shell / PowerShell / Batch** | Scripts de formatação, empacotamento, build macOS | `scripts/`, raiz |
| **HTML** | Telas de Ajuda/Sobre/Atalhos exibidas no app | `files/` |
| **Qt Linguist `.ts`** (XML) | Traduções (pt, es, de, fr, zh...) | arquivos `*_xx.ts` |

---

## 3. Ferramentas e frameworks

### Framework principal: **Qt 6** (6.9+, compilado com 6.12)

Qt é o que torna o programa "desktop multiplataforma". Módulos usados e para quê:

| Módulo Qt | Uso |
|---|---|
| `Core`, `Gui`, `Widgets` | Base da aplicação, janelas, botões, diálogos (interface clássica) |
| `Quick`, `Qml`, `QuickControls2` | Interface declarativa em QML embutida dentro das janelas Widgets (`QQuickWidget`) |
| `Sql` (driver `QSQLITE`) | Banco de dados local **SQLite** da biblioteca |
| `Network` | Downloads, checagem de nova versão, servidor HTTP, Comic Vine API |
| `Concurrent` | Processamento em paralelo (varredura de pastas, geração de capas) |
| `OpenGLWidgets`, `ShaderTools`, `GuiPrivate` | Renderização 3D (RHI: Direct3D/Vulkan/Metal/OpenGL) |
| `Svg` | Ícones vetoriais |
| `Multimedia`, `TextToSpeech` | Recursos extras do leitor |
| `LinguistTools` | Geração das traduções |
| `Test` | Testes automatizados (Qt Test) |
| `Core5Compat` | Compatibilidade com APIs antigas do Qt 5 |

### Build e toolchain

| Ferramenta | Papel |
|---|---|
| **CMake** (≥ 3.25) | Descreve o projeto, opções e dependências |
| **Ninja** | Executor rápido do build |
| **MSVC** (Visual Studio 2022, x64) | Compilador no Windows |
| **CTest** | Roda os testes (`ctest --test-dir build`) |
| **windeployqt** | Copia as DLLs do Qt para junto do `.exe` |
| **Inno Setup** | Gera o instalador `.exe` do Windows |
| **clang-format** | Formatação automática do código (CI falha se não estiver formatado) |
| **EditorConfig** | UTF-8, LF, 4 espaços, sem espaço sobrando no fim da linha |
| **GitHub Actions** | CI: valida formatação, compila em Linux/macOS/Windows, roda testes, empacota |
| **Docker** | Imagem para rodar o servidor headless |

### Bibliotecas de terceiros

| Biblioteca | Para quê | Onde |
|---|---|---|
| **7zip** / **unarr** / **libarchive** | Abrir arquivos compactados (CBZ, CBR, CB7) — um é escolhido no build | `compressed_archive/` |
| **PDFium** / Poppler / PDFKit | Renderizar PDFs (PDFium no Windows) | `dependencies/pdfium` + `cmake/PdfBackend.cmake` |
| **QsLog** | Log em arquivo | `third_party/QsLog` |
| **QtWebApp** | Servidor HTTP embutido | `third_party/QtWebApp` |
| **QR-Code-generator** | Gera QR code para parear o app móvel com o servidor | `third_party/QrCode` |
| **KDToolBox** | Utilitários Qt | `third_party/KDToolBox` |
| **lancir** | Redimensionamento rápido de imagens | `image_processing/` |

---

## 4. Estrutura de pastas

```
VxReader/
├── CMakeLists.txt          # raiz: versão, opções, find_package(Qt6), ordem dos módulos
├── VERSION                 # "1.0.9" — fonte única da versão, lida pelo CMake
├── CHANGELOG.md            # novidades por versão (também exibido no app)
├── cmake/                  # módulos CMake próprios (opções de compilador, backends)
│
├── VxReader/               # app 1: leitor (main.cpp, janela principal, temas próprios)
├── VxReaderLibrary/        # app 2: biblioteca
│   ├── db/                 #   camada de banco SQLite (modelos, consultas, parser de busca)
│   ├── qml/                #   telas em QML
│   ├── server/             #   rotas HTTP (compartilhado com o servidor)
│   ├── comic_vine/         #   integração com API externa de metadados
│   ├── themes/             #   temas JSON + struct de tema deste app
│   └── ...
├── VxReaderLibraryServer/  # app 3: servidor headless (main.cpp de console)
│
├── common/                 # código compartilhado entre os apps (modelos, utilidades, temas base)
├── custom_widgets/         # componentes visuais reutilizáveis (sidebar, busca, diálogos)
├── shortcuts_management/   # editor de atalhos de teclado
├── image_processing/       # redimensionamento de imagens
├── compressed_archive/     # abstração sobre 7zip/unarr/libarchive
├── third_party/            # código de terceiros, isolado (formatação própria)
├── dependencies/           # binários prontos (pdfium.dll, 7z.dll) para Windows
│
├── images/                 # ícones e imagens (embutidos via Qt Resources)
├── files/                  # HTML de ajuda/sobre
├── tests/                  # ~40 executáveis de teste, um por pasta
├── benchmarks/             # medições de desempenho
│
├── ci/win/                 # script do instalador Inno Setup + imagens do assistente
├── .github/workflows/      # pipeline de CI
├── docker/, release/       # empacotamento do servidor
└── scripts/                # clang-format para cada SO
```

Pontos de destaque:

- **Um app = uma pasta**, cada uma com seu `main.cpp` e `CMakeLists.txt`.
- **Código compartilhado vira biblioteca estática** (`.lib`) e é ligado aos apps que precisam.
- **Terceiros ficam isolados** em `third_party/` e `compressed_archive/`, sem misturar com código próprio.
- **Build fora da árvore de código** é obrigatório (`build/`), e o CMake recusa build dentro do fonte.

---

## 5. Arquitetura em camadas

As bibliotecas internas são organizadas de baixo para cima; cada camada só depende das de baixo:

```
              VxReader      VxReaderLibrary      VxReaderLibraryServer
                 │                │                       │
     ┌───────────┴────────┬───────┴───────────┬───────────┘
     │ rhi_flow (3D)      │ common_gui        │ library_common
     │                    │ (widgets, temas)  │ (varredura, metadados)
     │                    │                   │ db_helper (SQLite)
     └────────────┬───────┴───────────────────┘
                  │ comic_backend / cbx_backend (abrir arquivos, PDF, compactados)
                  │ common_all (modelos sem GUI: Comic, Folder, Bookmarks, HTTP)
                  │ naturalsort, concurrent_queue, worker (utilidades)
                  │ yr_global (versão, constantes, caminhos de configuração)
```

Ideias de design que valem estudar:

1. **Separar o que tem interface do que não tem.** Tudo que é regra de negócio/dados fica em
   bibliotecas sem GUI. Por isso o servidor headless reaproveita o mesmo código da biblioteca.
2. **Backends trocáveis na hora do build.** Opções `PDF_BACKEND` e `DECOMPRESSION_BACKEND`
   escolhem a implementação; o resto do código fala com uma interface única.
3. **Mesmo código, identidade diferente.** Alguns fontes são compilados duas vezes com
   `#define VXREADER` ou `VXREADER_LIBRARY` para se comportarem conforme o app.
4. **Widgets + QML juntos.** Janelas e diálogos em Widgets (mais nativo, mais simples);
   telas ricas e animadas (grade de capas) em QML.

---

## 6. Inicialização do app (`VxReader/main.cpp`)

Sequência típica, útil como modelo mental:

1. Instala um manipulador de mensagens que redireciona `qDebug/qWarning` para o log (QsLog).
2. Ajusta High-DPI e limites de leitura de imagem.
3. Cria o `QApplication` e define nome do app e da organização (usado em caminhos de configuração).
4. Carrega configuração de aparência (`VxReader.ini`) e o repositório de temas
   (temas embutidos em `:/themes` + temas do usuário na pasta de configurações).
5. Lê argumentos de linha de comando (`QCommandLineParser`): arquivo a abrir, nível de log etc.
6. Cria a janela principal e entra no loop de eventos.

---

## 7. Dados, configuração e recursos

| Item | Como é feito |
|---|---|
| Banco de dados | SQLite via `QtSql`, um banco por biblioteca; há sistema de migração de schema (testado em `database_migration_test`) |
| Configurações | Arquivos `.ini` (`QSettings`) na pasta de configurações do usuário |
| Temas | JSON (claro/escuro/clássico) embutidos + temas do usuário editáveis em tela própria |
| Imagens e ícones | SVG/PNG embutidos no executável via Qt Resource System (`qt_add_resources`) |
| Traduções | `.ts` editados no Qt Linguist, compilados em `.qm` por alvos CMake (`update_translations`, `release_translations`) |
| Log | QsLog gravando em arquivo, nível ajustável por `--loglevel` |

---

## 8. Qualidade e entrega

- **Testes**: ~40 executáveis Qt Test, um por assunto (banco, modelos, parser, servidor, arquivos).
  Rodam com `QT_QPA_PLATFORM=offscreen` (sem abrir janela).
- **Formatação**: `clang-format` estilo WebKit; CI reprova código fora do padrão.
- **Compilador**: C++20, modo estrito no MSVC (`/permissive-`), LTO em Release, `NOMINMAX`.
- **CI (GitHub Actions)**: gera número de build (`yyMMdd + run`), valida formatação,
  compila Linux/macOS/Windows, roda testes, gera tarball e instalador.
- **Versão**: um único arquivo `VERSION` (semver `x.y.z`) alimenta CMake, instalador e app.
- **Distribuição Windows**: `windeployqt` + DLLs de terceiros ao lado do `.exe` + instalador Inno Setup
  (associação de extensões, ícones, imagens do assistente em várias escalas de DPI).

---

## 9. Comandos de build (Windows)

```
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:/Qt/6.12.0/msvc2022_64
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Requer prompt com ambiente do Visual Studio carregado (`vcvars64.bat`).

---

## 10. Pontos para decidir no VxCardBinder

Decisões já tomadas estão em [estrutura-inicial.md](estrutura-inicial.md).

Perguntas que a análise levanta, a responder antes de criar a estrutura:

1. **Stack**: seguir C++/Qt (nativo, rápido, curva de aprendizado alta) ou outra opção
   (C#/.NET com WPF/Avalonia/WinUI, Electron/Tauri com web, Python/Qt)?
2. **Plataformas**: só Windows ou multiplataforma?
3. **Interface**: Widgets clássicos, QML/declarativa, ou web?
4. **Dados**: SQLite local é suficiente? Precisa de sincronização ou servidor?
5. **Quantos executáveis**: um app só, ou app + servidor/ferramentas?
6. **Camadas**: separar desde o início núcleo sem GUI (dados/regras) da interface — a lição mais
   valiosa do VxReader.
7. **Qualidade desde o dia 1**: formatador, testes, CI e arquivo `VERSION` único.
8. **Licença**: definir a licença do VxCardBinder (e não importar código GPL se não quiser GPL).
