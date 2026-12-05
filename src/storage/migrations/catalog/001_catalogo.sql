-- catalog.db 001: catálogo de um jogo (coleções, cartas, documentos das
-- fontes e registro da biblioteca de imagens). Pode ser trocado inteiro pela
-- semente do instalador: nada do usuário fica aqui (coleção e decks ficam em
-- user.db). Mesmo formato das tabelas de collection.db na versão 16, com o
-- JSON de origem enxuto e comprimido em source_data (regra R2).

CREATE TABLE card_sets (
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
    source_data         BLOB,    -- JSON de origem enxuto, zlib (storage/source_data.h)
    fetched_at          TEXT,
    detail_level        INTEGER NOT NULL DEFAULT 0,
    PRIMARY KEY (language, id)
);

CREATE INDEX idx_card_sets_id ON card_sets (id);

CREATE TABLE cards (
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
    source_data    BLOB,    -- JSON de origem enxuto, zlib (storage/source_data.h)
    fetched_at     TEXT,
    detail_level   INTEGER NOT NULL DEFAULT 0,
    -- Bits de CardVariant calculados do JSON ao gravar; -1 = sem acabamentos
    -- conhecidos; NULL = ainda não calculado (o atualizador preenche)
    variants       INTEGER,
    PRIMARY KEY (language, id),
    FOREIGN KEY (language, set_id) REFERENCES card_sets (language, id) ON DELETE CASCADE
);

CREATE INDEX idx_cards_set_position ON cards (language, set_id, position);
CREATE INDEX idx_cards_details_loaded ON cards (language, details_loaded);
CREATE INDEX idx_cards_id ON cards (id);
CREATE INDEX idx_cards_detail ON cards (language, detail_level);
CREATE INDEX idx_cards_variants_pending ON cards (variants) WHERE variants IS NULL;
CREATE INDEX idx_cards_id_lookup ON cards (id, language, variants, position, image_url);

CREATE TABLE source_documents (
    source     TEXT NOT NULL,            -- "tcgdex", "pocketdb"
    language   TEXT NOT NULL,
    endpoint   TEXT NOT NULL,            -- ex.: "rarities", "cards?rarity"
    doc_key    TEXT NOT NULL DEFAULT '', -- ex.: a raridade consultada
    json       TEXT NOT NULL,
    fetched_at TEXT NOT NULL DEFAULT (datetime('now')),
    PRIMARY KEY (source, language, endpoint, doc_key)
);

CREATE TABLE images (
    source_url TEXT NOT NULL,            -- URL base, sem qualidade/extensão
    quality    TEXT NOT NULL,            -- "low", "high", "logo", "symbol"
    owner_type TEXT,                     -- "card" ou "set"
    language   TEXT,
    owner_id   TEXT,
    file_path  TEXT,                     -- relativo à pasta da biblioteca
    bytes      INTEGER NOT NULL DEFAULT 0,
    status     TEXT NOT NULL,            -- "ok" ou "unavailable"
    fetched_at TEXT NOT NULL DEFAULT (datetime('now')),
    PRIMARY KEY (source_url, quality)
);

CREATE TABLE extra_card_images (
    card_id        TEXT NOT NULL PRIMARY KEY,
    source         TEXT NOT NULL,
    image_url      TEXT NOT NULL,
    source_card_id TEXT,
    fetched_at     TEXT NOT NULL DEFAULT (datetime('now'))
);

CREATE TABLE extra_set_images (
    set_id        TEXT NOT NULL PRIMARY KEY,
    source        TEXT NOT NULL,
    symbol_url    TEXT NOT NULL,
    source_set_id TEXT,
    fetched_at    TEXT NOT NULL DEFAULT (datetime('now'))
);

-- Informações do arquivo. "seed_built_at": data (ISO 8601, UTC) em que a
-- semente do instalador que originou este catálogo foi gerada
CREATE TABLE catalog_info (
    key   TEXT NOT NULL PRIMARY KEY,
    value TEXT
);
