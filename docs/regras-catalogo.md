# VxCardBinder — Regras do catálogo

Regras de negócio sobre de onde vêm os dados das cartas. Toda mudança no
catálogo deve respeitar estas regras.

## R1. Português primeiro, inglês como reserva

Definida em 2026-11-27.

> As coleções e imagens que não forem encontradas em português (pt-BR)
> são substituídas pela versão em inglês (en-US).

Ordem de preferência dos idiomas da fonte (TCGdex):

| Prioridade | Código TCGdex | Conteúdo |
|---|---|---|
| 1 | `pt-br` | TCG Pocket em português |
| 2 | `pt` | TCG físico em português |
| 3 | `en` | Inglês (reserva) |

Como a regra é aplicada:

1. **Carta**: a mesma carta tem o mesmo id em todos os idiomas. Para cada id,
   usa-se a versão do idioma de maior prioridade que a tenha.
2. **Coleção sem cartas em português**: as cartas vêm do inglês. O nome da
   coleção continua em português quando a fonte o informa.
3. **Coleção com parte das cartas em português**: as que faltam vêm do inglês.
4. **Imagem**: se a carta escolhida não tem imagem, usa-se a imagem do próximo
   idioma que tenha. Se a imagem em português existe na fonte mas não abre
   (erro 404), tenta-se a mesma imagem em inglês.
5. **Identificação**: carta exibida em inglês recebe o selo `EN` na grade.

Onde fica no código:

- O banco guarda cada idioma como veio da fonte (nada é sobrescrito).
- A escolha por prioridade é feita na leitura do catálogo
  (`CatalogRepository::loadCatalog`), com a lista de prioridade definida em
  `src/app/main.cpp`.
- A reserva de imagem com erro fica em `ui/ImageCache`.
