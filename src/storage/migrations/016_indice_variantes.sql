-- 016: leitura dos acabamentos só pelo índice. A coluna variants fica depois
-- do JSON de origem na linha; lê-la direto da tabela percorre o JSON inteiro.
-- Com o índice abaixo as consultas por carta da leitura do catálogo
-- (acabamentos, posição, imagem do idioma preferido) nem abrem a linha.

CREATE INDEX idx_cards_id_lookup ON cards (id, language, variants, position, image_url);

-- Carta sem JSON não tem o que calcular: -1 (acabamentos desconhecidos)
UPDATE cards SET variants = -1 WHERE variants IS NULL AND source_json IS NULL;
