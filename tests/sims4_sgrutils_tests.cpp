#include "sgrutils.h"
#include <QtCore/QCoreApplication>
#include <QtCore/QVariantMap>
#include <iostream>

static bool expect(bool condition, const char* message)
{
    if (condition) return true;
    std::cerr << "FAILED: " << message << std::endl;
    return false;
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    const QByteArray source =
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

    bool ok = true;
    QVariantMap valid;
    valid.insert(QStringLiteral("Quality"), QStringLiteral("$High"));
    valid.insert(QStringLiteral("FrameRateLimit"), QStringLiteral("240"));
    const QByteArray output = Sims4Sgr::patchSetOptions(source, valid);
    ok &= expect(output.startsWith(source), "original EA SGR bytes must remain unchanged");
    ok &= expect(output.contains("setOption Quality $High\r\n"), "EA-declared discrete token should be written");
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
    const QByteArray rejected = Sims4Sgr::patchSetOptions(source, invalid);
    ok &= expect(rejected == source, "negative, overflowing, invalid enum and unknown values must not be emitted");

    QVariantMap boundary;
    boundary.insert(QStringLiteral("FrameRateLimit"), QStringLiteral("2147483647"));
    const QByteArray boundaryOutput = Sims4Sgr::patchSetOptions(source, boundary);
    ok &= expect(boundaryOutput.contains("setOption FrameRateLimit 2147483647\r\n"),
                 "INT_MAX should be accepted for an EA integer option");

    const QByteArray noFinalNewline = "option UiScale\n integer 100\nend";
    QVariantMap scale;
    scale.insert(QStringLiteral("UiScale"), QStringLiteral("125"));
    const QByteArray lfOutput = Sims4Sgr::patchSetOptions(noFinalNewline, scale);
    ok &= expect(lfOutput.startsWith(noFinalNewline + "\n"), "LF source without final newline should be separated correctly");

    if (!ok) return 1;
    std::cout << "Sims 4 SGR writer regression tests passed." << std::endl;
    return 0;
}
