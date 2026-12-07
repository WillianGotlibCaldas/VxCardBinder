# Novidades do VxCardBinder

<!--
Uma seção "## x.y.z" por versão, a mais nova em cima, com a mesma versão do
arquivo VERSION. O programa mostra a janela de Novidades na primeira
abertura depois de cada atualização, com a seção da versão instalada em
destaque. Os itens são em Markdown.
-->

## 1.2.3

* Nova capa dos decks: a carta da capa aparece inteira no bloco, sobre as cores escolhidas para o deck, com o nome, o formato e a contagem de cartas numa caixa por cima.
* O formato do deck (Padrão, Expandido ou Livre; em Magic, também Pioneer, Modern e os demais) aparece no bloco da lista de decks.
* Escolha da carta da capa: no menu ⋮ do deck, "Carta da capa…" mostra as cartas do deck para escolher. A escolha fica enquanto a carta estiver no deck, e "Automática" volta a usar a primeira carta.
* Rolagem mais suave com a roda do mouse nas grades de cartas e na lista de decks.

## 1.2.2

* Nova aba Curva na análise dos decks de Magic: custo médio de mana, mediana, perfil da curva (agressiva, midrange ou controle), gráficos de mágicas e de criaturas por custo, chance de ter os terrenos no turno e custo médio por tipo. O Resumo mostra o custo médio de mana do deck.
* Novas abas Energia e Atacantes na análise dos decks de Pokémon: custo médio de ataque, atacantes por custo, chance de ter as Energias a cada turno, tipos de Energia pedidos e disponíveis, turno do primeiro ataque, dano por Energia, prêmios, fraquezas, recuo, HP dos Básicos e linhas de evolução. O Resumo mostra o custo médio de ataque.
* Novos avisos na Avaliação dos decks de Pokémon: fraqueza compartilhada, ataques caros para as Energias do deck, recuo caro sem troca e linhas de evolução finas.
* Busca no menu de coleções da tela Coleção, em Pokémon e Magic: encontra a coleção pelo nome, pela série ou pelo código, sem diferenciar acentos.
* O deck aberto mostra as estatísticas e as análises na hora, sem esperar o catálogo inteiro carregar.

## 1.2.1

* O catálogo e as imagens das cartas de Pokémon e Magic agora vêm no instalador. O programa abre pronto para usar, sem baixar a biblioteca inteira, e a atualização busca só o que saiu depois.
* Imagens em WebP, num pacote único por jogo: cerca de um quarto do tamanho das imagens baixadas antes, sem perder nitidez na grade.
* Catálogo bem menor no disco: do Magic, por exemplo, ficam só os dados que o programa usa, comprimidos.
* Coleção e decks ficam num arquivo próprio (`user.db`), separado do catálogo. Na primeira abertura, o arquivo antigo é dividido sozinho, sem perder nada.
* Novos símbolos de tipo do Pokémon nos filtros do editor de deck e no menu de cores dos decks.
* A busca por nome não trava mais o programa com a biblioteca inteira carregada.

## 1.1.0

* Editor de deck com painel de análise em abas: Resumo, Avaliação, Simulação e Sugestões. Tudo calculado no computador, sem IA e sem internet, para Pokémon e Magic.
* Avaliação do deck com nota geral e notas por aspecto, curva de mana ou composição do deck, fontes de cada cor, probabilidades da mão inicial e pontos fortes e fracos com o que fazer.
* Simulação que joga o deck sozinho milhares de vezes para medir mulligans, mana travada, excesso de terrenos e em que turno o deck consegue atacar.
* Sugestões de cartas que combinam com o deck: completam linhas de evolução, a Energia ou as cores que faltam, seguem o tema ou a tribo e aparecem junto nos seus outros decks. O botão [+] põe a carta no deck.
* Busca por nome na Coleção (Minha coleção e Editar Coleção), que acha a carta pelo nome em português ou em inglês, sem diferenciar acentos. A busca do editor de deck também passou a aceitar os dois idiomas.

## 1.0.0

* Nova tela inicial com um card por cardgame (Pokémon e Magic), com o logo do jogo e quantos decks e cartas você tem em cada um.
* Suporte a Magic: The Gathering: catálogo do Scryfall com nomes em português do MTGJSON, símbolos de coleção, mana, tipo e raridade, e decks com os formatos e as cores do Magic.
* Cada cardgame tem a sua própria biblioteca (coleção, decks e imagens), com troca pelo menu Arquivo sem reiniciar o programa.
* Menus Arquivo, Exibir, Catálogo e Ajuda no lugar da barra de navegação, com atalhos de teclado.
* Logo do jogo no menu de cada cardgame e imagens de fundo nas áreas Decks e Coleção; o botão Início virou um ícone de casa.
* O atualizador do catálogo e das imagens roda em um programa separado, com janela de progresso que abre minimizada.
* Nova marca e novo ícone do VxCardBinder, também no instalador.
* Janela de Novidades, mostrada depois de cada atualização e a qualquer momento em Ajuda > Novidades.

## 0.0.1

* Primeira versão: coleção de cartas Pokémon com biblioteca de imagens, Minha coleção e edição da coleção com a quantidade por acabamento.
* Decks com lista, editor, estatísticas e as regras de montagem do Pokémon TCG.
* Página Fontes de dados com a atualização do catálogo.
* Cartas em galeria ou em lista.
