-- 009: coleções da base comunitária do Pocket gravadas sem o número impresso
-- na carta ("001/226"). A fonte só informa o total com as secretas; o número
-- impresso é o maior número entre as cartas de losango (as secretas vêm
-- depois). Promoções continuam sem total. Novas importações já calculam o
-- valor (PocketDatabaseClient::applyOfficialCounts).

UPDATE card_sets
SET card_count_official = COALESCE((
        SELECT MAX(CAST(c.local_id AS INTEGER))
        FROM cards c
        WHERE c.language = card_sets.language
          AND c.set_id = card_sets.id
          AND c.rarity LIKE '%Diamond'
    ), 0)
WHERE language LIKE '%pocketdb'
  AND id NOT LIKE 'P-%'
  AND card_count_official = 0;
