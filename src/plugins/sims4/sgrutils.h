#ifndef SIMS4SGRUTILS_H
#define SIMS4SGRUTILS_H
#include <QtCore/QByteArray>
#include <QtCore/QVariantMap>

namespace Sims4Sgr {
QByteArray patchSetOptions(const QByteArray& source, const QVariantMap& values);
// Read EA's six VisualQuality profiles and the optionProp mappings they contain.
QVariantMap parseQualityProfiles(const QByteArray& source);
// Override individual optionProp values within a specific VisualQuality profile.
QByteArray patchQualityProfiles(const QByteArray& source,
                                const QVariantMap& overrides,
                                const QByteArray& commonRules = QByteArray());
// Expand every VisualQuality optionProp into its referenced prop assignments and conditions.
QVariantMap parseQualityProfileProperties(const QByteArray& source,
                                          const QByteArray& commonRules = QByteArray(),
                                          bool includeAllPossibleSettings = true);
// Insert profile-local prop overrides while retaining the EA condition that guards each assignment.
QByteArray patchQualityProfileProperties(const QByteArray& source,
                                         const QVariantMap& overrides,
                                         const QByteArray& commonRules = QByteArray());
}
#endif
