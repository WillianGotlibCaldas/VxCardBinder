# vx_storage - banco SQLite, migrações e repositórios

add_library(vx_storage STATIC
    database.h
    database.cpp
    catalog_repository.h
    catalog_repository.cpp
    image_repository.h
    image_repository.cpp
    collection_repository.h
    collection_repository.cpp
    deck_repository.h
    deck_repository.cpp
    library_stats.h
    library_stats.cpp
    library_files.h
    library_files.cpp
    source_data.h
    source_data.cpp
    image_pack.h
    image_pack.cpp
)
target_include_directories(vx_storage PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(vx_storage PUBLIC vx_domain Qt6::Core Qt6::Sql)
vx_set_warnings(vx_storage)

# Scripts SQL embutidos como recurso Qt. catalog/ e user/: os dois arquivos
# de cada biblioteca; os demais: collection.db antigo (até a versão 1.1.0),
# usados só para separá-lo
qt_add_resources(vx_storage "vx_storage_migrations"
    PREFIX "/vx/storage"
    FILES
        migrations/catalog/001_catalogo.sql
        migrations/user/001_usuario.sql
        migrations/user/002_capa_do_deck.sql
        migrations/001_inicial.sql
        migrations/002_idioma.sql
        migrations/003_indices_por_id.sql
        migrations/004_dados_completos.sql
        migrations/005_reavaliar_imagens_de_colecao.sql
        migrations/006_colecao_do_usuario.sql
        migrations/007_imagens_do_pacote_pocket.sql
        migrations/008_imagens_de_outras_fontes.sql
        migrations/009_numeracao_oficial_pocket.sql
        migrations/010_simbolos_de_outras_fontes.sql
        migrations/011_decks.sql
        migrations/012_deck_favorito.sql
        migrations/013_formato_do_deck.sql
        migrations/014_cores_do_deck.sql
        migrations/015_variantes_calculadas.sql
        migrations/016_indice_variantes.sql
)
