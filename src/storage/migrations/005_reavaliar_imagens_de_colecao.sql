-- 005: logos e símbolos de coleção marcados como indisponíveis antes de a
-- biblioteca tentar o formato PNG (alguns só existem nele). Apagar o registro
-- faz a imagem ser buscada de novo (regra R4).

DELETE FROM images
WHERE status = 'unavailable'
  AND quality IN ('logo', 'symbol');
