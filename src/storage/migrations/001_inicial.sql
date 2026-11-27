-- 001: catálogo de coleções e cartas

CREATE TABLE card_sets (
    id                  TEXT PRIMARY KEY,
    name                TEXT NOT NULL,
    serie_id            TEXT,
    serie_name          TEXT,
    release_date        TEXT,
    logo_url            TEXT,
    symbol_url          TEXT,
    card_count_total    INTEGER NOT NULL DEFAULT 0,
    card_count_official INTEGER NOT NULL DEFAULT 0,
    position            INTEGER NOT NULL DEFAULT 0,
    updated_at          TEXT NOT NULL DEFAULT (datetime('now'))
);

CREATE TABLE cards (
    id             TEXT PRIMARY KEY,
    set_id         TEXT NOT NULL REFERENCES card_sets(id) ON DELETE CASCADE,
    local_id       TEXT NOT NULL,
    name           TEXT NOT NULL,
    image_url      TEXT,
    rarity         TEXT,
    category       TEXT,
    illustrator    TEXT,
    position       INTEGER NOT NULL DEFAULT 0,
    details_loaded INTEGER NOT NULL DEFAULT 0,
    updated_at     TEXT NOT NULL DEFAULT (datetime('now'))
);

CREATE INDEX idx_cards_set_position ON cards(set_id, position);
CREATE INDEX idx_cards_details_loaded ON cards(details_loaded);
