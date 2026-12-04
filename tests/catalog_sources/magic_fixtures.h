#pragma once

// JSON de exemplo da Scryfall e do MTGJSON para tst_magic_sources. Ficam fora
// do .cpp do teste porque o moc não lê bem raw strings com JSON.

#include <QByteArray>

namespace magic_fixtures {

inline QByteArray scryfallSets()
{
    return R"json({"object":"list","has_more":false,"data":[
        {"code":"dmu","name":"Dominaria United","set_type":"expansion","card_count":281,
         "printed_size":281,"released_at":"2022-09-09","digital":false,
         "icon_svg_uri":"https://svgs.scryfall.io/sets/dmu.svg?1796014800"},
        {"code":"tdmu","name":"Dominaria United Tokens","set_type":"token","card_count":20,"digital":false},
        {"code":"ydmu","name":"Alchemy: Dominaria","set_type":"alchemy","card_count":30,"digital":true},
        {"code":"pdmu","name":"Dominaria United Promos","set_type":"promo","card_count":5,
         "parent_set_code":"dmu","digital":false},
        {"code":"empty","name":"Vazia","set_type":"box","card_count":0,"digital":false}]})json";
}

inline QByteArray scryfallPortuguesePage()
{
    return R"json({"object":"list","has_more":true,
        "next_page":"https://api.scryfall.com/cards/search?page=2",
        "data":[{"object":"card","id":"0a0b","lang":"pt","name":"Join Forces","printed_name":"Unir Forças",
                 "type_line":"Instant","printed_type_line":"Mágica Instantânea","set":"dmu",
                 "collector_number":"21","rarity":"uncommon","artist":"Fulano","image_status":"highres_scan",
                 "finishes":["nonfoil","foil"],
                 "image_uris":{"normal":"https://cards.scryfall.io/normal/front/8/4/841a3d83.jpg?1782845283"}}]})json";
}

inline QByteArray scryfallDoubleFacedPage()
{
    return R"json({"has_more":false,"data":[{"name":"Befriending the Moths // Imperial Moth",
        "set":"neo","collector_number":"4","rarity":"common","layout":"transform","finishes":["etched"],
        "card_faces":[{"name":"Befriending the Moths","type_line":"Enchantment — Saga","artist":"Ilustradora",
                       "image_uris":{"normal":"https://cards.scryfall.io/normal/front/8/a/8ad4.jpg?1"}},
                      {"name":"Imperial Moth","type_line":"Enchantment Creature — Insect",
                       "image_uris":{"normal":"https://cards.scryfall.io/normal/back/8/a/8ad4.jpg?1"}}]}]})json";
}

inline QByteArray mtgjsonSetList()
{
    return R"json({"meta":{"version":"5.3.0+20261202"},"data":[
        {"code":"M10","name":"Magic 2010","languages":["English","Portuguese (Brazil)"],
         "translations":{"Portuguese (Brazil)":"Magic 2010 (pt)"}},
        {"code":"LEA","name":"Limited Edition Alpha","languages":["English"],"translations":{}}]})json";
}

inline QByteArray mtgjsonDoubleFacedSet()
{
    return R"json({"data":{"code":"ISD","cards":[
        {"uuid":"u1","number":"8","side":"a","name":"Cloistered Youth // Unholy Fiend","type":"Creature — Human",
         "rarity":"uncommon","artist":"Igor","setCode":"ISD","finishes":["nonfoil","foil"],
         "foreignData":[{"language":"German","name":"Klosterjugend"},
                        {"language":"Portuguese (Brazil)","name":"Jovem Enclausurada // Demônio Profano",
                         "type":"Criatura — Humano"}]},
        {"uuid":"u2","number":"8","side":"b","name":"Cloistered Youth // Unholy Fiend",
         "foreignData":[{"language":"Portuguese (Brazil)","name":"Jovem Enclausurada // Demônio Profano"}]},
        {"uuid":"u3","number":"9","name":"Sem Tradução","foreignData":[]}]}})json";
}

} // namespace magic_fixtures
