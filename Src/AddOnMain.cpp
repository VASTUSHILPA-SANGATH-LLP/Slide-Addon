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

#if defined(_WIN32)
#include <direct.h>
#elif defined(macintosh)
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <sys/stat.h>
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

static const char* kMimePowerPoint = "application/vnd.sangath.powerpoint";
#if defined(macintosh)
static const char* kMimeKeynote = "application/vnd.sangath.keynote";
#endif

struct PublishSession {
	std::string targetPath;
	std::string sessionFolder;
	int64_t     lastMs = 0;
	int         itemIndex = 0;
};

static PublishSession g_pubSession;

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

	// Attempt 2: explicit valid A2 landscape dimensions (zero sizeX/sizeY causes APIERR_BADPARS)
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

	const int64_t now = NowMs ();
	const std::string target (path);
	const std::string parentDir = GetParentDir (target);
	// Group all layouts published into the same folder within 60 seconds into ONE deck
	if (g_pubSession.targetPath != parentDir || g_pubSession.sessionFolder.empty () || (now - g_pubSession.lastMs) > 60000) {
		g_pubSession.targetPath = parentDir;
		g_pubSession.sessionFolder = GetTempRootDir () + PathSep () + "pub_" + std::to_string (now);
		EnsureDirExists (g_pubSession.sessionFolder);
		g_pubSession.itemIndex = 0;
	}
	g_pubSession.lastMs = now;
	g_pubSession.itemIndex += 1;

	const std::string outDeckPath = parentDir + PathSep () + "Archicad_Deck." + formatExt;

	char logLine[1024] = {0};
	std::snprintf (logLine, sizeof (logLine), "fmt=%s\tmethod=%d\tidx=%d\tpath=%s\tout=%s",
		formatExt,
		static_cast<int> (method),
		g_pubSession.itemIndex,
		path,
		outDeckPath.c_str ());
	AppendPublishLog (logLine);

	char nameBuf[32] = {0};
	std::snprintf (nameBuf, sizeof (nameBuf), "%04d.pdf", g_pubSession.itemIndex);
	const std::string pdfPath = g_pubSession.sessionFolder + PathSep () + nameBuf;

	GSErrCode saveErr = ExportCurrentToHiddenPdf (pdfPath);
	if (saveErr != NoError) {
		if (reportStr != nullptr) {
			char errText[256] = {0};
			std::snprintf (errText, sizeof (errText), "Could not export layout as PDF (code %d / 0x%X).",
				static_cast<int> (saveErr), static_cast<unsigned int> (saveErr));
			*reportStr = GS::UniString (errText);
		}
		return saveErr;
	}

	const std::string resDirUtf8 = GetBundleResourcesDir ();
	char errBuf[2048] = {0};
	int32_t rc = shilp_deck_export_silent (
		g_pubSession.sessionFolder.c_str (),
		outDeckPath.c_str (),
		formatExt,
		resDirUtf8.empty () ? nullptr : resDirUtf8.c_str (),
		errBuf,
		sizeof (errBuf)
	);
	if (rc != 0) {
		char buildErr[2200] = {0};
		std::snprintf (buildErr, sizeof (buildErr), "build failed rc=%d msg=%s", rc, errBuf);
		AppendPublishLog (buildErr);
		if (reportStr != nullptr) {
			*reportStr = errBuf[0] != '\0'
				? Utf8ToUniString (errBuf)
				: GS::UniString ("Failed building slide deck.");
		}
		return Error;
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
	info = GS::UniString ("16:9 editable slide deck");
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
