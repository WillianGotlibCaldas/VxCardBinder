-- 008: imagem de carta vinda de uma fonte que não entra no catálogo (ex.:
-- pokemontcg.io). Só é usada quando nenhum idioma do catálogo tem imagem da
-- carta (regra R1). Uma imagem por carta.

CREATE TABLE extra_card_images (
    card_id        TEXT NOT NULL PRIMARY KEY,
    source         TEXT NOT NULL,
    image_url      TEXT NOT NULL,
    source_card_id TEXT,
    fetched_at     TEXT NOT NULL DEFAULT (datetime('now'))
);
