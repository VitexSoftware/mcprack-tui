#pragma once

#include <libintl.h>
#include <locale.h>

#include <string>

#ifndef MCPRACK_TUI_GETTEXT_DOMAIN
#define MCPRACK_TUI_GETTEXT_DOMAIN "mcprack-tui"
#endif

#define _(s) gettext(s)
#define N_(s) (s)

namespace mcpracktui {

void initI18n();
void setLanguage(const std::string &lang);

} // namespace mcpracktui
