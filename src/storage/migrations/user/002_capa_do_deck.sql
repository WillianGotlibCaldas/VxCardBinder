-- user.db 002: capa escolhida pelo usuário. cover_manual = 1: cover_card_id
-- foi escolhida na lista de decks e fica enquanto a carta estiver no deck;
-- 0 = automática (a primeira carta que entrou).
ALTER TABLE userdata.decks ADD COLUMN cover_manual INTEGER NOT NULL DEFAULT 0;
