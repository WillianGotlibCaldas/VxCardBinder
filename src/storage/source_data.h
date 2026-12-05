#pragma once

#include <QByteArray>
#include <QString>
#include <QVariant>

namespace vx::storage {

// JSON de origem no catálogo (regra R2): fica só o que o programa usa ou
// pode vir a usar (sem URLs, preços, ids de outros serviços etc.) e é gravado
// comprimido (zlib) na coluna `source_data`.

// Remove os campos sem uso. JSON inválido volta como veio.
QByteArray slimSourceJson(const QByteArray &json);

// Enxuga e comprime. Texto vazio vira vazio (a coluna fica NULL).
QByteArray packSourceJson(const QString &json);

// Volta ao texto JSON. Aceita também texto JSON sem compressão.
QString unpackSourceJson(const QVariant &stored);

} // namespace vx::storage
