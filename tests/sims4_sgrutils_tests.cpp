#include "sgrutils.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QFile>
#include <QtCore/QVariantMap>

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

    if (!ok) return 1;
    std::cout << "Sims 4 SGR synthetic and EA-fixture regression tests passed." << std::endl;
    return 0;
}
