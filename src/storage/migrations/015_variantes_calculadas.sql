-- 015: acabamentos (bits de CardVariant) já calculados do JSON de origem.
-- A leitura do catálogo abria o JSON de cada carta a cada carga (15 s em
-- Magic). NULL = ainda não calculado: o atualizador preenche em segundo plano
-- e a leitura usa o JSON só para essas linhas. -1 = JSON sem acabamentos.

ALTER TABLE cards ADD COLUMN variants INTEGER;

-- JSON novo: o valor calculado deixa de valer
CREATE TRIGGER cards_variants_reset AFTER UPDATE OF source_json ON cards
BEGIN
    UPDATE cards SET variants = NULL WHERE rowid = NEW.rowid;
END;

CREATE INDEX idx_cards_variants_pending ON cards (variants) WHERE variants IS NULL;
