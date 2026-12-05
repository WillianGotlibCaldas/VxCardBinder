-- user.db 001: dados do usuário de um jogo (coleção e decks). Anexado ao
-- catálogo com o nome "userdata"; os comandos levam o prefixo para criar as
-- tabelas neste arquivo. Mesmo formato de collection.db na versão 16.

-- Cartas que o usuário possui, por id (igual em todos os idiomas) e
-- acabamento (0 = desconhecido, 1 = básica, 2 = foil, 4 = reverse foil,
-- 8 = foil gravado). Quantidade zero não é guardada.
CREATE TABLE userdata.owned_cards (
    card_id    TEXT    NOT NULL,
    variant    INTEGER NOT NULL,
    quantity   INTEGER NOT NULL CHECK (quantity > 0),
    updated_at TEXT    NOT NULL DEFAULT (datetime('now')),
    PRIMARY KEY (card_id, variant)
);

-- Decks. format: "standard" = Padrão, "expanded" = Expandido, "unlimited" =
-- Livre (Magic tem outros). color1/color2: até duas cores; NULL = sem cor.
CREATE TABLE userdata.decks (
    id            INTEGER PRIMARY KEY AUTOINCREMENT,
    name          TEXT    NOT NULL,
    cover_card_id TEXT,
    created_at    TEXT    NOT NULL DEFAULT (datetime('now')),
    updated_at    TEXT    NOT NULL DEFAULT (datetime('now')),
    favorite      INTEGER NOT NULL DEFAULT 0,
    format        TEXT    NOT NULL DEFAULT 'standard',
    color1        TEXT,
    color2        TEXT
);

CREATE TABLE userdata.deck_cards (
    deck_id  INTEGER NOT NULL REFERENCES decks(id) ON DELETE CASCADE,
    card_id  TEXT    NOT NULL,
    variant  INTEGER NOT NULL,
    quantity INTEGER NOT NULL CHECK (quantity > 0),
    position INTEGER NOT NULL DEFAULT 0, -- ordem em que a carta entrou
    PRIMARY KEY (deck_id, card_id, variant)
);
