-- 014: cores do deck na lista de decks. Até duas, pelo tipo elemental
-- ("fire", "psychic"...; ex.: Elétrico e Psíquico = amarelo e roxo).
-- NULL = sem cor (deck novo começa assim).

ALTER TABLE decks ADD COLUMN color1 TEXT;
ALTER TABLE decks ADD COLUMN color2 TEXT;
