#include "sgrutils.h"
#include "graphicsrulesmaker/sims4optionsini.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QFile>
#include <QtCore/QVariantMap>
#include <QtCore/QSet>
#include <QtCore/QVariantList>

#include <iostream>

static bool expect(bool condition, const char* message)
{
    if (condition) return true;
    std::cerr << "FAILED: " << message << std::endl;
    return false;
}

static QByteArray readFixture(const QString& path, const char* label, bool& ok)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        std::cerr << "FAILED: could not read " << label << " fixture: "
                  << path.toLocal8Bit().constData() << std::endl;
        ok = false;
        return {};
    }
    const QByteArray bytes = file.readAll();
    if (bytes.isEmpty()) {
        std::cerr << "FAILED: " << label << " fixture is empty" << std::endl;
        ok = false;
    }
    return bytes;
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    bool ok = true;

    const QByteArray synthetic =
        "option Quality\r\n"
        "    setting $Low\r\n"
        "    setting $High\r\n"
        "end\r\n"
        "option FrameRateLimit\r\n"
        "    integer 200\r\n"
        "end\r\n"
        "option UiScale\r\n"
        "    integer 100\r\n"
        "end\r\n"
        "option Toggle\r\n"
        "    setting $Off\r\n"
        "    setting $On\r\n"
        "end\r\n";

    QVariantMap valid;
    valid.insert(QStringLiteral("Quality"), QStringLiteral("$High"));
    valid.insert(QStringLiteral("FrameRateLimit"), QStringLiteral("240"));
    const QByteArray output = Sims4Sgr::patchSetOptions(synthetic, valid);
    ok &= expect(output.startsWith(synthetic), "original SGR bytes must remain unchanged");
    ok &= expect(output.contains("setOption Quality $High\r\n"), "declared discrete token should be written");
    ok &= expect(output.contains("setOption FrameRateLimit 240\r\n"), "valid integer should be written");
    QByteArray lfOnlyCheck = output;
    lfOnlyCheck.replace("\r\n", "");
    ok &= expect(!lfOnlyCheck.contains('\n'), "CRLF source should retain CRLF line endings");

    QVariantMap invalid;
    invalid.insert(QStringLiteral("FrameRateLimit"), QStringLiteral("-1"));
    invalid.insert(QStringLiteral("UiScale"), QStringLiteral("2147483648"));
    invalid.insert(QStringLiteral("Quality"), QStringLiteral("$Ultra"));
    invalid.insert(QStringLiteral("Toggle"), QStringLiteral("2"));
    invalid.insert(QStringLiteral("UnknownOption"), QStringLiteral("1"));
    const QByteArray rejected = Sims4Sgr::patchSetOptions(synthetic, invalid);
    ok &= expect(rejected == synthetic,
                 "negative, overflowing, invalid enum and unknown values must not be emitted");

    QVariantMap boundary;
    boundary.insert(QStringLiteral("FrameRateLimit"), QStringLiteral("2147483647"));
    const QByteArray boundaryOutput = Sims4Sgr::patchSetOptions(synthetic, boundary);
    ok &= expect(boundaryOutput.contains("setOption FrameRateLimit 2147483647\r\n"),
                 "INT_MAX should be accepted for an EA integer option");

    const QByteArray noFinalNewline = "option UiScale\n integer 100\nend";
    QVariantMap scale;
    scale.insert(QStringLiteral("UiScale"), QStringLiteral("125"));
    const QByteArray lfOutput = Sims4Sgr::patchSetOptions(noFinalNewline, scale);
    ok &= expect(lfOutput.startsWith(noFinalNewline + "\n"),
                 "LF source without final newline should be separated correctly");

    // Exercise the writer against the exact EA SGR snapshots tracked at repo root,
    // not only a synthetic fixture, so tests catch parser regressions in real blocks.
    const QStringList arguments = app.arguments();
    ok &= expect(arguments.size() >= 3,
                 "CTest must pass the GraphicsRules.sgr and Ts4CommonRules.sgr fixture paths");
    const QByteArray graphicsRules = arguments.size() >= 3
        ? readFixture(arguments.at(1), "GraphicsRules.sgr", ok) : QByteArray();
    const QByteArray commonRules = arguments.size() >= 3
        ? readFixture(arguments.at(2), "Ts4CommonRules.sgr", ok) : QByteArray();

    if (!graphicsRules.isEmpty()) {
        const QVariantMap qualityProfiles = Sims4Sgr::parseQualityProfiles(graphicsRules);
        const QStringList expectedProfiles = {
            QStringLiteral("VisualQualityCustom"),
            QStringLiteral("VisualQualityLow"),
            QStringLiteral("VisualQualityLowMedium"),
            QStringLiteral("VisualQualityMedium"),
            QStringLiteral("VisualQualityHigh"),
            QStringLiteral("visualQualityUltra")
        };
        for (const QString& profileName : expectedProfiles) {
            ok &= expect(qualityProfiles.contains(profileName),
                         "all six EA VisualQuality profiles must be discovered");
        }

        ok &= expect(qualityProfiles.value(QStringLiteral("VisualQualityCustom")).toMap().isEmpty(),
                     "Custom must preserve its intentionally empty EA profile mapping");
        for (const QString& profileName : expectedProfiles.mid(1)) {
            ok &= expect(qualityProfiles.value(profileName).toMap().size() == 12,
                         "each non-Custom EA quality profile must expose all twelve optionProp settings");
        }

        const QVariantMap lowProfile = qualityProfiles.value(QStringLiteral("VisualQualityLow")).toMap();
        ok &= expect(lowProfile.value(QStringLiteral("SceneResolution")).toList().first().toMap()
                         .value(QStringLiteral("value")).toString() == QStringLiteral("$Medium"),
                     "Low profile SceneResolution must match the EA declaration");
        ok &= expect(lowProfile.value(QStringLiteral("SimQuality")).toList().first().toMap()
                         .value(QStringLiteral("value")).toString() == QStringLiteral("$Low"),
                     "Low profile SimQuality must match the EA declaration");

        const QVariantMap expandedQualityProperties =
            Sims4Sgr::parseQualityProfileProperties(graphicsRules, commonRules, true);
        const QVariantList customPropertyRows =
            expandedQualityProperties.value(QStringLiteral("VisualQualityCustom")).toList();
        ok &= expect(customPropertyRows.size() >= 230,
                     "Custom must expose the complete union of all property assignments reachable from quality options");

        for (const QString& profileName : expectedProfiles) {
            const QVariantList rows = expandedQualityProperties.value(profileName).toList();
            ok &= expect(rows.size() >= 230,
                         "every quality profile must expose all possible prop assignments for its twelve quality options");
        }

        QSet<QString> lowUniquePropertyNames;
        QVariantList lowSimCacheRows;
        bool sawLiveEditCondition = false;
        for (const QVariant& rawRow : expandedQualityProperties.value(QStringLiteral("VisualQualityLow")).toList()) {
            const QVariantMap row = rawRow.toMap();
            lowUniquePropertyNames.insert(row.value(QStringLiteral("property")).toString());
            if (row.value(QStringLiteral("sourceOption")).toString() == QStringLiteral("SimQuality") &&
                row.value(QStringLiteral("sourceSetting")).toString() == QStringLiteral("Low") &&
                row.value(QStringLiteral("property")).toString() == QStringLiteral("SimCacheSizeLimit")) {
                lowSimCacheRows.append(row);
            }
            if (row.value(QStringLiteral("property")).toString() == QStringLiteral("ObjectLODBias") &&
                row.value(QStringLiteral("condition")).toString().contains(QStringLiteral("isLiveEdit"))) {
                sawLiveEditCondition = true;
            }
        }
        ok &= expect(lowUniquePropertyNames.size() >= 70,
                     "profile expansion must include all seventy-plus distinct engine property names");
        ok &= expect(lowSimCacheRows.size() == 2,
                     "both SimCacheSizeLimit branches must remain individually visible");
        ok &= expect(sawLiveEditCondition,
                     "nested isLiveEdit property branches must be preserved in the expanded view");

        bool sawVramPropertyBranch = false;
        QSet<QString> highObjectPropBranches;
        for (const QVariant& rawRow : expandedQualityProperties.value(QStringLiteral("VisualQualityHigh")).toList()) {
            const QVariantMap row = rawRow.toMap();
            if (row.value(QStringLiteral("sourceOption")).toString() == QStringLiteral("ObjectQuality") &&
                row.value(QStringLiteral("property")).toString() == QStringLiteral("ObjectLODBias")) {
                highObjectPropBranches.insert(row.value(QStringLiteral("sourceSetting")).toString());
                sawVramPropertyBranch = sawVramPropertyBranch ||
                    row.value(QStringLiteral("profileCondition")).toString().contains(QStringLiteral("vMemoryLevel"));
            }
        }
        ok &= expect(highObjectPropBranches.contains(QStringLiteral("High")) &&
                     highObjectPropBranches.contains(QStringLiteral("Medium")) &&
                     sawVramPropertyBranch,
                     "High profile must show the complete ObjectQuality property variants guarded by VRAM");

        const QVariantMap activeLowProperties =
            Sims4Sgr::parseQualityProfileProperties(graphicsRules, commonRules, false);
        QVariantMap chosenPropertyRow;
        for (const QVariant& rawRow :
             activeLowProperties.value(QStringLiteral("VisualQualityLow")).toList()) {
            const QVariantMap row = rawRow.toMap();
            if (row.value(QStringLiteral("sourceOption")).toString() == QStringLiteral("SimQuality") &&
                row.value(QStringLiteral("sourceSetting")).toString() == QStringLiteral("Low") &&
                row.value(QStringLiteral("property")).toString() == QStringLiteral("SimCacheSizeLimit") &&
                row.value(QStringLiteral("value")).toString() == QStringLiteral("20")) {
                chosenPropertyRow = row;
                break;
            }
        }
        ok &= expect(!chosenPropertyRow.isEmpty(),
                     "the active property catalog must identify the original Low SimCacheSizeLimit branch");

        QVariantMap propertyOverrideEntry;
        propertyOverrideEntry.insert(QStringLiteral("id"), chosenPropertyRow.value(QStringLiteral("id")));
        propertyOverrideEntry.insert(QStringLiteral("value"), QStringLiteral("77"));
        QVariantList propertyOverrideEntries;
        propertyOverrideEntries.append(propertyOverrideEntry);
        QVariantMap profilePropertyOverrides;
        profilePropertyOverrides.insert(QStringLiteral("VisualQualityLow"), propertyOverrideEntries);

        const QByteArray propPatched =
            Sims4Sgr::patchQualityProfileProperties(graphicsRules, profilePropertyOverrides, commonRules);
        const int lowProfileStart = propPatched.indexOf("setting $VisualQualityLow");
        const int lowMediumProfileStart = propPatched.indexOf("setting $VisualQualityLowMedium");
        const int propOverridePosition = propPatched.indexOf("prop $ConfigGroup SimCacheSizeLimit 77", lowProfileStart);
        ok &= expect(propOverridePosition > lowProfileStart && propOverridePosition < lowMediumProfileStart,
                     "profile-local property overrides must be inserted inside only the selected profile");
        ok &= expect(propPatched.contains("if (") &&
                     propPatched.contains("SimCacheSizeLimit 77") &&
                     propPatched.contains("SimCacheSizeLimit 35"),
                     "editing one conditional value must preserve the sibling EA condition and value");

        QVariantMap unsafePropertyEntry;
        unsafePropertyEntry.insert(QStringLiteral("id"), chosenPropertyRow.value(QStringLiteral("id")));
        unsafePropertyEntry.insert(QStringLiteral("value"), QStringLiteral("77\nsetOption VisualQuality $visualQualityUltra"));
        QVariantList unsafePropertyEntries;
        unsafePropertyEntries.append(unsafePropertyEntry);
        QVariantMap unsafePropertyOverrides;
        unsafePropertyOverrides.insert(QStringLiteral("VisualQualityLow"), unsafePropertyEntries);
        ok &= expect(Sims4Sgr::patchQualityProfileProperties(graphicsRules, unsafePropertyOverrides, commonRules)
                         == graphicsRules,
                     "multi-line property values must be rejected rather than injecting SGR statements");

        const QVariantMap highProfile = qualityProfiles.value(QStringLiteral("VisualQualityHigh")).toMap();
        const QVariantList highObjectQuality = highProfile.value(QStringLiteral("ObjectQuality")).toList();
        QSet<QString> highObjectValues;
        bool sawVramCondition = false;
        for (const QVariant& rawEntry : highObjectQuality) {
            const QVariantMap entry = rawEntry.toMap();
            highObjectValues.insert(entry.value(QStringLiteral("value")).toString());
            sawVramCondition = sawVramCondition ||
                entry.value(QStringLiteral("condition")).toString().contains(QStringLiteral("vMemoryLevel"));
        }
        ok &= expect(highObjectQuality.size() == 2 &&
                     highObjectValues.contains(QStringLiteral("$High")) &&
                     highObjectValues.contains(QStringLiteral("$Medium")) &&
                     sawVramCondition,
                     "High profile must retain both EA ObjectQuality values and their VRAM conditions");

        const QVariantMap ultraProfile = qualityProfiles.value(QStringLiteral("visualQualityUltra")).toMap();
        const QVariantList ultraSimQuality = ultraProfile.value(QStringLiteral("SimQuality")).toList();
        QSet<QString> ultraSimValues;
        for (const QVariant& rawEntry : ultraSimQuality) {
            ultraSimValues.insert(rawEntry.toMap().value(QStringLiteral("value")).toString());
        }
        ok &= expect(ultraSimQuality.size() == 2 &&
                     ultraSimValues.contains(QStringLiteral("$VeryHigh")) &&
                     ultraSimValues.contains(QStringLiteral("$High")),
                     "Ultra profile must retain both EA SimQuality values selected by VRAM");

        QVariantMap highProfileOverrides;
        highProfileOverrides.insert(QStringLiteral("ObjectQuality"), QStringLiteral("$High"));
        highProfileOverrides.insert(QStringLiteral("TerrainSlopeScaling"), QStringLiteral("$Off"));
        QVariantMap customProfileOverrides;
        customProfileOverrides.insert(QStringLiteral("LightingQuality"), QStringLiteral("$VeryHigh"));
        QVariantMap profileOverrides;
        profileOverrides.insert(QStringLiteral("VisualQualityHigh"), highProfileOverrides);
        profileOverrides.insert(QStringLiteral("VisualQualityCustom"), customProfileOverrides);
        const QByteArray profilePatched = Sims4Sgr::patchQualityProfiles(graphicsRules, profileOverrides, commonRules);

        const int customStart = profilePatched.indexOf("setting $VisualQualityCustom");
        const int lowStart = profilePatched.indexOf("setting $VisualQualityLow");
        const int customOverride = profilePatched.indexOf("optionProp LightingQuality $VeryHigh", customStart);
        ok &= expect(customOverride > customStart && customOverride < lowStart,
                     "Custom profile overrides must be inserted inside Custom only");

        const int highStart = profilePatched.indexOf("setting $VisualQualityHigh");
        const int ultraStart = profilePatched.indexOf("setting $visualQualityUltra");
        const int highOverride = profilePatched.lastIndexOf("optionProp ObjectQuality $High", ultraStart);
        ok &= expect(highOverride > highStart && highOverride < ultraStart,
                     "High profile override must be appended after its conditional branches and before Ultra");
        const int slopeOverride = profilePatched.lastIndexOf("optionProp TerrainSlopeScaling $Off", ultraStart);
        ok &= expect(slopeOverride > highStart && slopeOverride < ultraStart,
                     "the common-file TerrainSlopeScaling option must also be editable inside each profile");
        ok &= expect(profilePatched.contains("if ($vMemoryLevel >= $vMemoryLevelMedium)"),
                     "editing a profile must preserve EA's original VRAM-dependent branch");

        QVariantMap invalidProfileValues;
        invalidProfileValues.insert(QStringLiteral("LightingQuality"), QStringLiteral("$NotAnEaSetting"));
        QVariantMap invalidProfileOverrides;
        invalidProfileOverrides.insert(QStringLiteral("VisualQualityHigh"), invalidProfileValues);
        invalidProfileOverrides.insert(QStringLiteral("UnknownProfile"), highProfileOverrides);
        ok &= expect(Sims4Sgr::patchQualityProfiles(graphicsRules, invalidProfileOverrides, commonRules) == graphicsRules,
                     "unknown profile names and undeclared setting values must be rejected");

        QVariantMap realGraphics;
        realGraphics.insert(QStringLiteral("LightingQuality"), QStringLiteral("$VeryHigh"));
        realGraphics.insert(QStringLiteral("ObjectQuality"), QStringLiteral("$High"));
        realGraphics.insert(QStringLiteral("ViewDistance"), QStringLiteral("$High"));
        realGraphics.insert(QStringLiteral("EdgeSmoothing"), QStringLiteral("$Off"));
        const QByteArray patchedGraphics = Sims4Sgr::patchSetOptions(graphicsRules, realGraphics);

        ok &= expect(patchedGraphics.startsWith(graphicsRules),
                     "real GraphicsRules.sgr must remain an unchanged byte prefix");
        ok &= expect(patchedGraphics.contains("setOption LightingQuality $VeryHigh"),
                     "EA LightingQuality block should accept $VeryHigh");
        ok &= expect(patchedGraphics.contains("setOption ObjectQuality $High"),
                     "EA ObjectQuality block should accept $High");
        ok &= expect(patchedGraphics.contains("setOption ViewDistance $High"),
                     "EA ViewDistance block should accept $High");
        ok &= expect(patchedGraphics.contains("setOption EdgeSmoothing $Off"),
                     "EA EdgeSmoothing block should accept $Off");

        QVariantMap wrongType;
        wrongType.insert(QStringLiteral("LightingQuality"), QStringLiteral("3"));
        wrongType.insert(QStringLiteral("FrameRateLimit"), QStringLiteral("200"));
        ok &= expect(Sims4Sgr::patchSetOptions(graphicsRules, wrongType) == graphicsRules,
                     "integer and unknown names must be rejected in GraphicsRules.sgr");
    }

    if (!commonRules.isEmpty()) {
        QVariantMap realCommon;
        realCommon.insert(QStringLiteral("ForceDX9"), QStringLiteral("$On"));
        realCommon.insert(QStringLiteral("VerticalSync"), QStringLiteral("$Off"));
        realCommon.insert(QStringLiteral("FrameRateLimit"), QStringLiteral("240"));
        const QByteArray patchedCommon = Sims4Sgr::patchSetOptions(commonRules, realCommon);

        ok &= expect(patchedCommon.startsWith(commonRules),
                     "real Ts4CommonRules.sgr must remain an unchanged byte prefix");
        ok &= expect(patchedCommon.contains("setOption ForceDX9 $On"),
                     "EA ForceDX9 block should accept $On");
        ok &= expect(patchedCommon.contains("setOption VerticalSync $Off"),
                     "EA VerticalSync block should accept $Off");
        ok &= expect(patchedCommon.contains("setOption FrameRateLimit 240"),
                     "EA FrameRateLimit integer block should accept 240");

        QVariantMap invalidCommon;
        invalidCommon.insert(QStringLiteral("FrameRateLimit"), QStringLiteral("$High"));
        invalidCommon.insert(QStringLiteral("ForceDX9"), QStringLiteral("2"));
        ok &= expect(Sims4Sgr::patchSetOptions(commonRules, invalidCommon) == commonRules,
                     "invalid enum/integer values must be rejected in Ts4CommonRules.sgr");
    }

    if (!graphicsRules.isEmpty() && !commonRules.isEmpty()) {
        // Values mirror the installed Options.ini layout. Each enum must map
        // through a literal EA seti constant to a setting token in its option block.
        const QByteArray optionsIni =
            "[unrelated]\n"
            "lightingquality=1\n"
            "[options]\n"
            "lightingquality=3\n"
            "generalreflections=3\n"
            "objectquality=3\n"
            "visualeffects=3\n"
            "postprocessing=0\n"
            "terrainquality=2\n"
            "edgesmoothing=3\n"
            "simquality=4\n"
            "viewdistance=3\n"
            "sceneresolution=3\n"
            "visualquality=0\n"
            "useuncompressedtextures=0\n"
            "advancedrendering=1\n"
            "usehidpi=1\n"
            "useosdpi=1\n"
            "fullscreen=1\n"
            "thundersnowstorms=1\n"
            "icyconditions=1\n"
            "dynamickeyboardlightingenabled=1\n"
            "razeroptionenabled=0\n"
            "npccivicvoting=1\n"
            "ecofootprintgameplay=1\n"
            "buildecoeffects=1\n"
            "lifestyleseffects=1\n"
            "dustsystem=1\n"
            "creatureaging=1\n"
            "storyprogressioneffects=1\n"
            "colorassisttype=0\n"
            "colorassistcontrast=2\n"
            "colorassistbrightness=2\n"
            "uiscale=100\n"
            "resolutionwidth=1920\n"
            "resolutionheight=1080\n"
            "resolutionrefresh=0\n"
            "verticalsync=1\n"
            "windowedfullscreen=0\n"
            "frameratelimit=200\n"
            "terrainslopescaling=1\n"
            "forcedx9=0\n"
            "disablescreensaverinfullscreenmode=1\n"
            "audioquality=3\n"
            "unknownquality=3\n"
            "[other]\n"
            "objectquality=1\n";

        const QVariantMap imported =
            Sims4OptionsIni::importSettings(optionsIni, graphicsRules, commonRules);
        const QVariantMap importedGraphics = imported.value(QStringLiteral("graphics")).toMap();
        const QVariantMap importedCommon = imported.value(QStringLiteral("common")).toMap();

        ok &= expect(importedGraphics.size() == 34,
                     "all 34 GraphicsRules options (30 enums and four integers) must import");
        ok &= expect(importedCommon.size() == 6,
                     "all six curated common display/engine options must import");

        const auto expectValue = [&ok](const QVariantMap& group,
                                       const QString& key,
                                       const QString& expected,
                                       const char* message) {
            ok &= expect(group.value(key).toString() == expected, message);
        };

        expectValue(importedGraphics, QStringLiteral("LightingQuality"), QStringLiteral("$High"),
                    "Options.ini LightingQuality=3 must map through EA seti High=3");
        expectValue(importedGraphics, QStringLiteral("GeneralReflections"), QStringLiteral("$High"),
                    "Options.ini GeneralReflections=3 must map to EA High");
        expectValue(importedGraphics, QStringLiteral("ObjectQuality"), QStringLiteral("$High"),
                    "Options.ini ObjectQuality=3 must map to EA High");
        expectValue(importedGraphics, QStringLiteral("VisualEffects"), QStringLiteral("$High"),
                    "Options.ini VisualEffects=3 must map to EA High");
        expectValue(importedGraphics, QStringLiteral("PostProcessing"), QStringLiteral("$Off"),
                    "Options.ini PostProcessing=0 must map to EA Off");
        expectValue(importedGraphics, QStringLiteral("TerrainQuality"), QStringLiteral("$Medium"),
                    "Options.ini TerrainQuality=2 must map to EA Medium");
        expectValue(importedGraphics, QStringLiteral("EdgeSmoothing"), QStringLiteral("$High"),
                    "Options.ini EdgeSmoothing=3 must map to EA High");
        expectValue(importedGraphics, QStringLiteral("SimQuality"), QStringLiteral("$VeryHigh"),
                    "Options.ini SimQuality=4 must map to EA VeryHigh");
        expectValue(importedGraphics, QStringLiteral("ViewDistance"), QStringLiteral("$High"),
                    "Options.ini ViewDistance=3 must map to EA High");
        expectValue(importedGraphics, QStringLiteral("SceneResolution"), QStringLiteral("$High"),
                    "Options.ini SceneResolution=3 must map to EA High");
        expectValue(importedGraphics, QStringLiteral("VisualQuality"),
                    QStringLiteral("$VisualQualityCustom"),
                    "Options.ini VisualQuality=0 must map to EA's Custom preset");
        expectValue(importedGraphics, QStringLiteral("UseUncompressedTextures"), QStringLiteral("$Off"),
                    "Options.ini texture toggle must map to EA Off");
        expectValue(importedGraphics, QStringLiteral("AdvancedRendering"), QStringLiteral("$On"),
                    "Options.ini AdvancedRendering must map to EA On");
        expectValue(importedGraphics, QStringLiteral("UseHiDpi"), QStringLiteral("$On"),
                    "Options.ini UseHiDpi must map to EA On");
        expectValue(importedGraphics, QStringLiteral("UseOSDpi"), QStringLiteral("$On"),
                    "Options.ini UseOSDpi must map to EA On");
        expectValue(importedGraphics, QStringLiteral("FullScreen"), QStringLiteral("$On"),
                    "Options.ini FullScreen must map to EA On");
        expectValue(importedGraphics, QStringLiteral("ThunderSnowStorms"), QStringLiteral("$On"),
                    "Options.ini ThunderSnowStorms must map to EA On");
        expectValue(importedGraphics, QStringLiteral("IcyConditions"), QStringLiteral("$On"),
                    "Options.ini IcyConditions must map to EA On");
        expectValue(importedGraphics, QStringLiteral("DynamicKeyboardLightingEnabled"), QStringLiteral("$On"),
                    "Options.ini DynamicKeyboardLightingEnabled must map to EA On");
        expectValue(importedGraphics, QStringLiteral("RazerOptionEnabled"), QStringLiteral("$Off"),
                    "Options.ini RazerOptionEnabled must map to EA Off");
        expectValue(importedGraphics, QStringLiteral("NPCCivicVoting"), QStringLiteral("$On"),
                    "Options.ini NPCCivicVoting must map to EA On");
        expectValue(importedGraphics, QStringLiteral("EcoFootprintGameplay"), QStringLiteral("$On"),
                    "Options.ini EcoFootprintGameplay must map to EA On");
        expectValue(importedGraphics, QStringLiteral("BuildEcoEffects"), QStringLiteral("$On"),
                    "Options.ini BuildEcoEffects must map to EA On");
        expectValue(importedGraphics, QStringLiteral("LifestylesEffects"), QStringLiteral("$On"),
                    "Options.ini LifestylesEffects must map to EA On");
        expectValue(importedGraphics, QStringLiteral("DustSystem"), QStringLiteral("$On"),
                    "Options.ini DustSystem must map to EA On");
        expectValue(importedGraphics, QStringLiteral("CreatureAging"), QStringLiteral("$On"),
                    "Options.ini CreatureAging must map to EA On");
        expectValue(importedGraphics, QStringLiteral("StoryProgressionEffects"), QStringLiteral("$On"),
                    "Options.ini StoryProgressionEffects must map to EA On");
        expectValue(importedGraphics, QStringLiteral("ColorAssistType"),
                    QStringLiteral("$NoColorVisionAssist"),
                    "Options.ini color-assist enum must use EA's named seti constant");
        expectValue(importedGraphics, QStringLiteral("ColorAssistContrast"), QStringLiteral("$Medium"),
                    "Options.ini color-assist contrast must map to EA Medium");
        expectValue(importedGraphics, QStringLiteral("ColorAssistBrightness"), QStringLiteral("$Medium"),
                    "Options.ini color-assist brightness must map to EA Medium");
        expectValue(importedGraphics, QStringLiteral("UiScale"), QStringLiteral("100"),
                    "integer UI scale must import directly");
        expectValue(importedGraphics, QStringLiteral("ResolutionWidth"), QStringLiteral("1920"),
                    "integer resolution width must import directly");
        expectValue(importedGraphics, QStringLiteral("ResolutionHeight"), QStringLiteral("1080"),
                    "integer resolution height must import directly");
        expectValue(importedGraphics, QStringLiteral("ResolutionRefresh"), QStringLiteral("0"),
                    "integer refresh value zero must import as the user's system-default value");
        ok &= expect(!importedGraphics.contains(QStringLiteral("UnknownQuality")),
                     "unknown option names must not be imported");
        const QByteArray outOfRangeRefresh =
            "[options]\nresolutionrefresh=4294967295\n";
        const QVariantMap rejectedRefresh =
            Sims4OptionsIni::importSettings(outOfRangeRefresh, graphicsRules, commonRules);
        ok &= expect(!rejectedRefresh.value(QStringLiteral("graphics")).toMap()
                         .contains(QStringLiteral("ResolutionRefresh")),
                     "uint32 sentinel outside the editor range must be rejected");

        expectValue(importedCommon, QStringLiteral("VerticalSync"), QStringLiteral("$On"),
                    "Options.ini VerticalSync must map using EA Off/On seti constants");
        expectValue(importedCommon, QStringLiteral("WindowedFullScreen"), QStringLiteral("$Off"),
                    "Options.ini WindowedFullScreen must map using EA Off/On seti constants");
        expectValue(importedCommon, QStringLiteral("FrameRateLimit"), QStringLiteral("200"),
                    "Options.ini frame-rate limit must import as a declared SGR integer");
        expectValue(importedCommon, QStringLiteral("TerrainSlopeScaling"), QStringLiteral("$On"),
                    "Options.ini TerrainSlopeScaling must map using EA Off/On seti constants");
        expectValue(importedCommon, QStringLiteral("ForceDX9"), QStringLiteral("$Off"),
                    "Options.ini ForceDX9 must map using EA Off/On seti constants");
        expectValue(importedCommon, QStringLiteral("DisableScreensaverInFullscreenMode"), QStringLiteral("$On"),
                    "Options.ini screensaver toggle must map using EA Off/On seti constants");
        ok &= expect(!importedCommon.contains(QStringLiteral("AudioQuality")),
                     "common-file audio settings must stay outside this graphics importer");

        QVariantMap granularAfterPreset;
        granularAfterPreset.insert(QStringLiteral("VisualQuality"), QStringLiteral("$VisualQualityCustom"));
        granularAfterPreset.insert(QStringLiteral("LightingQuality"), QStringLiteral("$VeryHigh"));
        granularAfterPreset.insert(QStringLiteral("ObjectQuality"), QStringLiteral("$High"));
        const QByteArray ordered = Sims4Sgr::patchSetOptions(graphicsRules, granularAfterPreset);
        const int presetPosition = ordered.lastIndexOf("setOption VisualQuality $VisualQualityCustom");
        const int lightingPosition = ordered.lastIndexOf("setOption LightingQuality $VeryHigh");
        const int objectPosition = ordered.lastIndexOf("setOption ObjectQuality $High");
        ok &= expect(presetPosition >= 0 && lightingPosition > presetPosition && objectPosition > presetPosition,
                     "VisualQuality preset must be written before granular settings so they take precedence");

        const QVariantMap invalidQuality =
            Sims4OptionsIni::importSettings(
                QByteArray("[options]\nlightingquality=99\nvisualquality=6\n"),
                graphicsRules, commonRules);
        const QVariantMap invalidQualityGraphics =
            invalidQuality.value(QStringLiteral("graphics")).toMap();
        ok &= expect(!invalidQualityGraphics.contains(QStringLiteral("LightingQuality")) &&
                     !invalidQualityGraphics.contains(QStringLiteral("VisualQuality")),
                     "numeric values without a matching declared setting must not be guessed");

        const QByteArray ambiguousGraphics =
            "seti Low 1\n"
            "seti Low 2\n"
            "option Quality\n"
            "    setting $Low\n"
            "end\n";
        const QVariantMap ambiguousImport = Sims4OptionsIni::importSettings(
            QByteArray("[options]\nquality=1\n"),
            ambiguousGraphics, QByteArray());
        ok &= expect(!ambiguousImport.value(QStringLiteral("graphics")).toMap()
                         .contains(QStringLiteral("Quality")),
                     "conflicting seti definitions must not be used for numeric import");

        const QByteArray conditionalGraphics =
            "if ($GPUVendor == 10de)\n"
            "    seti High 3\n"
            "endif\n"
            "option Quality\n"
            "    setting $Low\n"
            "    setting $High\n"
            "end\n";
        const QVariantMap conditionalImport = Sims4OptionsIni::importSettings(
            QByteArray("[options]\nquality=3\n"),
            conditionalGraphics, QByteArray());
        ok &= expect(!conditionalImport.value(QStringLiteral("graphics")).toMap()
                         .contains(QStringLiteral("Quality")),
                     "hardware-conditional seti declarations must not be used as global enum mappings");

        const QMap<QString, int> enumConstants =
            Sims4OptionsIni::parseEnumConstants(graphicsRules, commonRules);
        const QMap<QString, QString> onOffValues =
            Sims4OptionsIni::numericValuesForSettings(
                QStringList() << QStringLiteral("$Off") << QStringLiteral("$On"),
                enumConstants);
        ok &= expect(onOffValues.value(QStringLiteral("$Off")) == QStringLiteral("0") &&
                     onOffValues.value(QStringLiteral("$On")) == QStringLiteral("1"),
                     "Off/On must map to EA's binary seti values within their own option group");

        const QMap<QString, QString> qualityValues =
            Sims4OptionsIni::numericValuesForSettings(
                QStringList() << QStringLiteral("$Low")
                              << QStringLiteral("$Medium")
                              << QStringLiteral("$High")
                              << QStringLiteral("$VeryHigh"),
                enumConstants);
        ok &= expect(qualityValues.value(QStringLiteral("$Low")) == QStringLiteral("1") &&
                     qualityValues.value(QStringLiteral("$Medium")) == QStringLiteral("2") &&
                     qualityValues.value(QStringLiteral("$High")) == QStringLiteral("3") &&
                     qualityValues.value(QStringLiteral("$VeryHigh")) == QStringLiteral("4"),
                     "Low/Medium/High/VeryHigh must map to EA's quality seti values within their own option group");

        const QMap<QString, QString> visualQualityNumbers =
            Sims4OptionsIni::numericValuesForSettings(
                QStringList() << QStringLiteral("$VisualQualityCustom")
                              << QStringLiteral("$VisualQualityLow")
                              << QStringLiteral("$VisualQualityLowMedium")
                              << QStringLiteral("$VisualQualityMedium")
                              << QStringLiteral("$VisualQualityHigh")
                              << QStringLiteral("$visualQualityUltra"),
                enumConstants);
        ok &= expect(visualQualityNumbers.value(QStringLiteral("$VisualQualityCustom")) == QStringLiteral("0") &&
                     visualQualityNumbers.value(QStringLiteral("$VisualQualityLow")) == QStringLiteral("1") &&
                     visualQualityNumbers.value(QStringLiteral("$VisualQualityLowMedium")) == QStringLiteral("2") &&
                     visualQualityNumbers.value(QStringLiteral("$VisualQualityMedium")) == QStringLiteral("3") &&
                     visualQualityNumbers.value(QStringLiteral("$VisualQualityHigh")) == QStringLiteral("4") &&
                     visualQualityNumbers.value(QStringLiteral("$visualQualityUltra")) == QStringLiteral("5"),
                     "VisualQuality 0-5 map must match the six EA seti declarations");
    }

    if (!ok) return 1;
    std::cout << "Sims 4 SGR synthetic and EA-fixture regression tests passed." << std::endl;
    return 0;
}
