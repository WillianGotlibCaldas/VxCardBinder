-- 007: cartas da base comunitária do TCG Pocket apontam para a imagem do
-- pacote da versão (dist.zip), instalada na biblioteca de imagens (regra R4).
-- Preenchida a partir do JSON já salvo, sem nova requisição (regra R2).
-- Mesmo formato de PocketDatabaseClient::packImageUrl.

UPDATE cards
SET image_url = 'vxpack://pocketdb/en/tcgp/'
                || json_extract(source_json, '$.set') || '/'
                || CAST(json_extract(source_json, '$.number') AS INTEGER)
WHERE language = 'pt-pocketdb'
  AND image_url IS NULL
  AND json_valid(source_json)
  AND json_extract(source_json, '$.set') IS NOT NULL
  AND CAST(json_extract(source_json, '$.number') AS INTEGER) > 0;
