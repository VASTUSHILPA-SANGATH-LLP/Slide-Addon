#include "APIEnvir.h"
#include "ACAPinc.h"

#include "ResourceIds.hpp"
#include "RS.hpp"
#include "DGModule.hpp"
#include "UniString.hpp"

#include "shilp_deck.h"

#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <direct.h>
#include <windows.h>
#elif defined(macintosh)
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static const GSResID AddOnInfoID          = ID_ADDON_INFO;
static const Int32   AddOnNameID          = 1;
static const Int32   AddOnDescriptionID   = 2;

static const short   AddOnMenuID          = ID_ADDON_MENU;
static const Int32   AddOnCommandID       = 1;

namespace {

static GS::UniString Utf8ToUniString (const char* utf8)
{
	if (utf8 == nullptr || *utf8 == '\0')
		return GS::UniString ();
	return GS::UniString (utf8, CC_UTF8);
}

static void EnsureDirExists (const std::string& path)
{
#if defined(_WIN32)
	_mkdir (path.c_str ());
#else
	mkdir (path.c_str (), 0755);
#endif
}

static std::string GetTempRootDir ()
{
	std::string base;
#if defined(_WIN32)
	const char* tmp = std::getenv ("TEMP");
	if (tmp == nullptr || *tmp == '\0') {
		tmp = std::getenv ("TMP");
	}
	base = (tmp != nullptr && *tmp != '\0') ? tmp : ".";
	const char sep = '\\';
#else
	const char* tmp = std::getenv ("TMPDIR");
	base = (tmp != nullptr && *tmp != '\0') ? tmp : "/tmp";
	const char sep = '/';
#endif
	while (!base.empty () && (base.back () == '/' || base.back () == '\\')) {
		base.pop_back ();
	}
	const std::string root = base + sep + "ShilpSendToKeynote";
	EnsureDirExists (root);
	return root;
}

static char PathSep ()
{
#if defined(_WIN32)
	return '\\';
#else
	return '/';
#endif
}

static std::string CreateUniqueTempFolder ()
{
	const std::string root = GetTempRootDir ();
	const auto ms = std::chrono::duration_cast<std::chrono::milliseconds> (
		std::chrono::system_clock::now ().time_since_epoch ()
	).count ();
	const std::string folder = root + PathSep () + std::to_string (ms);
	EnsureDirExists (folder);
	return folder;
}

static std::string GetBundleResourcesDir ()
{
#if defined(macintosh)
	Dl_info dlInfo = {};
	if (dladdr (reinterpret_cast<const void*> (&GetBundleResourcesDir), &dlInfo) != 0 && dlInfo.dli_fname != nullptr) {
		std::string exePath (dlInfo.dli_fname);
		const size_t macosPos = exePath.rfind ("/Contents/MacOS/");
		if (macosPos != std::string::npos) {
			return exePath.substr (0, macosPos) + "/Contents/Resources";
		}
	}
	CFBundleRef bundle = CFBundleGetBundleWithIdentifier (CFSTR ("com.graphisoft.sendtokeynote"));
	if (bundle != nullptr) {
		CFURLRef resUrl = CFBundleCopyResourcesDirectoryURL (bundle);
		if (resUrl != nullptr) {
			char buf[4096] = {0};
			if (CFURLGetFileSystemRepresentation (resUrl, true, reinterpret_cast<UInt8*> (buf), sizeof (buf))) {
				CFRelease (resUrl);
				return std::string (buf);
			}
			CFRelease (resUrl);
		}
	}
#endif
	return std::string ();
}

static bool EqualsIgnoreCase (const char* a, const char* b)
{
	if (a == nullptr || b == nullptr)
		return false;
	while (*a != '\0' && *b != '\0') {
		if (std::tolower (static_cast<unsigned char> (*a)) != std::tolower (static_cast<unsigned char> (*b)))
			return false;
		++a;
		++b;
	}
	return *a == '\0' && *b == '\0';
}

static GSErrCode FindKeynotePublisherSet (API_NavigatorSet& outSet)
{
	Int32 count = 0;
#ifdef ServerMainVers_2700
	GSErrCode err = ACAPI_Navigator_GetNavigatorSetNum (&count);
#else
	GSErrCode err = ACAPI_Navigator (APINavigator_GetNavigatorSetNumID, &count, nullptr);
#endif
	if (err != NoError) {
		return err;
	}

	for (Int32 i = 0; i < count; ++i) {
		API_NavigatorSet set = {};
		set.mapId = API_PublisherSets;
		Int32 idx = i;
#ifdef ServerMainVers_2700
		err = ACAPI_Navigator_GetNavigatorSet (&set, &idx);
#else
		err = ACAPI_Navigator (APINavigator_GetNavigatorSetID, &set, &idx);
#endif
		if (err == NoError && EqualsIgnoreCase (set.name, "Keynote")) {
			outSet = set;
			return NoError;
		}
	}

	return APIERR_BADNAME;
}

static GSErrCode PublishSetToFolder (const API_NavigatorSet& set, const std::string& outputFolder)
{
	API_PublishPars publishPars = {};
	publishPars.guid = set.rootGuid;
	IO::Location loc (Utf8ToUniString (outputFolder.c_str ()));
	publishPars.path = &loc;

#ifdef ServerMainVers_2700
	return ACAPI_ProjectOperation_Publish (&publishPars, nullptr);
#else
	return ACAPI_Automate (APIDo_PublishID, &publishPars, nullptr);
#endif
}

static void RunSendToKeynote ()
{
	API_NavigatorSet keynoteSet = {};
	GSErrCode findErr = FindKeynotePublisherSet (keynoteSet);
	if (findErr != NoError) {
		DGAlert (
			DG_WARNING,
			GS::UniString ("Send to Keynote"),
			GS::UniString ("No Publisher Set named \"Keynote\" was found."),
			GS::UniString ("Open Organizer -> Publisher Sets, create a set named \"Keynote\" with your layouts set to PDF format, and try again."),
			GS::UniString ("OK")
		);
		return;
	}

	const std::string tempFolder = CreateUniqueTempFolder ();
	GSErrCode pubErr = PublishSetToFolder (keynoteSet, tempFolder);
	if (pubErr != NoError) {
		DGAlert (
			DG_ERROR,
			GS::UniString ("Send to Keynote"),
			GS::UniString ("Publishing the \"Keynote\" set failed."),
			GS::UniString ("Check that your \"Keynote\" Publisher Set has valid layouts and PDF output format, then try again."),
			GS::UniString ("OK")
		);
		return;
	}

#if defined(_WIN32)
	const std::string outPptxUtf8 = tempFolder + "\\Archicad_Deck.pptx";
#else
	const std::string outPptxUtf8 = tempFolder + "/Archicad_Deck.pptx";
#endif
	const std::string resDirUtf8 = GetBundleResourcesDir ();

	char errBuf[2048] = {0};
	int32_t rc = shilp_deck_build_from_folder (
		tempFolder.c_str (),
		outPptxUtf8.c_str (),
		resDirUtf8.empty () ? nullptr : resDirUtf8.c_str (),
		errBuf,
		sizeof (errBuf)
	);

	if (rc != 0) {
		GS::UniString detail = errBuf[0] != '\0'
			? Utf8ToUniString (errBuf)
			: GS::UniString ("Unknown error while building the slide deck.");
		DGAlert (
			DG_ERROR,
			GS::UniString ("Send to Keynote"),
			GS::UniString ("Could not open slide deck."),
			detail,
			GS::UniString ("OK")
		);
	}
}

#if defined(ServerMainVers_2600)

#if defined(_WIN32)
static std::wstring Utf8ToWide (const std::string& utf8)
{
	if (utf8.empty ())
		return std::wstring ();
	const int needed = MultiByteToWideChar (CP_UTF8, 0, utf8.c_str (), -1, nullptr, 0);
	if (needed <= 1)
		return std::wstring ();
	std::wstring wide (static_cast<size_t> (needed - 1), L'\0');
	MultiByteToWideChar (CP_UTF8, 0, utf8.c_str (), -1, &wide[0], needed);
	return wide;
}
#endif

static void RemoveFileUtf8 (const std::string& path)
{
#if defined(_WIN32)
	const std::wstring wpath = Utf8ToWide (path);
	if (!wpath.empty ()) {
		_wremove (wpath.c_str ());
	} else {
		std::remove (path.c_str ());
	}
#else
	std::remove (path.c_str ());
#endif
}

static void RemoveDirUtf8 (const std::string& path)
{
#if defined(_WIN32)
	const std::wstring wpath = Utf8ToWide (path);
	if (!wpath.empty ()) {
		_wrmdir (wpath.c_str ());
	} else {
		_rmdir (path.c_str ());
	}
#else
	rmdir (path.c_str ());
#endif
}

static bool WriteHiddenPlaceholderUtf8 (const std::string& path)
{
	static const char kPlaceholder[2048] = {0};
#if defined(_WIN32)
	const std::wstring wpath = Utf8ToWide (path);
	FILE* ph = wpath.empty () ? std::fopen (path.c_str (), "wb") : _wfopen (wpath.c_str (), L"wb");
	if (ph == nullptr)
		return false;
	const size_t written = std::fwrite (kPlaceholder, 1, sizeof (kPlaceholder), ph);
	std::fclose (ph);
	if (written != sizeof (kPlaceholder))
		return false;
	if (!wpath.empty ()) {
		SetFileAttributesW (wpath.c_str (), FILE_ATTRIBUTE_HIDDEN);
	} else {
		SetFileAttributesA (path.c_str (), FILE_ATTRIBUTE_HIDDEN);
	}
	return true;
#else
	FILE* ph = std::fopen (path.c_str (), "wb");
	if (ph == nullptr)
		return false;
	const size_t written = std::fwrite (kPlaceholder, 1, sizeof (kPlaceholder), ph);
	std::fclose (ph);
	if (written != sizeof (kPlaceholder))
		return false;
#if defined(macintosh)
	chflags (path.c_str (), UF_HIDDEN);
#endif
	return true;
#endif
}

static const char* kMimePowerPoint = "application/vnd.sangath.powerpoint";
#if defined(macintosh)
static const char* kMimeKeynote = "application/vnd.sangath.keynote";
#endif

static const GSType kDeckExportCmdID  = 'DECK';
static const Int32  kDeckExportCmdVer = 1;

struct PendingSlide {
	API_WindowInfo dbInfo;
	std::string    layoutPath;
};

struct PendingBatch {
	std::string               parentDir;
	std::string               formatExt;
	std::vector<PendingSlide> items;
	std::vector<std::string>  placeholderPaths;
};

static std::vector<PendingBatch> g_pendingBatches;
static bool                      g_exportScheduled = false;

static int64_t NowMs ()
{
	return std::chrono::duration_cast<std::chrono::milliseconds> (
		std::chrono::system_clock::now ().time_since_epoch ()
	).count ();
}

static void AppendPublishLog (const char* line)
{
	const std::string logPath = GetTempRootDir () + PathSep () + "publish_debug.log";
	FILE* fp = std::fopen (logPath.c_str (), "a");
	if (fp == nullptr)
		return;
	std::fprintf (fp, "%lld\t%s\n", static_cast<long long> (NowMs ()), line != nullptr ? line : "");
	std::fclose (fp);
}

static std::string GetParentDir (const std::string& filePath)
{
	const size_t pos = filePath.find_last_of ("/\\");
	if (pos == std::string::npos)
		return ".";
	if (pos == 0)
		return filePath.substr (0, 1);
	return filePath.substr (0, pos);
}

static GSErrCode GetActiveDatabaseInfo (API_WindowInfo& outInfo)
{
	outInfo = {};
#if defined(ServerMainVers_2700)
	GSErrCode err = ACAPI_Database_GetCurrentDatabase (&outInfo);
	if (err != NoError || outInfo.typeID == API_ZombieWindowID) {
		outInfo = {};
		err = ACAPI_Window_GetCurrentWindow (&outInfo);
	}
	return err;
#else
	GSErrCode err = ACAPI_Database (APIDb_GetCurrentDatabaseID, &outInfo);
	if (err != NoError || outInfo.typeID == API_ZombieWindowID) {
		outInfo = {};
		err = ACAPI_Database (APIDb_GetCurrentWindowID, &outInfo);
	}
	return err;
#endif
}

static GSErrCode SwitchToWindow (const API_WindowInfo& winInfo)
{
	API_WindowInfo target = winInfo;
#if defined(ServerMainVers_2700)
	return ACAPI_Window_ChangeWindow (&target);
#else
	return ACAPI_Automate (APIDo_ChangeWindowID, &target, nullptr);
#endif
}

static GSErrCode ExportCurrentToHiddenPdf (const std::string& pdfPath)
{
	API_FileSavePars fsp = {};
	fsp.fileTypeID = APIFType_PdfFile;
	IO::Location pdfLoc (Utf8ToUniString (pdfPath.c_str ()));
	fsp.file = &pdfLoc;

	// Attempt 1: let Archicad use the layout's native sheet size
#if defined(ServerMainVers_2700)
	GSErrCode err = ACAPI_ProjectOperation_Save (&fsp);
#else
	GSErrCode err = ACAPI_Automate (APIDo_SaveID, &fsp, nullptr);
#endif
	if (err == NoError) {
		AppendPublishLog ("savePdf attempt1 (native size) OK");
		return NoError;
	}

	char msg1[256] = {0};
	std::snprintf (msg1, sizeof (msg1), "savePdf attempt1 failed err=%d (0x%X)", static_cast<int> (err), static_cast<unsigned int> (err));
	AppendPublishLog (msg1);

	// Attempt 2: explicit valid A2 landscape dimensions
	API_SavePars_Pdf pdfPars = {};
	pdfPars.sizeX = 594.0f;
	pdfPars.sizeY = 420.0f;
	pdfPars.leftMargin = 0.0f;
	pdfPars.topMargin = 0.0f;
	pdfPars.rightMargin = 0.0f;
	pdfPars.bottomMargin = 0.0f;

#if defined(ServerMainVers_2700)
	err = ACAPI_ProjectOperation_Save (&fsp, &pdfPars);
#else
	err = ACAPI_Automate (APIDo_SaveID, &fsp, &pdfPars);
#endif
	char msg2[256] = {0};
	std::snprintf (msg2, sizeof (msg2), "savePdf attempt2 (A2) err=%d (0x%X)", static_cast<int> (err), static_cast<unsigned int> (err));
	AppendPublishLog (msg2);
	return err;
}

static GSErrCode DeckExportModulCommandProc (GSHandle params, GSPtr resultData, bool silentMode)
{
	(void)params;
	(void)resultData;
	(void)silentMode;

	std::vector<PendingBatch> batches;
	batches.swap (g_pendingBatches);
	g_exportScheduled = false;

	if (batches.empty ()) {
		AppendPublishLog ("deferred: empty batch");
		return NoError;
	}

	API_WindowInfo origWin = {};
	const bool haveOrigWin = (GetActiveDatabaseInfo (origWin) == NoError && origWin.typeID != API_ZombieWindowID);

	std::string summaryLines;
	int totalDecksBuilt = 0;

	for (size_t b = 0; b < batches.size (); ++b) {
		const PendingBatch& batch = batches[b];
		if (batch.items.empty ()) {
			continue;
		}

		// Remove the temporary placeholders created so Publisher showed "Saved" instead of "Failed"
		for (size_t p = 0; p < batch.placeholderPaths.size (); ++p) {
			RemoveFileUtf8 (batch.placeholderPaths[p]);
		}

		const std::string sessionFolder = GetTempRootDir () + PathSep () + "pub_" + std::to_string (NowMs ()) + "_" + std::to_string (b);
		EnsureDirExists (sessionFolder);
		const std::string outDeckPath = batch.parentDir + PathSep () + "Archicad_Deck." + batch.formatExt;

		char startLine[1024] = {0};
		std::snprintf (startLine, sizeof (startLine), "deferred: batch %zu start count=%zu out=%s",
			b + 1, batch.items.size (), outDeckPath.c_str ());
		AppendPublishLog (startLine);

		// Auto-closing progress bar showing each layout name
		Int32 totalPhases = static_cast<Int32> (batch.items.size ());
		GS::UniString procTitle ("Building slide deck...");
#if defined(ServerMainVers_2700)
		(void)ACAPI_ProcessWindow_InitProcessWindow (&procTitle, &totalPhases);
#else
		(void)ACAPI_Interface (APIIo_InitProcessWindowID, &procTitle, &totalPhases);
#endif

		int exportedCount = 0;
		std::vector<std::string> exportedPdfPaths;
		for (size_t i = 0; i < batch.items.size (); ++i) {
			const PendingSlide& slide = batch.items[i];

			// Show the layout name in the progress bar
			GS::UniString slideName;
			if (slide.dbInfo.title[0] != 0) {
				slideName = GS::UniString (slide.dbInfo.title);
			} else {
				const size_t sepPos = slide.layoutPath.find_last_of ("/\\");
				const std::string base = (sepPos == std::string::npos)
					? slide.layoutPath
					: slide.layoutPath.substr (sepPos + 1);
				slideName = Utf8ToUniString (base.c_str ());
			}
			Int32 maxVal = 1;
#if defined(ServerMainVers_2700)
			(void)ACAPI_ProcessWindow_SetNextProcessPhase (&slideName, &maxVal);
#else
			(void)ACAPI_Interface (APIIo_SetNextProcessPhaseID, &slideName, &maxVal);
#endif

			GSErrCode swErr = SwitchToWindow (slide.dbInfo);
			char swMsg[256] = {0};
			std::snprintf (swMsg, sizeof (swMsg), "deferred: item %zu switch err=%d", i + 1, static_cast<int> (swErr));
			AppendPublishLog (swMsg);
			if (swErr != NoError) {
				continue;
			}

			char nameBuf[32] = {0};
			std::snprintf (nameBuf, sizeof (nameBuf), "%04zu.pdf", i + 1);
			const std::string pdfPath = sessionFolder + PathSep () + nameBuf;

			GSErrCode saveErr = ExportCurrentToHiddenPdf (pdfPath);
			if (saveErr == NoError) {
				exportedPdfPaths.push_back (pdfPath);
				exportedCount += 1;
			}
		}

#if defined(ServerMainVers_2700)
		(void)ACAPI_ProcessWindow_CloseProcessWindow ();
#else
		(void)ACAPI_Interface (APIIo_CloseProcessWindowID, nullptr, nullptr);
#endif

		if (exportedCount == 0) {
			for (size_t p = 0; p < exportedPdfPaths.size (); ++p) {
				RemoveFileUtf8 (exportedPdfPaths[p]);
			}
			RemoveDirUtf8 (sessionFolder);
			AppendPublishLog ("deferred: 0 slides exported");
			DGAlert (
				DG_ERROR,
				GS::UniString ("Slide Addon"),
				GS::UniString ("Could not export layouts for the slide deck."),
				GS::UniString ("Check publish_debug.log in your temp folder for the exact error code."),
				GS::UniString ("OK")
			);
			continue;
		}

		const std::string resDirUtf8 = GetBundleResourcesDir ();
		char errBuf[2048] = {0};
		int32_t rc = shilp_deck_export_silent (
			sessionFolder.c_str (),
			outDeckPath.c_str (),
			batch.formatExt.c_str (),
			resDirUtf8.empty () ? nullptr : resDirUtf8.c_str (),
			errBuf,
			sizeof (errBuf)
		);
		for (size_t p = 0; p < exportedPdfPaths.size (); ++p) {
			RemoveFileUtf8 (exportedPdfPaths[p]);
		}
		RemoveDirUtf8 (sessionFolder);
		if (rc != 0) {
			char buildErr[2200] = {0};
			std::snprintf (buildErr, sizeof (buildErr), "deferred: build failed rc=%d msg=%s", rc, errBuf);
			AppendPublishLog (buildErr);
			DGAlert (
				DG_ERROR,
				GS::UniString ("Slide Addon"),
				GS::UniString ("Could not build the slide deck."),
				errBuf[0] != '\0' ? Utf8ToUniString (errBuf) : GS::UniString ("Unknown error."),
				GS::UniString ("OK")
			);
			continue;
		}

		char doneMsg[1024] = {0};
		std::snprintf (doneMsg, sizeof (doneMsg), "deferred: SUCCESS slides=%d out=%s", exportedCount, outDeckPath.c_str ());
		AppendPublishLog (doneMsg);

		totalDecksBuilt += 1;
		if (!summaryLines.empty ()) summaryLines += "\n";
		summaryLines += outDeckPath + " (" + std::to_string (exportedCount) + " slides)";
	}

	if (haveOrigWin) {
		(void)SwitchToWindow (origWin);
	}

	if (totalDecksBuilt > 0) {
		const std::string popupBody = "All slides were combined into one file:\n\n" + summaryLines;
		DGAlert (
			DG_INFORMATION,
			GS::UniString ("Slide Addon"),
			GS::UniString ("Slide deck ready."),
			Utf8ToUniString (popupBody.c_str ()),
			GS::UniString ("OK")
		);
	}

	return totalDecksBuilt > 0 ? NoError : Error;
}

static GSErrCode PublishDeckCommon (
	const char* formatExt,
	API_SaveMethod method,
	const char* path,
	GS::UniString* reportStr)
{
	if (path == nullptr || *path == '\0') {
		if (reportStr != nullptr) {
			*reportStr = GS::UniString ("Missing output path.");
		}
		return APIERR_BADPARS;
	}

	const std::string target (path);
	const std::string parentDir = GetParentDir (target);

	API_WindowInfo curDb = {};
	GSErrCode dbErr = GetActiveDatabaseInfo (curDb);

	char logLine[1024] = {0};
	std::snprintf (logLine, sizeof (logLine), "queue: fmt=%s\tmethod=%d\tdbErr=%d\ttype=%d\tpath=%s",
		formatExt,
		static_cast<int> (method),
		static_cast<int> (dbErr),
		static_cast<int> (curDb.typeID),
		path);
	AppendPublishLog (logLine);

	if (dbErr != NoError || curDb.typeID == API_ZombieWindowID) {
		if (reportStr != nullptr) {
			*reportStr = GS::UniString ("Could not identify active layout.");
		}
		return dbErr != NoError ? dbErr : Error;
	}

	// Write a 2 KB OS-hidden placeholder file so Archicad Publisher marks the row "Saved"
	// instead of "Failed", while users never see or click a broken .pptx in Explorer/Finder.
	// DeckExportModulCommandProc deletes it right after building the single combined deck.
	const bool phOk = WriteHiddenPlaceholderUtf8 (target);
	{
		char phLog[256] = {0};
		std::snprintf (phLog, sizeof (phLog), "queue: placeholder ok=%d bytes=%zu",
			phOk ? 1 : 0, phOk ? static_cast<size_t> (2048) : static_cast<size_t> (0));
		AppendPublishLog (phLog);
	}

	// Find or create batch keyed by (parentDir, formatExt)
	PendingBatch* batch = nullptr;
	for (size_t i = 0; i < g_pendingBatches.size (); ++i) {
		if (g_pendingBatches[i].parentDir == parentDir &&
			g_pendingBatches[i].formatExt == formatExt) {
			batch = &g_pendingBatches[i];
			break;
		}
	}
	if (batch == nullptr) {
		PendingBatch nb;
		nb.parentDir = parentDir;
		nb.formatExt = formatExt;
		g_pendingBatches.push_back (nb);
		batch = &g_pendingBatches.back ();
	}

	batch->placeholderPaths.push_back (target);

	bool alreadyQueued = false;
	for (size_t i = 0; i < batch->items.size (); ++i) {
		if (batch->items[i].dbInfo.databaseUnId.elemSetId == curDb.databaseUnId.elemSetId &&
			batch->items[i].dbInfo.typeID == curDb.typeID) {
			alreadyQueued = true;
			break;
		}
	}
	if (!alreadyQueued) {
		PendingSlide slide;
		slide.dbInfo = curDb;
		slide.layoutPath = target;
		batch->items.push_back (slide);
	}

	if (!g_exportScheduled) {
		g_exportScheduled = true;
		API_ModulID selfId = {};
		selfId.developerID = 1148283748u;
		selfId.localID     = 3290848183u;
#if defined(ServerMainVers_2700)
		GSErrCode schedErr = ACAPI_AddOnAddOnCommunication_CallFromEventLoop (
			&selfId, kDeckExportCmdID, kDeckExportCmdVer, nullptr, true, nullptr);
#else
		GSErrCode schedErr = ACAPI_Command_CallFromEventLoop (
			&selfId, kDeckExportCmdID, kDeckExportCmdVer, nullptr, true, nullptr);
#endif
		char schedMsg[128] = {0};
		std::snprintf (schedMsg, sizeof (schedMsg), "queue: CallFromEventLoop err=%d", static_cast<int> (schedErr));
		AppendPublishLog (schedMsg);
	}

	if (reportStr != nullptr) {
		*reportStr = GS::UniString ();
	}
	return NoError;
}

static GSErrCode PublishSaveOptionNoop (API_SaveMethod method, API_UserData* userData)
{
	(void)method;
	(void)userData;
	return NoError;
}

static GSErrCode PublishSavePowerPoint (
	API_SaveMethod method,
	const char* path,
	API_UserData* userData,
	GS::UniString* reportStr)
{
	(void)userData;
	return PublishDeckCommon ("pptx", method, path, reportStr);
}

#if defined(macintosh)
static GSErrCode PublishSaveKeynote (
	API_SaveMethod method,
	const char* path,
	API_UserData* userData,
	GS::UniString* reportStr)
{
	(void)userData;
	return PublishDeckCommon ("key", method, path, reportStr);
}
#endif

#if defined(ServerMainVers_2700)
static GSErrCode PublishFormatInfoGetter (const API_UserData* const userData, GS::UniString& info, bool general)
{
	(void)userData;
	(void)general;
	info = GS::UniString ("Single deck - click Close when done to finish");
	return NoError;
}
#endif

static GSErrCode RegisterSingleDeckFormat (
	const char* mimeType,
	const char* popUpName,
	const char* fileExt)
{
	API_PublishFormatData formatData;
	formatData.mimeType = GS::UniString (mimeType);
	formatData.popUpText = GS::UniString (popUpName);
	formatData.fileExtText2D = GS::UniString (fileExt);
	formatData.fileExtText3D = GS::UniString ("");
	formatData.windowTypes.Push (APIWind_LayoutID);
	formatData.singleFile = true;
	formatData.windowTypesInSingleFile.Push (APIWind_LayoutID);
	formatData.iconID = DG::Icon::NoIcon;

#if defined(ServerMainVers_2700)
	return ACAPI_AddOnIntegration_RegisterPublishFormat (formatData);
#else
	return ACAPI_Register_PublishFormat (formatData);
#endif
}

static GSErrCode InstallDeckFormatHandlers (const char* mimeType, SaveProc* saveProc)
{
#if defined(ServerMainVers_2700)
	GSErrCode err = ACAPI_AddOnIntegration_InstallPublisherSaveMethod (mimeType, saveProc);
	if (err != NoError) return err;
	err = ACAPI_AddOnIntegration_InstallPublisherSaveOption (mimeType, PublishSaveOptionNoop);
	if (err != NoError) return err;
	err = ACAPI_AddOnIntegration_InstallPublisherFormatInfoGetter (mimeType, PublishFormatInfoGetter);
	return err;
#else
	GSErrCode err = ACAPI_Install_PublisherSaveMethod (mimeType, saveProc);
	if (err != NoError) return err;
	err = ACAPI_Install_PublisherSaveOption (mimeType, PublishSaveOptionNoop);
	return err;
#endif
}

#endif // ServerMainVers_2600

} // namespace

static GSErrCode MenuCommandHandler (const API_MenuParams* menuParams)
{
	switch (menuParams->menuItemRef.menuResID) {
		case AddOnMenuID:
			if (menuParams->menuItemRef.itemIndex == AddOnCommandID) {
				RunSendToKeynote ();
			}
			break;
		default:
			break;
	}
	return NoError;
}

API_AddonType CheckEnvironment (API_EnvirParams* envir)
{
	RSGetIndString (&envir->addOnInfo.name, AddOnInfoID, AddOnNameID, ACAPI_GetOwnResModule ());
	RSGetIndString (&envir->addOnInfo.description, AddOnInfoID, AddOnDescriptionID, ACAPI_GetOwnResModule ());

	return APIAddon_Normal;
}

GSErrCode RegisterInterface (void)
{
#ifdef ServerMainVers_2700
	GSErrCode err = ACAPI_MenuItem_RegisterMenu (AddOnMenuID, 0, MenuCode_Tools, MenuFlag_Default);
#else
	GSErrCode err = ACAPI_Register_Menu (AddOnMenuID, 0, MenuCode_Tools, MenuFlag_Default);
#endif
	if (err != NoError)
		return err;

#if defined(ServerMainVers_2600)
#if defined(ServerMainVers_2700)
	(void)ACAPI_AddOnAddOnCommunication_RegisterSupportedService (kDeckExportCmdID, kDeckExportCmdVer);
#else
	(void)ACAPI_Register_SupportedService (kDeckExportCmdID, kDeckExportCmdVer);
#endif
#if defined(macintosh)
	(void)RegisterSingleDeckFormat (kMimeKeynote, "Keynote", "key");
#endif
	(void)RegisterSingleDeckFormat (kMimePowerPoint, "PowerPoint", "pptx");
#endif
	return NoError;
}

GSErrCode Initialize (void)
{
#ifdef ServerMainVers_2700
	GSErrCode err = ACAPI_MenuItem_InstallMenuHandler (AddOnMenuID, MenuCommandHandler);
#else
	GSErrCode err = ACAPI_Install_MenuHandler (AddOnMenuID, MenuCommandHandler);
#endif
	if (err != NoError)
		return err;

#if defined(ServerMainVers_2600)
#if defined(ServerMainVers_2700)
	(void)ACAPI_AddOnIntegration_InstallModulCommandHandler (kDeckExportCmdID, kDeckExportCmdVer, DeckExportModulCommandProc);
#else
	(void)ACAPI_Install_ModulCommandHandler (kDeckExportCmdID, kDeckExportCmdVer, DeckExportModulCommandProc);
#endif
#if defined(macintosh)
	(void)InstallDeckFormatHandlers (kMimeKeynote, PublishSaveKeynote);
#endif
	(void)InstallDeckFormatHandlers (kMimePowerPoint, PublishSavePowerPoint);
#endif
	return NoError;
}

GSErrCode FreeData (void)
{
	return NoError;
}
