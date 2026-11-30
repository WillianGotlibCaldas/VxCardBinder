-- 013: formato do deck ("standard" = Padrão, "expanded" = Expandido,
-- "unlimited" = Livre). Decide quais cartas são permitidas.

ALTER TABLE decks ADD COLUMN format TEXT NOT NULL DEFAULT 'standard';
