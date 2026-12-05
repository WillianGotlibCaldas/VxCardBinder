#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

namespace vx::storage {

// Pacote de imagens do instalador (<instalação>\seed\<jogo>\images.pack):
// um arquivo SQLite com as imagens já convertidas (cartas em WebP), em vez de
// centenas de milhares de arquivos soltos. Chave igual à da biblioteca de
// imagens (regra R4): URL base + qualidade. Somente leitura no programa.
class ImagePack
{
public:
    explicit ImagePack(QString connectionName);
    ~ImagePack();

    ImagePack(const ImagePack &) = delete;
    ImagePack &operator=(const ImagePack &) = delete;

    // Pacote ausente não é erro: devolve false e nada vem do pacote.
    bool open(const QString &path);
    bool isOpen() const { return m_open; }

    // Bytes da imagem (WebP, PNG ou SVG); vazio se não estiver no pacote.
    QByteArray read(const QString &baseUrl, const QString &quality) const;
    bool contains(const QString &baseUrl, const QString &quality) const;

private:
    QString m_connectionName;
    bool m_open = false;
};

// Escrita do pacote (ferramenta que gera a semente do instalador).
class ImagePackWriter
{
public:
    explicit ImagePackWriter(QString connectionName = QStringLiteral("vx_pack_writer"));
    ~ImagePackWriter();

    ImagePackWriter(const ImagePackWriter &) = delete;
    ImagePackWriter &operator=(const ImagePackWriter &) = delete;

    // Cria o arquivo (ou abre um já existente, para continuar)
    bool open(const QString &path, QString *error = nullptr);
    bool contains(const QString &baseUrl, const QString &quality) const;
    bool add(const QString &baseUrl, const QString &quality, const QByteArray &data, QString *error = nullptr);

    // Valor gravado em pack_info; vazio se não houver
    QString info(const QString &key) const;
    bool setInfo(const QString &key, const QString &value, QString *error = nullptr);

    // Imagens de uma qualidade em lotes, na ordem em que foram gravadas.
    // `afterRow`: 0 na primeira chamada; volta com a posição do último item
    // lido, para a próxima. Lista vazia: acabou.
    struct Entry
    {
        QString baseUrl;
        QString quality;
        QByteArray data;
    };
    QList<Entry> entries(const QString &quality, qint64 *afterRow, int limit) const;

    // Grava o que falta, compacta e deixa o arquivo pronto para leitura em
    // pasta somente leitura (sem WAL). `builtAt`: ISO 8601 (UTC).
    bool finish(const QString &builtAt, QString *error = nullptr);

    int count() const;
    qint64 totalBytes() const;

private:
    QString m_connectionName;
    int m_pending = 0;
};

} // namespace vx::storage
