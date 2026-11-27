-- 003: índices por id, para escolher entre idiomas a versão preferida
-- de cada carta e coleção (regra R1 em docs/regras-catalogo.md)

CREATE INDEX idx_cards_id ON cards (id);
CREATE INDEX idx_card_sets_id ON card_sets (id);
