#include "progress_window.h"
#include "updater_client.h"
#include "updater_protocol.h"
#include "updater_service.h"

#include <QBuffer>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

// Atualizador em processo separado: a janela do catálogo só conversa com ele
// pelo canal local; o progresso de cada etapa sai do texto de status.
class TestUpdater : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        // Pasta de dados própria: o canal tem outro nome que o do programa
        QVERIFY(m_root.isValid());
        qputenv("APPDATA", QFile::encodeName(m_root.filePath(QStringLiteral("roaming"))));
        qputenv("LOCALAPPDATA", QFile::encodeName(m_root.filePath(QStringLiteral("local"))));
        QCoreApplication::setOrganizationName(QStringLiteral("VxCardBinderTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_updater"));
    }

    void progressFromStatusText_data()
    {
        QTest::addColumn<QString>("message");
        QTest::addColumn<int>("value");
        QTest::addColumn<int>("maximum");
        QTest::addColumn<bool>("complete");

        QTest::newRow("de") << QStringLiteral("Coleções: 12 de 80") << 12 << 80 << false;
        QTest::newRow("magic") << QStringLiteral("Magic: coleção 3 de 1.024 (LEA)") << 3 << 1024 << false;
        QTest::newRow("percent") << QStringLiteral("Imagens do TCG Pocket: baixando o pacote v2... 45% de 120 MB")
                                 << 45 << 100 << false;
        QTest::newRow("fila") << QStringLiteral("Biblioteca de imagens: 20 baixadas nesta sessão, 80 na fila") << 20
                              << 100 << false;
        QTest::newRow("pendentes") << QStringLiteral("Detalhes completos: 5 salvos nesta sessão, 0 pendentes") << 5
                                   << 5 << true;
        QTest::newRow("completa") << QStringLiteral("Biblioteca de imagens completa.") << 1 << 1 << true;
        QTest::newRow("texto") << QStringLiteral("Buscando raridades...") << 0 << 0 << false;
    }

    void progressFromStatusText()
    {
        QFETCH(QString, message);
        const StageProgress progress = StageProgress::parse(message);
        QTEST(progress.value, "value");
        QTEST(progress.maximum, "maximum");
        QTEST(progress.complete, "complete");
    }

    void messagesAreLines()
    {
        QBuffer buffer;
        QVERIFY(buffer.open(QIODevice::ReadWrite));
        buffer.write(updater::encode({{QStringLiteral("cmd"), QStringLiteral("hello")}}));
        buffer.write("lixo\n");
        buffer.write(updater::encode({{QStringLiteral("cmd"), QStringLiteral("show")}}));
        buffer.write("{\"incompleta\":"); // ainda chegando
        buffer.seek(0);
        const QList<QJsonObject> messages = updater::readMessages(&buffer);
        QCOMPARE(messages.size(), 2);
        QCOMPARE(messages.at(1).value(QStringLiteral("cmd")).toString(), QStringLiteral("show"));
    }

    void cardDetailsTravelWithoutSourceJson()
    {
        vx::domain::Card card;
        card.language = QStringLiteral("pt-br");
        card.id = QStringLiteral("sv01-001");
        card.rarity = QStringLiteral("Comum");
        card.category = QStringLiteral("Pokemon");
        card.illustrator = QStringLiteral("Ken Sugimori");
        card.sourceJson = QStringLiteral(R"({"variants":{"normal":true,"holo":false,"reverse":true}})");

        const QList<vx::domain::Card> cards = updater::cardsFromJson(updater::cardsToJson({card}));
        QCOMPARE(cards.size(), 1);
        QCOMPARE(cards.at(0).language, card.language);
        QCOMPARE(cards.at(0).id, card.id);
        QCOMPARE(cards.at(0).rarity, card.rarity);
        QCOMPARE(cards.at(0).illustrator, card.illustrator);
        QVERIFY(cards.at(0).sourceJson.isEmpty());
        QCOMPARE(cards.at(0).variants, vx::domain::variantsFromJson(card.sourceJson.toUtf8()));
        QVERIFY(cards.at(0).detailsLoaded);
    }

    void clientTalksToService()
    {
        UpdaterService service;
        QString error;
        QVERIFY2(service.listen(&error), qPrintable(error));

        // Só um atualizador por pasta de dados
        UpdaterService second;
        QVERIFY(!second.listen(&error));

        QSignalSpy shown(&service, &UpdaterService::showRequested);
        {
            // Biblioteca desconhecida: nada é baixado, mas o canal responde
            UpdaterClient client(QStringLiteral("nao-existe"));
            QSignalSpy running(&client, &UpdaterClient::runningChanged);
            client.start();
            QTRY_VERIFY(client.isConnected());
            QTRY_COMPARE(running.count(), 1);
            QCOMPARE(running.at(0).at(0).toBool(), false);
            QTRY_COMPARE(service.clientCount(), 1);

            client.prioritize({QStringLiteral("a"), QStringLiteral("b")});
            client.showProgress();
            QTRY_COMPARE(shown.count(), 1);
        }
        QTRY_COMPARE(service.clientCount(), 0);
    }

    void serviceGoesIdleWithoutClients()
    {
        UpdaterService service;
        QString error;
        QVERIFY2(service.listen(&error), qPrintable(error));
        QSignalSpy idle(&service, &UpdaterService::idle);
        QVERIFY(idle.wait(10000));
    }

private:
    QTemporaryDir m_root;
};

QTEST_MAIN(TestUpdater)
#include "tst_updater.moc"
