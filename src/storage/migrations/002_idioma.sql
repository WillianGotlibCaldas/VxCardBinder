-- 002: idioma nas coleções e cartas. A chave passa a ser (language, id),
-- pois a mesma carta existe em vários idiomas com o mesmo id.
-- Os dados da versão 1 eram todos do idioma pt-br.

CREATE TABLE card_sets_v2 (
    language            TEXT NOT NULL,
    id                  TEXT NOT NULL,
    name                TEXT NOT NULL,
    serie_id            TEXT,
    serie_name          TEXT,
    release_date        TEXT,
    logo_url            TEXT,
    symbol_url          TEXT,
    card_count_total    INTEGER NOT NULL DEFAULT 0,
    card_count_official INTEGER NOT NULL DEFAULT 0,
    cards_synced_total  INTEGER NOT NULL DEFAULT -1,
    position            INTEGER NOT NULL DEFAULT 0,
    updated_at          TEXT NOT NULL DEFAULT (datetime('now')),
    PRIMARY KEY (language, id)
);

INSERT INTO card_sets_v2 (language, id, name, serie_id, serie_name, release_date, logo_url, symbol_url,
                          card_count_total, card_count_official, cards_synced_total, position, updated_at)
SELECT 'pt-br', id, name, serie_id, serie_name, release_date, logo_url, symbol_url,
       card_count_total, card_count_official, card_count_total, position, updated_at
FROM card_sets;

CREATE TABLE cards_v2 (
    language       TEXT NOT NULL,
    id             TEXT NOT NULL,
    set_id         TEXT NOT NULL,
    local_id       TEXT NOT NULL,
    name           TEXT NOT NULL,
    image_url      TEXT,
    rarity         TEXT,
    category       TEXT,
    illustrator    TEXT,
    position       INTEGER NOT NULL DEFAULT 0,
    details_loaded INTEGER NOT NULL DEFAULT 0,
    updated_at     TEXT NOT NULL DEFAULT (datetime('now')),
    PRIMARY KEY (language, id),
    FOREIGN KEY (language, set_id) REFERENCES card_sets (language, id) ON DELETE CASCADE
);

INSERT INTO cards_v2 (language, id, set_id, local_id, name, image_url, rarity, category, illustrator,
                      position, details_loaded, updated_at)
SELECT 'pt-br', id, set_id, local_id, name, image_url, rarity, category, illustrator,
       position, details_loaded, updated_at
FROM cards;

DROP TABLE cards;
DROP TABLE card_sets;
ALTER TABLE card_sets_v2 RENAME TO card_sets;
ALTER TABLE cards_v2 RENAME TO cards;

CREATE INDEX idx_cards_set_position ON cards (language, set_id, position);
CREATE INDEX idx_cards_details_loaded ON cards (language, details_loaded);
