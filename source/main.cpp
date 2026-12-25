#include "mcpracktui/AgentTools.h"
#include "mcpracktui/AppShell.h"
#include "mcpracktui/i18n.h"

#include <iostream>
#include <string>

#include <unistd.h>

int main(int argc, char **argv) {
    mcpracktui::initI18n();
    mcpracktui::runAgentLauncher(); // a terminal window starting its agent
    std::string envFile;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            std::cout << "Usage: mcprack-tui [--envfile=PATH] [--version]\n\n"
                      << _("Settings are read from MCPRACK_URL and MCPRACK_TOKEN, ~/.config/mcprack/client.env and\n"
                           "/etc/mcprack/client.env. With --envfile only that file is used.")
                      << '\n';
            return 0;
        }
        if (arg == "--version") {
            std::cout << "mcprack-tui " MCPRACK_TUI_VERSION "\n";
            return 0;
        }
        if (arg.compare(0, 10, "--envfile=") == 0 && arg.size() > 10) {
            envFile = arg.substr(10);
        } else {
            std::cerr << "mcprack-tui: " << _("unknown option:") << ' ' << arg << '\n';
            return 2;
        }
    }
    if (isatty(STDIN_FILENO) == 0 || isatty(STDOUT_FILENO) == 0) {
        std::cerr << "mcprack-tui: " << _("a terminal is required") << '\n';
        return 1;
    }
    // Fixed colors, matching WindowColors.cpp.
    tvw::setTheme(tvw::ThemeMode::Dark);
    mcpracktui::McprackApp app(mcpracktui::loadSettings(envFile));
    app.run();
    return 0;
}
