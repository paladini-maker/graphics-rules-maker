#ifndef SIMS4SGRUTILS_H
#define SIMS4SGRUTILS_H
#include <QtCore/QByteArray>
#include <QtCore/QVariantMap>
namespace Sims4Sgr {
QByteArray patchSetOptions(const QByteArray& source, const QVariantMap& values);
}
#endif
