#include "mcpracktui/AboutView.h"
#include "mcpracktui/AppButton.h"
#include "mcpracktui/Commands.h"
#include "mcpracktui/i18n.h"

#include <csignal>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace mcpracktui {

namespace {

struct Link {
    const char *name;
    const char *url;
};

constexpr Link kLinks[] = {
    {"mcprack-tui", "https://github.com/VitexSoftware/mcprack-tui"},
    {"mcprack", "https://github.com/VitexSoftware/mcprack"},
    {"Turbo Vision", "https://github.com/magiblot/tvision"},
    {"libcurl", "https://curl.se/libcurl/"},
    {"nlohmann/json", "https://github.com/nlohmann/json"},
    {"MD4C", "https://github.com/mity/md4c"},
};

// Detached and silent, so that nothing writes over the screen.
void openUrl(const char *url) {
    const pid_t pid = ::fork();
    if (pid == 0) {
        if (::fork() == 0) {
            ::setsid();
            const int null = ::open("/dev/null", O_RDWR);
            for (int fd = 0; fd < 3; ++fd) {
                ::dup2(null, fd);
            }
            ::execlp("xdg-open", "xdg-open", url, static_cast<char *>(nullptr));
            ::_exit(127);
        }
        ::_exit(0);
    }
    if (pid > 0) {
        ::waitpid(pid, nullptr, 0);
    }
}

} // namespace

AboutView::AboutView() : TWindowInit(&TDialog::initFrame), AppDialog(TRect(0, 0, 70, 15), _("About")) {
    insert(new TStaticText(TRect(2, 2, 68, 3), "mcprack-tui " MCPRACK_TUI_VERSION "    MIT    Vitex Software"));
    insert(new TStaticText(TRect(2, 3, 68, 4), _("Space opens the link in a browser.")));
    links_ = new SimpleListViewer(TRect(2, 5, 67, 11), standardScrollBar(sbVertical | sbHandleKeyboard));
    std::vector<std::string> rows;
    for (const Link &link : kLinks) {
        rows.push_back(fit(link.name, 16) + link.url);
    }
    links_->setRows(std::move(rows));
    links_->focusItem(0);
    insert(links_);
    insert(new AppButton(TRect(53, 12, 67, 14), _("Close"), cmCancel, bfDefault));
    links_->select();
}

void AboutView::handleEvent(TEvent &event) {
    if (event.what == evBroadcast && event.message.command == cmListItemSelected) {
        openUrl(kLinks[links_->focused].url);
        clearEvent(event);
        return;
    }
    TDialog::handleEvent(event);
}

} // namespace mcpracktui
