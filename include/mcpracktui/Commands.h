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

// Active while a terminal window is focused; contiguous, and below 256.
constexpr unsigned short cmTerminalGrab = 210;
constexpr unsigned short cmTerminalRelease = 211;
constexpr unsigned short cmTerminalStartSelection = 212;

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

constexpr unsigned short cmNewChat = 1110;
constexpr unsigned short cmSavedChats = 1111;

constexpr unsigned short cmChatSend = 1240;
constexpr unsigned short cmChatStop = 1241;
constexpr unsigned short cmChatModel = 1242;
constexpr unsigned short cmChatCopy = 1243;
constexpr unsigned short cmChatSave = 1244;
constexpr unsigned short cmChatOpen = 1245;
constexpr unsigned short cmChatDelete = 1246;
constexpr unsigned short cmSyncStop = 1247;
constexpr unsigned short cmSyncClose = 1248;

// One command per installed synchronisation tool.
constexpr unsigned short cmSyncFirst = 1400;
constexpr unsigned short cmSyncLast = 1431;

constexpr unsigned short cmTerminalCheck = 1500;
constexpr unsigned short cmTerminalUpdated = 1501;
constexpr unsigned short cmTerminalCopy = 1502;
constexpr unsigned short cmTerminalCancel = 1503;

// One command per installed agent.
constexpr unsigned short cmAgentFirst = 1450;
constexpr unsigned short cmAgentLast = 1465;

constexpr unsigned short cmLangSystem = 1300;
constexpr unsigned short cmLangEnglish = 1301;
constexpr unsigned short cmLangCzech = 1302;

} // namespace mcpracktui
