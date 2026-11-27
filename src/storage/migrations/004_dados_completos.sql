-- 004: dados completos da fonte (regra R2) e registro da biblioteca de
-- imagens (regra R4). Ver docs/regras-catalogo.md.
--
-- detail_level: 0 = nada salvo, 1 = item de lista, 2 = item dentro da
-- coleção, 3 = detalhe completo. Um nível menor nunca substitui um maior.

ALTER TABLE card_sets ADD COLUMN source_json TEXT;
ALTER TABLE card_sets ADD COLUMN fetched_at TEXT;
ALTER TABLE card_sets ADD COLUMN detail_level INTEGER NOT NULL DEFAULT 0;

ALTER TABLE cards ADD COLUMN source_json TEXT;
ALTER TABLE cards ADD COLUMN fetched_at TEXT;
ALTER TABLE cards ADD COLUMN detail_level INTEGER NOT NULL DEFAULT 0;

CREATE INDEX idx_cards_detail ON cards (language, detail_level);

-- Respostas que não são coleção nem carta (lista de raridades, cartas por
-- raridade, séries, preços...)
CREATE TABLE source_documents (
    source     TEXT NOT NULL,            -- "tcgdex", "pocketdb"
    language   TEXT NOT NULL,
    endpoint   TEXT NOT NULL,            -- ex.: "rarities", "cards?rarity"
    doc_key    TEXT NOT NULL DEFAULT '', -- ex.: a raridade consultada
    json       TEXT NOT NULL,
    fetched_at TEXT NOT NULL DEFAULT (datetime('now')),
    PRIMARY KEY (source, language, endpoint, doc_key)
);

-- Biblioteca de imagens: o arquivo fica no disco, o registro fica aqui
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
