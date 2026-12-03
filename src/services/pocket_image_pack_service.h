#pragma once

#include <QObject>
#include <QString>

class QFile;
class QNetworkAccessManager;
class QNetworkReply;
class QProcess;

namespace vx::storage {
class CatalogRepository;
}

namespace vx::services {

// Imagens das cartas do TCG Pocket (regra R4). A base comunitária
// (github.com/flibustier/pokemon-tcg-pocket-database) não publica cada imagem
// num endereço: elas vêm no pacote da versão (dist.zip, ~460 MB).
//
// Uma vez por versão da base:
//   1. consulta a versão mais recente (API do GitHub, resposta guardada em
//      source_documents, regra R2);
//   2. baixa o dist.zip para uma pasta temporária;
//   3. extrai só as imagens das cartas (dist/images/cards-by-set) com o
//      tar.exe do Windows;
//   4. move cada <coleção>/<número>.webp para a biblioteca, no caminho de
//      PocketDatabaseClient::packImageUrl (pocketdb/en/tcgp/<coleção>/<número>/low.webp);
//   5. grava a versão instalada e apaga a pasta temporária.
// Se algo falhar, nada é marcado e tenta de novo na próxima abertura.
class PocketImagePackService : public QObject
{
    Q_OBJECT

public:
    PocketImagePackService(QNetworkAccessManager *network, storage::CatalogRepository *repository,
                           QString libraryDir, QString workDir, QObject *parent = nullptr);
    ~PocketImagePackService() override;

    // Move as imagens extraídas (<pasta>/<coleção>/<número>.webp) para a
    // biblioteca. Devolve quantas foram instaladas. Pública para teste.
    static int installImages(const QString &cardsBySetDir, const QString &libraryDir);
    // Caminho na biblioteca, relativo: ("B3", "1") -> "pocketdb/en/tcgp/B3/1/low.webp"
    static QString libraryPathFor(const QString &packSetCode, const QString &number);

public slots:
    void start();

signals:
    void statusChanged(const QString &message);
    // Imagens novas na biblioteca: a grade precisa redesenhar
    void imagesInstalled(int count);
    void finished(bool ok);

private:
    void checkLatestRelease();
    void download(const QString &tag, const QString &url);
    void extract(const QString &tag);
    void install(const QString &tag);
    void fail(const QString &message);
    void cleanWorkDir();

    QNetworkAccessManager *m_network;
    storage::CatalogRepository *m_repository;
    QString m_libraryDir;
    QString m_workDir;
    QFile *m_zip = nullptr;
    QNetworkReply *m_reply = nullptr;
    QProcess *m_tar = nullptr;
    int m_lastProgress = -1;
    bool m_running = false;
};

} // namespace vx::services
