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
constexpr unsigned short cmEntityChat = 1212;
constexpr unsigned short cmEntityChatAll = 1213;

constexpr unsigned short cmFormOk = 1220;
constexpr unsigned short cmFormNextPage = 1221;
constexpr unsigned short cmFormPrevPage = 1222;

constexpr unsigned short cmSaveToFile = 1230;
constexpr unsigned short cmCheckAll = 1231;
constexpr unsigned short cmCheckNone = 1232;
constexpr unsigned short cmAboutOpen = 1233;

constexpr unsigned short cmNewChat = 1110;
constexpr unsigned short cmSavedChats = 1111;
constexpr unsigned short cmChatWithModel = 1112; // infoPtr: std::string, the model
// infoPtr: std::vector<std::string>, the models to chat with side by side
constexpr unsigned short cmChatWithModels = 1113;

constexpr unsigned short cmChatSend = 1240;
constexpr unsigned short cmChatStop = 1241;
constexpr unsigned short cmChatModel = 1242;
constexpr unsigned short cmChatCopy = 1243;
constexpr unsigned short cmChatSave = 1244;
constexpr unsigned short cmChatOpen = 1245;
constexpr unsigned short cmChatDelete = 1246;
constexpr unsigned short cmChatArtifacts = 1249;
constexpr unsigned short cmChatSource = 1268; // formatted answers or their source
constexpr unsigned short cmChatGroup = 1269; // the MCP servers of the chat
constexpr unsigned short cmChatAllow = 1270;
constexpr unsigned short cmChatAllowAlways = 1271;
constexpr unsigned short cmChatDeny = 1272;
constexpr unsigned short cmSyncStop = 1247;
constexpr unsigned short cmSyncClose = 1248;

constexpr unsigned short cmBroadcast = 1250;
constexpr unsigned short cmBroadcastSend = 1251;
constexpr unsigned short cmBroadcastReset = 1252;
constexpr unsigned short cmBroadcastResults = 1253;
constexpr unsigned short cmBenchmark = 1266;
constexpr unsigned short cmBenchmarkResults = 1267;
constexpr unsigned short cmCompareRuns = 1263;
constexpr unsigned short cmHandover = 1264;
constexpr unsigned short cmSavedFiles = 1265;
constexpr unsigned short cmRunOpen = 1254;
constexpr unsigned short cmRunSummary = 1255;
constexpr unsigned short cmRunExport = 1256;
constexpr unsigned short cmRunEdit = 1257;
constexpr unsigned short cmRunAnswer = 1258;
constexpr unsigned short cmRunPrompt = 1259;
constexpr unsigned short cmRatePass = 1260;
constexpr unsigned short cmRatePartial = 1261;
constexpr unsigned short cmRateFail = 1262;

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
