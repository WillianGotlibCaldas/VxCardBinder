-- 010: símbolo de coleção vindo de uma fonte que não entra no catálogo (ex.:
-- pokemontcg.io). Só é usado quando nenhum idioma do catálogo tem um símbolo
-- que possa ser baixado (regra R1). Um símbolo por coleção.

CREATE TABLE extra_set_images (
    set_id        TEXT NOT NULL PRIMARY KEY,
    source        TEXT NOT NULL,
    symbol_url    TEXT NOT NULL,
    source_set_id TEXT,
    fetched_at    TEXT NOT NULL DEFAULT (datetime('now'))
);
