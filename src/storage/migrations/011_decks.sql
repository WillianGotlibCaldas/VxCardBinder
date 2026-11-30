-- 011: decks do usuário. Cada deck guarda as cartas por id (igual em todos
-- os idiomas) e acabamento (mesma convenção de owned_cards).

CREATE TABLE decks (
    id            INTEGER PRIMARY KEY AUTOINCREMENT,
    name          TEXT    NOT NULL,
    cover_card_id TEXT,
    created_at    TEXT    NOT NULL DEFAULT (datetime('now')),
    updated_at    TEXT    NOT NULL DEFAULT (datetime('now'))
);

CREATE TABLE deck_cards (
    deck_id  INTEGER NOT NULL REFERENCES decks(id) ON DELETE CASCADE,
    card_id  TEXT    NOT NULL,
    variant  INTEGER NOT NULL,
    quantity INTEGER NOT NULL CHECK (quantity > 0),
    position INTEGER NOT NULL DEFAULT 0, -- ordem em que a carta entrou
    PRIMARY KEY (deck_id, card_id, variant)
);
