# VxCardBinder — Regras do catálogo

Regras de negócio sobre de onde vêm os dados das cartas e onde ficam
guardados. Toda mudança no catálogo deve respeitar estas regras.

| Regra | Assunto | Situação |
|---|---|---|
| R1 | Português primeiro, inglês como reserva | Implementada (Pokémon e Magic) |
| R2 | Tudo o que a fonte devolve fica no banco | Implementada (migração 004) |
| R3 | Coleta aos poucos, gravando conforme chega | Implementada (`CardDetailCollector`, `ImageLibrary`) |
| R4 | Biblioteca de imagens | Implementada para `low`, logos e símbolos; `high` aguarda a tela da carta aberta |

## R1. Português primeiro, inglês como reserva

Definida em 2026-11-27.

> As coleções e imagens que não forem encontradas em português (pt-BR)
> são substituídas pela versão em inglês (en-US).

Ordem de preferência das fontes (código gravado na coluna `language`):

| Prioridade | Código | Fonte | Conteúdo |
|---|---|---|---|
| 1 | `pt-br` | TCGdex | TCG Pocket em português, com imagens |
| 2 | `pt-pocketdb` | [pokemon-tcg-pocket-database](https://github.com/flibustier/pokemon-tcg-pocket-database) (MIT) | TCG Pocket em português, mais completo; imagens em inglês no pacote da versão (ver item 4) |
| 3 | `pt` | TCGdex | TCG físico em português |
| 4 | `en` | TCGdex | Inglês (reserva) |

Fontes em português vêm antes do inglês. Entre duas fontes em português,
vem antes a que tem imagens. Uma fonte nova deve gerar ids no formato do
TCGdex (`A1-001`, `P-A-001`) para a mesma carta ser reconhecida entre fontes.

Como a regra é aplicada:

1. **Carta**: a mesma carta tem o mesmo id em todos os idiomas. Para cada id,
   usa-se a versão do idioma de maior prioridade que a tenha.
2. **Coleção sem cartas em português**: as cartas vêm do inglês. O nome da
   coleção continua em português quando a fonte o informa.
3. **Coleção com parte das cartas em português**: as que faltam vêm do inglês.
4. **Imagem**: se a carta escolhida não tem imagem, usa-se a imagem do próximo
   idioma que tenha. Se a imagem em português existe na fonte mas não abre
   (erro 404), tenta-se a mesma imagem em inglês.
   Quando nenhum idioma tem imagem, valem, nesta ordem, duas reservas finais:
   - **pokemontcg.io** ([pokemon-tcg-data](https://github.com/PokemonTCG/pokemon-tcg-data),
     em inglês): para coleções físicas sem imagem no TCGdex. A carta é ligada
     pelo número, conferindo o nome em inglês; se a numeração for outra, pelo
     nome, quando ele é único na coleção. A ligação fica na tabela
     `extra_card_images` e a lista de cartas da fonte em `source_documents`
     (renovada depois de 30 dias). Coleções ligadas: tabela em
     `PokemonTcgDataClient`.
   - **Pacote do TCG Pocket** (`dist.zip` da versão da base comunitária, em
     inglês): baixado uma vez por versão, só as imagens das cartas são
     extraídas para a biblioteca. Cada carta da base aponta para
     `vxpack://pocketdb/en/tcgp/<coleção>/<número>`; esse endereço nunca é
     baixado sozinho.
5. **Identificação**: carta exibida em inglês recebe o selo `EN` na grade.
   Fontes cujo código começa com `pt` não recebem selo.

Onde fica no código:

- O banco guarda cada idioma como veio da fonte (nada é sobrescrito).
- A escolha por prioridade é feita na leitura do catálogo
  (`CatalogRepository::loadCatalog`), com a lista de prioridade definida em
  `src/app/pokemon_services.cpp` (módulo do jogo).
- A reserva de imagem com erro fica em `ui/ImageCache`.
- Reservas finais de imagem: `services/PokemonTcgImageService` e
  `services/PocketImagePackService`.

### R1 na biblioteca Magic

Definida em 2026-12-03. Cada jogo tem banco próprio, então os códigos de
idioma não se misturam com os do Pokémon.

| Prioridade | Código | Fonte | Conteúdo |
|---|---|---|---|
| 1 | `pt` | [Scryfall](https://scryfall.com/docs/api) | Impressões em português, com imagens |
| 2 | `pt-mtgjson` | [MTGJSON](https://mtgjson.com) (MIT) | Nomes e tipos em português que a Scryfall não tem; nomes das coleções em português; sem imagens |
| 3 | `en` | Scryfall | Impressão padrão de todas as coleções físicas (normalmente em inglês) |

- **Id da carta**: `<coleção>-<número>` (`dmu-21`), igual nas três fontes.
- **Coleções**: só as físicas colecionáveis (sem digitais, fichas,
  memorabilia, minigames, Alchemy e Vanguard).
- **Ordem da atualização** (`services/MagicCatalogSync`): lista de coleções;
  varredura de todas as impressões em português (no máximo a cada 30 dias);
  impressão padrão das coleções novas ou alteradas. Coleção nova que surge
  entre varreduras busca o português dela na hora.
- **MTGJSON** (`services/MtgjsonImportService`): depois da Scryfall, só nas
  coleções impressas em português em que a Scryfall tem menos cartas em
  português que na impressão padrão. Cada arquivo de coleção é baixado uma
  vez (marca em `source_documents`).
- **Limite da Scryfall**: um pedido por vez, 110 ms entre pedidos e 550 ms
  entre buscas, com `User-Agent` e `Accept`; resposta 429/503 espera e tenta
  de novo. Imagens vêm de `cards.scryfall.io`, que não tem limite.
- **Imagens**: JPG da Scryfall, `normal` como `low` e `large` como `high`,
  em `scryfall\front\<a>\<b>\<uuid>\` na biblioteca do jogo. Carta do
  MTGJSON usa a imagem do próximo idioma que tenha (inglês).

## R2. Tudo o que a fonte devolve fica no banco

Definida em 2026-11-27.

> Todas as informações devolvidas pelos endpoints ficam na base de dados.
> As imagens ficam numa biblioteca à parte.

1. **JSON original**: cada coleção e cada carta guarda o JSON completo da
   fonte numa coluna própria (`source_json`), junto com a data da busca
   (`fetched_at`) e o nível de detalhe (`detail_level`: 1 = item de lista,
   2 = item dentro da coleção, 3 = detalhe completo). No detalhe da coleção,
   a lista de cartas não é repetida: cada carta guarda o seu item.
2. **Colunas só para uso**: um campo vira coluna própria apenas quando o app
   filtra, ordena ou exibe esse campo (ex.: nome, número, raridade). A coluna
   nova é preenchida a partir do `source_json` já salvo, numa migração, sem
   nova requisição.
3. **Nunca perder dado**: um JSON com menos detalhe não substitui um com mais
   detalhe (ex.: o item da lista da coleção não apaga o detalhe da carta).
   Um JSON do mesmo nível substitui o anterior (atualização da fonte).
4. **Outras respostas**: respostas que não são coleção nem carta (lista de
   raridades, séries, preços) ficam na tabela `source_documents`
   (fonte, idioma, endpoint, chave, JSON, data).
5. **Preço é foto do dia**: preços vêm com a data da busca. Histórico de
   preços, se for preciso, fica numa tabela própria, sem sobrescrever.
6. **Exceções de tamanho (Magic)**: o arquivo de coleção do MTGJSON traz
   todos os idiomas de todas as cartas (megabytes por coleção). Cada carta
   `pt-mtgjson` guarda só a parte em português (`foreignData`) e os campos de
   identificação (`uuid`, `setCode`, `number`, `name`, `finishes`). A lista de
   coleções do MTGJSON (12 MB, com decks) vira um resumo em `source_documents`
   (código, nome, tradução e se foi impressa em português).

## R3. Coleta aos poucos, gravando conforme chega

Definida em 2026-11-27.

> Não precisa ser tudo de uma vez: conforme as informações forem obtidas,
> elas vão sendo salvas em seus lugares.

1. **Gravação imediata**: cada resposta é gravada no banco assim que chega,
   numa transação curta. Nada fica só em memória esperando o fim da carga.
2. **Prioridade do que está na tela**: o detalhe de uma carta é buscado
   primeiro quando ela aparece ou é aberta; o resto vem em segundo plano.
3. **Segundo plano educado**: poucas requisições ao mesmo tempo, com pausa
   entre lotes, para não sobrecarregar a fonte nem a internet do usuário.
   O trabalho retoma de onde parou na próxima abertura.
4. **Sem repetição**: o que já está salvo no nível `detalhe` não é baixado de
   novo, exceto para atualizar (dado da fonte mais novo, ou busca com mais de
   30 dias).
5. **Falha não trava**: uma requisição com erro fica pendente para a próxima
   rodada; o restante continua.
6. **Fonte pede calma**: resposta HTTP 429 ou 503 não é falha do dado. O app
   espera (5 s, dobrando até 2 min) e tenta de novo, sem marcar nada como
   indisponível.

Valores atuais: cartas visíveis até 4 requisições simultâneas; segundo plano
2 simultâneas com 250 ms de pausa (detalhes) e 300 ms (imagens).

## R4. Biblioteca de imagens

Definida em 2026-11-27.

1. **Fora do banco**: as imagens são arquivos numa biblioteca própria em
   `%LOCALAPPDATA%\VxCardBinder\<jogo>\library\images\` (uma por jogo), organizada por
   `fonte\idioma\coleção\número\qualidade.webp`. Logos e símbolos de coleção
   ficam na mesma biblioteca, em `sets\`.
2. **Banco sabe o que existe**: a tabela `images` registra cada imagem
   (dono, qualidade, URL de origem, caminho do arquivo, tamanho, situação,
   data). A tela consulta o banco, não a pasta.
3. **Qualidades**: `low` para a grade e `high` para a carta aberta. As duas
   seguem a regra R3: primeiro o que está na tela, depois em segundo plano.
4. **Não é cache**: a biblioteca não é apagada automaticamente. Arquivo que
   sumir da pasta é baixado de novo quando for preciso.
5. **Reserva de idioma**: a regra R1 também vale para imagens.
6. **Formato**: o padrão é WebP; logos e símbolos que não existem em WebP
   são buscados em PNG.
7. **Indisponível**: imagem que não existe na fonte fica registrada como
   `unavailable` e só é tentada de novo depois de 30 dias.
8. **Outras fontes**: imagens do pokemontcg.io ficam em `pokemontcg` (ou
   `scrydex`, servidor das coleções novas) e são PNG. Imagens do pacote do
   TCG Pocket ficam em `pocketdben	cgp<coleção><número>low.webp`,
   colocadas pelo instalador do pacote.
