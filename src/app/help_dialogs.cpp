#include "help_dialogs.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QFile>
#include <QIcon>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace {

const QString kLastVersionSeenKey = QStringLiteral("app/lastVersionSeen");
constexpr int kLogoWidth = 360;

// Versão do programa; sem ela (testes), a mais nova do CHANGELOG
QString displayedVersion(const QList<ChangelogEntry> &entries, const QString &currentVersion)
{
    if (!currentVersion.isEmpty())
        return currentVersion;
    return entries.isEmpty() ? QString() : entries.first().version;
}

} // namespace

QList<ChangelogEntry> parseChangelog(const QString &markdown)
{
    QList<ChangelogEntry> entries;
    const QStringList lines = markdown.split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1); // arquivo com quebras do Windows
        if (line.startsWith(QLatin1String("## "))) {
            entries.append({line.mid(3).trimmed(), QString()});
            continue;
        }
        if (entries.isEmpty())
            continue; // título do arquivo e texto antes da primeira versão
        entries.last().body += line + QLatin1Char('\n');
    }
    for (ChangelogEntry &entry : entries)
        entry.body = entry.body.trimmed();
    return entries;
}

QList<ChangelogEntry> builtInChangelog()
{
    QFile file(QStringLiteral(":/vx/CHANGELOG.md"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return parseChangelog(QString::fromUtf8(file.readAll()));
}

QString WhatsNewDialog::renderMarkdown(const QList<ChangelogEntry> &entries, const QString &currentVersion)
{
    if (entries.isEmpty())
        return tr("Sem novidades registradas.");

    // Em destaque: a versão do programa; se ela não estiver no arquivo, a mais nova
    qsizetype current = 0;
    for (qsizetype i = 0; i < entries.size(); ++i) {
        if (entries.at(i).version == currentVersion) {
            current = i;
            break;
        }
    }

    QString markdown = entries.at(current).body + QStringLiteral("\n\n");
    bool previousHeader = false;
    for (qsizetype i = 0; i < entries.size(); ++i) {
        if (i == current)
            continue;
        if (!previousHeader) {
            markdown += QStringLiteral("---\n\n## %1\n\n").arg(tr("Versões anteriores"));
            previousHeader = true;
        }
        markdown += QStringLiteral("### %1\n\n%2\n\n").arg(entries.at(i).version, entries.at(i).body);
    }
    return markdown;
}

WhatsNewDialog::WhatsNewDialog(const QList<ChangelogEntry> &entries, const QString &currentVersion, QWidget *parent)
    : QDialog(parent)
{
    const QString version = displayedVersion(entries, currentVersion);
    setWindowTitle(tr("Novidades do VxCardBinder"));
    setObjectName(QStringLiteral("whatsNewDialog"));
    resize(660, 600);

    // Topo: logo do programa e a versão
    auto *logo = new QLabel(this);
    logo->setAlignment(Qt::AlignCenter);
    const QPixmap logoPixmap(QStringLiteral(":/vx/branding/app_logo.png"));
    if (!logoPixmap.isNull()) {
        QPixmap scaled = logoPixmap.scaledToWidth(qRound(kLogoWidth * devicePixelRatioF()), Qt::SmoothTransformation);
        scaled.setDevicePixelRatio(devicePixelRatioF());
        logo->setPixmap(scaled);
    }

    auto *title = new QLabel(tr("Novidades da versão %1").arg(version), this);
    title->setObjectName(QStringLiteral("whatsNewTitle"));
    title->setAlignment(Qt::AlignCenter);
    QFont titleFont = title->font();
    titleFont.setPointSize(titleFont.pointSize() + 6);
    titleFont.setBold(true);
    title->setFont(titleFont);

    // Lista em Markdown (itens do CHANGELOG.md)
    auto *text = new QTextBrowser(this);
    text->setObjectName(QStringLiteral("whatsNewText"));
    text->setOpenExternalLinks(true);
    text->setFrameShape(QFrame::NoFrame);
    text->setMarkdown(renderMarkdown(entries, version));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->button(QDialogButtonBox::Close)->setText(tr("Fechar"));
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(28, 24, 28, 18);
    layout->setSpacing(14);
    layout->addWidget(logo);
    layout->addWidget(title);
    layout->addWidget(text, 1);
    layout->addWidget(buttons);
}

void WhatsNewDialog::showFor(QWidget *parent)
{
    WhatsNewDialog dialog(builtInChangelog(), QApplication::applicationVersion(), parent);
    dialog.exec();
}

bool WhatsNewDialog::isNewVersion(const QString &currentVersion)
{
    return QSettings().value(kLastVersionSeenKey).toString() != currentVersion;
}

void WhatsNewDialog::markSeen(const QString &version)
{
    QSettings().setValue(kLastVersionSeenKey, version);
}

bool WhatsNewDialog::showIfUpdated(QWidget *parent)
{
    const QString version = QApplication::applicationVersion();
    if (version.isEmpty() || !isNewVersion(version))
        return false;
    // Grava antes: se o programa fechar com a janela aberta, ela não volta
    markSeen(version);
    showFor(parent);
    return true;
}

void showAboutDialog(QWidget *parent)
{
    QMessageBox box(parent);
    box.setWindowTitle(QObject::tr("Sobre o VxCardBinder"));
    box.setIconPixmap(QIcon(QStringLiteral(":/vx/branding/app_icon.png")).pixmap(96, 96));
    box.setTextFormat(Qt::RichText);
    box.setText(QObject::tr("<h3>VxCardBinder</h3><p>Versão %1</p>"
                            "<p>Coleção e decks de cardgames: Pokémon e Magic: The Gathering.</p>"
                            "<p><a href=\"https://github.com/WillianGotlibCaldas/VxCardBinder\">"
                            "github.com/WillianGotlibCaldas/VxCardBinder</a></p>")
                    .arg(QApplication::applicationVersion()));
    box.setTextInteractionFlags(Qt::TextBrowserInteraction);
    box.exec();
}
