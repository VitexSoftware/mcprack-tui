#pragma once

namespace mcpracktui {

// Turbo Vision can only disable commands below 256, so everything that needs
// an administrator lives in 110..139 (see McprackApp::applyAdmin()).
constexpr unsigned short cmAdminFirst = 110;
constexpr unsigned short cmAdminServers = 110;
constexpr unsigned short cmAdminUsers = 111;
constexpr unsigned short cmAdminRequests = 112;
constexpr unsigned short cmAdminTemplates = 113;
constexpr unsigned short cmAdminInstances = 114;
constexpr unsigned short cmAdminLlmModels = 115;
constexpr unsigned short cmAdminLlmBackends = 116;
constexpr unsigned short cmAdminLlmUsage = 117;
constexpr unsigned short cmAdminAudit = 118;
constexpr unsigned short cmAdminLast = 118;

constexpr unsigned short cmMinimizeAll = 200;
constexpr unsigned short cmRestoreWindows = 201;
constexpr unsigned short cmCloseWindows = 202;

constexpr unsigned short cmShowStatus = 1000;
constexpr unsigned short cmShowAbout = 1001;
constexpr unsigned short cmConnection = 1002;

constexpr unsigned short cmOpenCatalog = 1100;
constexpr unsigned short cmOpenInstances = 1101;
constexpr unsigned short cmOpenRequests = 1102;
constexpr unsigned short cmOpenSkills = 1103;
constexpr unsigned short cmOpenTokens = 1104;
constexpr unsigned short cmOpenClientConfig = 1105;
constexpr unsigned short cmOpenLlmModels = 1106;
constexpr unsigned short cmOpenLlmUsage = 1107;

constexpr unsigned short cmEntityRefresh = 1200;
constexpr unsigned short cmEntityNew = 1201;
constexpr unsigned short cmEntityEdit = 1202;
constexpr unsigned short cmEntityDelete = 1203;
constexpr unsigned short cmEntityPrevPage = 1205;
constexpr unsigned short cmEntityNextPage = 1206;
constexpr unsigned short cmEntityActionsMenu = 1210;
constexpr unsigned short cmEntityApplyFilter = 1211;

constexpr unsigned short cmFormOk = 1220;
constexpr unsigned short cmFormNextPage = 1221;
constexpr unsigned short cmFormPrevPage = 1222;

constexpr unsigned short cmSaveToFile = 1230;
constexpr unsigned short cmCheckAll = 1231;
constexpr unsigned short cmCheckNone = 1232;
constexpr unsigned short cmAboutOpen = 1233;

constexpr unsigned short cmLangSystem = 1300;
constexpr unsigned short cmLangEnglish = 1301;
constexpr unsigned short cmLangCzech = 1302;

} // namespace mcpracktui
