-- 012: deck favorito (aparece primeiro na lista de decks)

ALTER TABLE decks ADD COLUMN favorite INTEGER NOT NULL DEFAULT 0;
