#include "cli_info.hpp"

#include <QString>
#include <QSysInfo>
#include <QtGlobal>

#include <algorithm>
#include <array>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#ifdef Q_OS_WIN
#define NOMINMAX
#include <windows.h>
#else
#include <sys/ioctl.h>
#include <unistd.h>
#endif

#include "cpp/InstalledPacks.hpp"

namespace {
std::optional<std::size_t> terminalWidth() noexcept
{
#ifdef Q_OS_WIN
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (!GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(info.srWindow.Right - info.srWindow.Left + 1);
#else
    if (!isatty(STDOUT_FILENO)) {
        return std::nullopt;
    }
    winsize size{};
    // Some terminals report 0, then the logo is left out
    ioctl(STDOUT_FILENO, TIOCGWINSZ, &size);
    return static_cast<std::size_t>(size.ws_col);
#endif
}

bool enableBold() noexcept
{
    if (qgetenv("TERM") == "dumb") {
        return false;
    }
#ifdef Q_OS_WIN
    const auto out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    return GetConsoleMode(out, &mode)
           && SetConsoleMode(out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#else
    return true;
#endif
}
} // namespace

namespace qtiva::utils::cli {
void printVersion() noexcept
{
    const std::string title = "qtiva " QTIVA_VERSION;
    const auto width = terminalWidth();
    if (!width.has_value()) {
        std::printf("%s\n", title.c_str());
        return;
    }

#if defined(Q_OS_MACOS)
    const std::string system = "macOS ";
#elif defined(Q_OS_LINUX)
    const std::string system = "Linux ";
#elif defined(Q_OS_WIN)
    const std::string system = "Windows ";
#endif
    const auto hostPacks = core::InstalledPacks::hostQtVersions().toStdString();
    const auto androidPacks = core::InstalledPacks::androidQtVersions().toStdString();

    std::vector<std::string> lines = {
        title,
        "GUI test automation for Qt applications",
        "",
        "Built with  Qt " QT_VERSION_STR,
        "Platform    " + system + QSysInfo::buildCpuArchitecture().toStdString(),
        "Agents      " + (hostPacks.empty() ? "not found" : "Qt " + hostPacks),
    };
    if (!androidPacks.empty()) {
        lines.push_back("Android     Qt " + androidPacks);
    }
    lines.insert(lines.end(), { "License     GPL-3.0", "", "https://github.com/lildannita/qtiva" });

    constexpr std::size_t kLogoWidth = 24;
    // clang-format off
    constexpr std::array<const char *, 11> kLogo = {
        "            ⣾⣷⣦⣄        ",
        "   ⢠⣴⣶⣶⣤⣄⡀   ⠉⣿⣿⣧⣤⣤⣄    ",
        "   ⠙⠿⠛⠛⠛⢻⣿⣷⣶⣶⣾⣿⣿⣿⠉⣿⠉⣷⡄  ",
        "  ⣀⣠⣤⣤⣤⣤⣼⣿⣿⣿⣿⣿⣿⠟⠛⠿⣿⣿⣿⣷  ",
        "⢠⣿⣿⠿⠛⠻⢿⣿⣿⣿⠿⠛⠛⠋⠁   ⠘⣿⣿⡿  ",
        " ⠉⠁  ⢀⣼⡿⠋         ⣼⡿⠿⣇  ",
        " ⢀⣠⣤⡀⣾⣿⠁        ⣠⣾⡿⠁⢰⣿⡆ ",
        "⢠⣿⣿⣿⣿⣾⣿⣦⡀    ⢀⣠⣾⣿⣿⠁ ⠘⠻⠋ ",
        "⠻⣿⠟ ⠙⠛⠛⠛⠿⢷⣶⣶⠿⠿⢿⣿⣿⣿⡀     ",
        "               ⠈⠙⢿⣷⣦⣤⣤⣤⡄",
        "                  ⠉⠻⠿⢿⠿⠏",
    };
    // clang-format on

    std::size_t textWidth = 0;
    for (const auto &line : lines) {
        textWidth = std::max(textWidth, line.size());
    }
    if (enableBold()) {
        lines.front() = "\x1b[1m" + title + "\x1b[0m";
    }

    constexpr std::size_t gap = 3;
    if (*width < kLogoWidth + gap + textWidth) {
        for (const auto &line : lines) {
            std::printf("%s\n", line.c_str());
        }
        return;
    }

    // The text starts one row below the top of the logo
    lines.insert(lines.begin(), "");
    lines.resize(std::max(lines.size(), kLogo.size()));
    for (std::size_t i = 0; i < lines.size(); i++) {
        const std::string logo = i < kLogo.size() ? kLogo[i] : std::string(kLogoWidth, ' ');
        std::printf("%s%s%s\n", logo.c_str(), std::string(gap, ' ').c_str(), lines[i].c_str());
    }
}
} // namespace qtiva::utils::cli
