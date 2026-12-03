-- 006: cartas que o usuário tem. Uma linha por carta e acabamento
-- (0 = desconhecido, 1 = básica, 2 = foil, 4 = reverse foil). O id da carta
-- é o mesmo em todos os idiomas. Quantidade zero não é guardada.

CREATE TABLE owned_cards (
    card_id    TEXT    NOT NULL,
    variant    INTEGER NOT NULL,
    quantity   INTEGER NOT NULL CHECK (quantity > 0),
    updated_at TEXT    NOT NULL DEFAULT (datetime('now')),
    PRIMARY KEY (card_id, variant)
);
