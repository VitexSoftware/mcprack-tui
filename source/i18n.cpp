#include "mcpracktui/i18n.h"
#include "mcpracktui/Util.h"

#include <cstdlib>
#include <cstring>
#include <initializer_list>

#include <sys/stat.h>

// Counts catalog changes in GNU gettext, also the FreeBSD port of it.
#if defined(__GLIBC__) || defined(__FreeBSD__)
extern "C" int _nl_msg_cat_cntr;
#endif

namespace mcpracktui {

namespace {

bool isDirectory(const std::string &path) {
    struct stat st{};
    return ::stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool trySetLocale(std::initializer_list<const char *> candidates) {
    for (const char *candidate : candidates) {
        if (setlocale(LC_ALL, candidate) != nullptr) {
            return true;
        }
    }
    return false;
}

} // namespace

std::string executableDir() {
    const std::string exe = executablePath();
    const std::size_t slash = exe.find_last_of('/');
    return slash == std::string::npos ? std::string() : exe.substr(0, slash);
}

std::string localeDir() {
    if (const char *override_ = std::getenv("MCPRACK_TUI_LOCALEDIR")) {
        return override_;
    }
    const std::string exeDir = executableDir();
    if (!exeDir.empty() && isDirectory(exeDir + "/locale")) {
        return exeDir + "/locale";
    }
#ifndef MCPRACK_TUI_LOCALEDIR
#define MCPRACK_TUI_LOCALEDIR "/usr/share/locale"
#endif
    return MCPRACK_TUI_LOCALEDIR;
}

// LANGUAGE as the user started us, for the "system" choice.
static bool hadLanguage = false;
static std::string startLanguage;

void initI18n() {
    if (const char *value = std::getenv("LANGUAGE")) {
        hadLanguage = true;
        startLanguage = value;
    }
    setlocale(LC_ALL, "");
    const char *current = setlocale(LC_ALL, nullptr);
    if (current == nullptr || std::strcmp(current, "C") == 0 || std::strcmp(current, "POSIX") == 0) {
        setlocale(LC_ALL, "C.UTF-8");
    }
    bindtextdomain(MCPRACK_TUI_GETTEXT_DOMAIN, localeDir().c_str());
    bind_textdomain_codeset(MCPRACK_TUI_GETTEXT_DOMAIN, "UTF-8");
    textdomain(MCPRACK_TUI_GETTEXT_DOMAIN);
}

void setLanguage(const std::string &lang) {
    if (lang.empty()) {
        if (hadLanguage) {
            setenv("LANGUAGE", startLanguage.c_str(), 1);
        } else {
            unsetenv("LANGUAGE");
        }
        setlocale(LC_ALL, "");
    } else {
        setenv("LANGUAGE", lang.c_str(), 1);
        if (lang == "cs") {
            trySetLocale({"cs_CZ.UTF-8", "cs_CZ.utf8", "cs_CZ"});
        } else if (lang == "en") {
            trySetLocale({"en_US.UTF-8", "en_US.utf8", "en_GB.UTF-8", "en_GB.utf8"});
        }
    }
#if defined(__GLIBC__) || defined(__FreeBSD__)
    ++_nl_msg_cat_cntr;
#endif
}

} // namespace mcpracktui
