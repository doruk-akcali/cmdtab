#include <math.h>

#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define _CRTDBG_MAP_ALLOC
#define COBJMACROS

//#undef _DEBUG

#define NOGDICAPMASKS
#define NOMENUS
#define NOICONS
#define NOKEYSTATES
#define OEMRESOURCE
#define NOATOM
#define NOCLIPBOARD
#define NOCOLOR
#define NOKERNEL
#define NONLS
#define NOMEMMGR
#define NOMETAFILE
#define NOMINMAX
#define NOOPENFILE
#define NOSCROLL
#define NOSERVICE
#define NOSOUND
#define NOCOMM
#define NOKANJI
#define NOHELP
#define NOPROFILER
#define NODEFERWINDOWPOS
#define NOMCX

#include <windows.h>
#include <crtdbg.h>
#include <shellapi.h> // Only used by StringFileName for PathFindFileNameW?
#include <shlwapi.h>
#include <dwmapi.h>
#include <pathcch.h>
#include <strsafe.h>
#include <initguid.h>
#include <commoncontrols.h>
#include <mmsystem.h> // PlaySound
#include <shellscalingapi.h> // GetDpiForMonitor
#include <appmodel.h> // GetApplicationUserModelId
#include <shlobj.h> // SHParseDisplayName
#include <math.h> // cosf, fabsf for the dock magnification
#include <tlhelp32.h> // CreateToolhelp32Snapshot: parent process of a helper window

#ifndef APPLICATION_USER_MODEL_ID_MAX_LENGTH
#define APPLICATION_USER_MODEL_ID_MAX_LENGTH 130 // Missing from MinGW's appmodel.h
#endif

#ifdef _MSC_VER
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "shlwapi.lib") // Only used by StringFileName for PathFindFileNameW?
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "pathcch.lib")
#pragma comment(lib, "version.lib")
#pragma comment(lib, "winmm.lib") // PlaySound
#pragma comment(lib, "shcore.lib") // GetDpiForMonitor
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='amd64' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif

//==============================================================================
// Utility belt
//==============================================================================

#define countof(a) (ptrdiff_t)(sizeof(a)/sizeof(*a))
#define string(str) {str,countof(str)-1}

#define false 0
#define true 1
#define null NULL // WHY IS EVERYONE SCREAMING

typedef unsigned char        u8;
typedef wchar_t             u16; // "Microsoft implements wchar_t as a two-byte unsigned value."
typedef unsigned int        u32;
typedef unsigned long long  u64;
typedef signed short        i16;
typedef signed int          i32;
typedef signed long long    i64;
typedef float               f32;
typedef signed int         bool;
typedef size_t               uz;
typedef ptrdiff_t            iz;
typedef void *           handle;
typedef struct string    string;

struct string {
	u16 text[MAX_PATH];
	i16 length; // < 0 indicates error
};

static string UWPAppHostExe      = string(L"ApplicationFrameHost.exe");
static string UWPAppHostClass    = string(L"ApplicationFrameWindow");
static string UWPCoreWindowClass = string(L"Windows.UI.Core.CoreWindow");
static string UWPAppsPath        = string(L"C:\\Program Files\\WindowsApps");

static i16 StringLength(u16 *s1, i16 max)
{
	// Wrangle HRESULT and size_t -> i16 (i16 max = 0x7FFF, u16 max = 0xFFFF)
	uz length;
	if (SUCCEEDED(StringCchLengthW(s1, max, &length))) {
		return length;
	} else {
		return -1;
	}
}

static bool StringsAreEqual(string *s1, string *s2)
{
	// Reverse compare strings
	// Compare in reverse since this function is mostly used to compare file
	// paths, which are often unique yet have long identical prefixes
	if (s1->length != s2->length) {
		return false;
	}
	for (int i = s1->length - 1; i >= 0; i--) {
		if (s1->text[i] != s2->text[i]) {
			return false;
		}
	}
	return true;
}

static bool StringEndsWith(string *s1, string *s2)
{
	return s1->length >= s2->length && !memcmp(s1->text + s1->length - s2->length, s2->text, s2->length);
}

static string StringFileName(string *filepath, bool extension)
{
	// aka. basename
	string name = {0};
	u16 *filename = PathFindFileNameW(filepath->text);
	bool ok = SUCCEEDED(StringCchCopyNW(name.text, countof(name.text)-1, filename, filepath->length - (filename - filepath->text)));
	if (!extension) {
		ok = ok && SUCCEEDED(PathCchRemoveExtension(name.text, countof(name.text)));
	}
	name.length = StringLength(name.text, countof(name.text));
	if (name.length <= 0 || !ok) {
		name.length = -1;
	}
	return name;
}

static i64 StartMeasuring(void)
{
	i64 start;
	QueryPerformanceCounter((LARGE_INTEGER *)&start);
	return start;
}

static i64 FinishMeasuring(i64 start)
{
	i64 end, frequency;
	QueryPerformanceCounter((LARGE_INTEGER *)&end);
	QueryPerformanceFrequency((LARGE_INTEGER *)&frequency);
	return ((end - start) * 1000) / frequency;
}

static void Print(u16 *fmt, ...)
{
	u16 buffer[2048], *end;
	va_list args;
	va_start(args, fmt);
	StringCchVPrintfExW(buffer, countof(buffer)-1, &end, null, 0, fmt, args);
	va_end(args);
	#ifdef _MSC_VER
	  OutputDebugStringW(buffer);
	#else
	  WriteConsoleW(GetStdHandle(STD_OUTPUT_HANDLE), buffer, end - buffer, null, null);
	#endif
}

static void Log(u16 *fmt, ...)
{
	#ifdef _DEBUG
	u16 buffer[2048], *end;
	va_list args;
	va_start(args, fmt);
	StringCchVPrintfExW(buffer, countof(buffer)-1, &end, null, 0, fmt, args);
	va_end(args);
	#ifdef _MSC_VER
	  OutputDebugStringW(buffer);
	#else
	  WriteConsoleW(GetStdHandle(STD_OUTPUT_HANDLE), buffer, end - buffer, null, null);
	#endif
	#endif
}

static void Error(handle hwnd, u16 *fmt, ...)
{
	u16 buffer[2048], *end;
	va_list args;
	va_start(args, fmt);
	StringCchVPrintfExW(buffer, countof(buffer)-1, &end, null, 0, fmt, args);
	va_end(args);
	#ifdef _MSC_VER
	  OutputDebugStringW(buffer);
	#else
	  WriteConsoleW(GetStdHandle(STD_OUTPUT_HANDLE), buffer, end - buffer, null, null);
	#endif
	SetForegroundWindow(GetLastActivePopup(hwnd));
	MessageBoxW(hwnd, buffer, L"cmdtab", MB_OK | MB_ICONERROR | MB_TASKMODAL);
}

static bool Ask(handle hwnd, u16 *fmt, ...)
{
	u16 buffer[2048];
	va_list args;
	va_start(args, fmt);
	StringCchVPrintfW(buffer, countof(buffer)-1, fmt, args);
	va_end(args);
	SetForegroundWindow(GetLastActivePopup(hwnd));
	return MessageBoxW(hwnd, buffer, L"cmdtab", MB_YESNO | MB_ICONQUESTION | MB_TASKMODAL) == IDYES;
}

static string GetWindowClass(handle hwnd)
{
	string class = {0};
	class.length = (i16)GetClassNameW(hwnd, class.text, countof(class.text));
	if (class.length <= 0) {
		class.length = -1;
	}
	return class;
}

static BOOL CALLBACK _GetCoreWindow(HWND child, LPARAM lparam)
{
	// EnumChildProc used by GetCoreWindow
	// Set inout 'lparam' to hosted core window
	string class = GetWindowClass(child);
	if (StringsAreEqual(&class, &UWPCoreWindowClass)) {
		*(handle *)lparam = child;
		return false;
	} else {
		return true; // Return true to continue EnumChildWindows
	}
}

static handle GetCoreWindow(handle hwnd)
{
	string class = GetWindowClass(hwnd);
	if (StringsAreEqual(&class, &UWPAppHostClass)) {
		handle hwnd2 = hwnd;
		EnumChildWindows(hwnd, _GetCoreWindow, (LPARAM)&hwnd2); // _GetCoreWindow sets 'hwnd2' to hosted core window, if any
		return hwnd2;
	} else {
		return hwnd;
	}
}

static handle GetAppHost(handle hwnd)
{
	string class = GetWindowClass(hwnd);
	if (StringsAreEqual(&class, &UWPCoreWindowClass)) {
		return GetAncestor(hwnd, GA_PARENT); // TODO Test
	} else {
		return hwnd;
	}
}

static bool IsAltTabWindow(handle hwnd)
{
	if (!IsWindowVisible(hwnd)) {
		return false;
	}
	int cloaked = 0;
	DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof cloaked);
	if (cloaked) {
		return false;
	}
	if (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_APPWINDOW) {
		return true;
	}
	if (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_NOACTIVATE ||
		GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) {
		return false;
	}
	return true;
}

static string GetExePath(handle hwnd)
{
	string path = {0};
	ULONG pid;
	GetWindowThreadProcessId(hwnd, &pid);
	handle process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, false, pid);
	if (!process || process == INVALID_HANDLE_VALUE) {
		Log(L"WARNING couldn't open process with pid: %u\n", pid);
		return path;
	}
	ULONG length = countof(path.text);
	BOOL ok = QueryFullProcessImageNameW(process, 0, path.text, &length);
	CloseHandle(process);
	if (ok) {
		path.length = length;
	} else {
		Log(L"WARNING couldn't get exe path for process with pid: %u\n", pid);
	}
	if (path.length <= 0) {
		path.length = -1;
	}
	return path;
}

// Doruk's Claude Telegram bot (2026-11-21): its console window is marked with this window
// property by TelegramWindow.exe. cmdtab lists it as one of the Claude app's windows (instead
// of a separate console app) and gives the Claude icon a blue glow while it is open.
static bool IsClaudeBotWindow(handle hwnd)
{
	return GetPropW(hwnd, L"CmdtabGroupWithClaude") != null;
}

static string ClaudeAppPath;

// Finds the running Claude app's exe by process, so it also works while Claude's window is hidden in the tray
static void FindClaudeAppPath(void)
{
	handle snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (snapshot == INVALID_HANDLE_VALUE) return;
	PROCESSENTRY32W entry = {.dwSize = sizeof entry};
	for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
		if (_wcsicmp(entry.szExeFile, L"Claude.exe")) continue;
		handle process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, false, entry.th32ProcessID);
		if (!process) continue;
		string p = {0};
		ULONG length = countof(p.text);
		if (QueryFullProcessImageNameW(process, 0, p.text, &length) && StrStrIW(p.text, L"\\WindowsApps\\Claude_")) {
			p.length = (i16)length;
			ClaudeAppPath = p;
		}
		CloseHandle(process);
		if (ClaudeAppPath.length > 0) break;
	}
	CloseHandle(snapshot);
}

// Is this exe path the Claude desktop app (Store install)?
static bool IsClaudeAppPath(const u16 *path)
{
	return StrStrIW(path, L"\\WindowsApps\\Claude_") && !_wcsicmp(PathFindFileNameW(path), L"claude.exe");
}

// Browser web apps (Doruk, 2026-12-10): an installed site like Snapchat runs as a window of
// brave.exe, so grouping by exe path lists it as one more Brave window. The taskbar tells them
// apart by the window's own Application User Model ID (Brave._crx_<app id>), which matches the
// app's Start menu shortcut. cmdtab does the same: such a window is grouped under the key
// "<exe path>|<app id>", and the key gets the shortcut's name and icon (see CachePackagedApp).
static const PROPERTYKEY WindowAppIdKey = {{0x9F4C2855, 0x9F79, 0x4B39, {0xA8, 0xD0, 0xE1, 0xD4, 0x2D, 0xE1, 0xD5, 0xF3}}, 5}; // PKEY_AppUserModel_ID
static const IID WindowAppIdIID = {0x886D8EEB, 0x8CF2, 0x4446, {0x8D, 0x02, 0xCD, 0xBA, 0x1D, 0xBD, 0xCF, 0x99}}; // IID_IPropertyStore

static bool GetWebAppId(handle hwnd, u16 *aumid, int count)
{
	// Shell call: only used outside the keyboard hook, see CachePackagedApp
	IPropertyStore *store = null;
	if (FAILED(SHGetPropertyStoreForWindow(hwnd, &WindowAppIdIID, (void **)&store))) return false;
	PROPVARIANT value;
	PropVariantInit(&value);
	bool ok = SUCCEEDED(IPropertyStore_GetValue(store, &WindowAppIdKey, &value)) && value.vt == VT_LPWSTR && value.pwszVal
		&& StrStrIW(value.pwszVal, L"_crx_") // Chromium web apps only (Brave, Chrome, Edge)
		&& SUCCEEDED(StringCchCopyW(aumid, count, value.pwszVal));
	PropVariantClear(&value);
	IPropertyStore_Release(store);
	return ok;
}

static struct { handle hwnd; string key; } WebAppWindows[64]; // Filled by CachePackagedApp
static iz WebAppWindowsCount;

static string *FindWebAppKey(handle hwnd)
{
	for (iz i = 0; i < WebAppWindowsCount; i++) {
		if (WebAppWindows[i].hwnd == hwnd) return &WebAppWindows[i].key;
	}
	return null;
}

static void RememberWebAppWindow(handle hwnd, string *key)
{
	string *known = FindWebAppKey(hwnd);
	if (known) { *known = *key; return; }
	// Drop closed windows before adding
	iz kept = 0;
	for (iz i = 0; i < WebAppWindowsCount; i++) {
		if (IsWindow(WebAppWindows[i].hwnd)) WebAppWindows[kept++] = WebAppWindows[i];
	}
	WebAppWindowsCount = kept;
	if (WebAppWindowsCount < countof(WebAppWindows)) {
		WebAppWindows[WebAppWindowsCount].hwnd = hwnd;
		WebAppWindows[WebAppWindowsCount].key = *key;
		WebAppWindowsCount++;
	}
}

// OpenCode and its model server (Doruk, 2026-12-27): the console window of the local Qwen server
// (C:\AI\qwen-server.cmd) is listed under OpenCode, the way the Telegram bot is under Claude.
// Without an OpenCode window it stays an ordinary console entry. OpenCode has a red halo.
static bool IsOpenCodePath(const u16 *path)
{
	return !_wcsicmp(PathFindFileNameW(path), L"opencode-desktop.exe");
}

static bool IsQwenWindow(handle hwnd)
{
	u16 class[32] = {0}, title[128] = {0};
	if (!GetClassNameW(hwnd, class, countof(class)) || _wcsicmp(class, L"ConsoleWindowClass")) return false;
	GetWindowTextW(hwnd, title, countof(title));
	return StrStrIW(title, L"Qwen4 model server") != null; // Windows can put "Select" or "Administrator:" in front
}

static bool IsDyingProcess(ULONG pid);

static BOOL CALLBACK _FindOpenCodePath(HWND hwnd, LPARAM lparam)
{
	string *found = (string *)lparam;
	if (!IsAltTabWindow(hwnd) || GetWindowTextLengthW(hwnd) <= 0) return true;
	ULONG pid = 0;
	GetWindowThreadProcessId(hwnd, &pid);
	if (IsDyingProcess(pid)) return true; // Just quit with Alt-Q
	string path = GetExePath(hwnd);
	if (path.length <= 0 || !IsOpenCodePath(path.text)) return true;
	*found = path;
	return false; // Stop looking
}

// A window listed under another app: not what picking the app switches to, reached with Alt-T
static bool IsCompanionWindow(const u16 *appPath, handle hwnd)
{
	return IsClaudeBotWindow(hwnd) || (IsOpenCodePath(appPath) && IsQwenWindow(hwnd));
}

// Apps that can have a companion window: own halo, and no preview panel
static bool HasCompanion(const u16 *appPath)
{
	return IsClaudeAppPath(appPath) || IsOpenCodePath(appPath);
}

// Exe path used to group a window into an app; the bot window borrows the Claude app's path, and
// the Qwen server window borrows OpenCode's
static string GetGroupingExePath(handle hwnd)
{
	string path = GetExePath(hwnd);
	string *web = path.length > 0 ? FindWebAppKey(hwnd) : null;
	if (web) return *web; // A browser web app gets its own entry, see GetWebAppId
	if (path.length > 0 && IsClaudeBotWindow(hwnd)) {
		// Looked up afresh each time (once per Alt+Tab): Claude updates itself into a new
		// versioned folder, and the old folder can linger, so a cached path goes stale
		string previous = ClaudeAppPath;
		ClaudeAppPath.length = 0;
		FindClaudeAppPath();
		if (ClaudeAppPath.length <= 0) ClaudeAppPath = previous; // Claude not running: keep the last known path
		if (ClaudeAppPath.length > 0) return ClaudeAppPath;
	}
	if (path.length > 0 && IsQwenWindow(hwnd)) {
		string openCode = {0};
		EnumWindows(_FindOpenCodePath, (LPARAM)&openCode);
		if (openCode.length > 0) return openCode;
	}
	return path;
}

static string GetWindowTitle(handle hwnd)
{
	string title = {0};
	title.length = GetWindowTextW(hwnd, title.text, countof(title.text));
	if (title.length <= 0) {
		title.length = -1;
	}
	return title;
}

static void LogWindow(handle hwnd)
{
	if (hwnd) {
		#ifdef _DEBUG
		string filepath = GetExePath(hwnd);
		if (filepath.length <= 0) return;
		string filename = StringFileName(&filepath, false);
		string class = GetWindowClass(hwnd);
		string title = GetWindowTitle(hwnd);
		u16 *wsShowState        = (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_MINIMIZE) ? L" (minimized) " :
                                  (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_MAXIMIZE) ? L" (maximized) " : L" ";
		u16 *wsChild            = (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_CHILD) ? L"child" : L"parent";
		u16 *wsVisible          = (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_VISIBLE) ? L", visible" : L", hidden";
		u16 *exAppWindow        = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_APPWINDOW) ? L", appwindow" : L"";
		u16 *exNoActivate       = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_NOACTIVATE) ? L", noactivate" : L"";
		u16 *exToolWindow       = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) ? L", toolwindow" : L"";
		u16 *exTopMost          = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) ? L", topmost" : L"";
		u16 *wsDisabled         = (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_DISABLED) ? L", disabled" : L", enabled";
		u16 *wsPopup            = (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_POPUP) ? L", popup" : L"";
		u16 *wsOverlapped       = (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_OVERLAPPED) ? L", tiled/overlapped" : L"";
		u16 *wsDlgFrame         = (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_DLGFRAME) ? L", dlgframe" : L"";
		u16 *exDlgModalFrame    = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_DLGMODALFRAME) ? L", dlgmodalframe" : L"";
		u16 *exLayered          = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_LAYERED) ? L", layered" : L"";
		u16 *exComposited       = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_COMPOSITED) ? L", composited" : L"";
		u16 *exPaletteWindow    = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_PALETTEWINDOW) ? L", palettewindow" : L"";
		u16 *exOverlappedWindow = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_OVERLAPPEDWINDOW) ? L", exoverlappedwindow" : L"";
		Log(L"%p { %s, %s }%s\"%.32s\"", hwnd, filename.text, class.text, wsShowState, title.text);
		Log(L" (%s%s%s%s%s%s%s%s%s%s%s%s%s%s%s)\n",
			wsChild, wsVisible, exAppWindow, exNoActivate, exToolWindow, exTopMost,
			wsDisabled, wsPopup, wsOverlapped, wsDlgFrame, exDlgModalFrame, exLayered, exComposited, exPaletteWindow, exOverlappedWindow);
		#else
		Log(L"%p\n", hwnd);
		#endif
	} else {
		Log(L"null hwnd\n");
	}
}

static string GetAppName(string *filepath)
{
	// Query version info for pretty application name. See cmdtab's own res/cmdtab.rc file for an idea of the data that is queried

	string name = {0};

	struct {
		void *data;
		u32 size;
	} versionInfo;

	if (!(versionInfo.size = GetFileVersionInfoSizeW(filepath->text, null))) {
		goto abort;
	}
	if (!(versionInfo.data = HeapAlloc(GetProcessHeap(), 0, versionInfo.size))) {
		goto abort;
	}
	if (!GetFileVersionInfoW(filepath->text, 0, versionInfo.size, versionInfo.data)) {
		goto free;
	}

	struct {
		u16 language;
		u16 codepage;
	} *translation;

	if (!VerQueryValueW(versionInfo.data, L"\\VarFileInfo\\Translation", (void *)&translation, null)) {
		goto free;
	}

	u16 key[MAX_PATH];

	struct {
		u16 *text;
		u32 length;
	} value;

	// Prefer the pretty application name in the "FileDescription" field
	StringCchPrintfW(key, countof(key), L"\\StringFileInfo\\%04x%04x\\FileDescription", translation[0].language, translation[0].codepage);

	if (VerQueryValueW(versionInfo.data, key, (void *)&value.text, &value.length) && StringLength(value.text, value.length) > 0) {
		goto success;
	}

	// Fall back to "ProductName" if "FileDescription" is empty. Example: Github Desktop
	StringCchPrintfW(key, countof(key), L"\\StringFileInfo\\%04x%04x\\ProductName", translation[0].language, translation[0].codepage);

	if (VerQueryValueW(versionInfo.data, key, (void *)&value.text, &value.length) && StringLength(value.text, value.length) > 0) {
		goto success;
	}

	// Fall back to base filename if "ProductName" is empty
	name = StringFileName(filepath, false);
	goto free;

	success:
		if (SUCCEEDED(StringCchCopyNW(name.text, countof(name.text)-1, value.text, value.length))) {
			name.length = value.length < countof(name.text) ? value.length : countof(name.text);
		} else {
			name.length = -1;
		}
	free:
		HeapFree(GetProcessHeap(), 0, versionInfo.data);
	abort:
		return name;
}

static handle GetAppIcon(string *filepath)
{
	//IsImmersiveProcess();
	//GetApplicationUserModelId(); // appmodel.h

	// From Raymond Chen: https://stackoverflow.com/a/12429114/659310
	//
	// Requires the following:
	//
	// #define COBJMACROS
	// #include "commoncontrols.h"
	//
	// SHGetFileInfoW docs:
	//   "You should call this function from a background thread. Failure to do
	//    so could cause the UI to stop responding." (docs)
	//   "If SHGetFileInfo returns an icon handle in the hIcon member of the
	//    SHFILEINFO structure pointed to by psfi, you are responsible for
	//    freeing it with DestroyIcon when you no longer need it." (docs)
	//   "You must initialize Component Object Model (COM) with CoInitialize or
	//    OleInitialize prior to calling SHGetFileInfo." (docs)
	//
	// NOTE: Can also check out SHDefExtractIcon
	//       https://devblogs.microsoft.com/oldnewthing/20140501-00/?p=1103

	//if (FAILED(CoInitialize(null))) {
	//	return null;
	//}
	IImageList *list = {0};
	if (FAILED(SHGetImageList(SHIL_JUMBO, &IID_IImageList, (void **)&list))) {
		return null;
	}
	SHFILEINFOW info = {0};
	if (!SHGetFileInfoW(filepath->text, 0, &info, sizeof info, SHGFI_SYSICONINDEX)) { // 2nd arg: -1, 0 or FILE_ATTRIBUTE_NORMAL
		Print(L"suspicious SHGetFileInfoW return"); // SHGetFileInfoW has special return with SHGFI_SYSICONINDEX flag, which I think should never fail (docs unclear?)
		#ifdef _DEBUG
		__debugbreak();
		#endif
		IImageList_Release(list);
		return null;
	}
	HICON icon = {0};
	IImageList_GetIcon(list, info.iIcon, ILD_TRANSPARENT, &icon);
	IImageList_Release(list);
	return icon; // Caller is responsible for calling DestroyIcon
}

static bool GetAppsFolderInfo(const u16 *aumid, string *name, handle *icon);

static bool GetPackagedAppInfo(handle hwnd, string *name, handle *icon)
{
	// Packaged apps (MSIX, like WhatsApp) can run from an exe without a pretty
	// name or icon of its own (ex. WhatsApp.Root.exe). For those, use the name
	// and icon of the app's Start menu entry, found through the process'
	// Application User Model ID. Returns false for regular (unpackaged) apps.

	ULONG pid;
	GetWindowThreadProcessId(hwnd, &pid);
	handle process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, false, pid);
	if (!process || process == INVALID_HANDLE_VALUE) {
		return false;
	}
	u16 aumid[APPLICATION_USER_MODEL_ID_MAX_LENGTH];
	UINT32 length = countof(aumid);
	LONG error = GetApplicationUserModelId(process, &length, aumid);
	CloseHandle(process);
	if (error != ERROR_SUCCESS) {
		return false; // APPMODEL_ERROR_NO_APPLICATION for unpackaged apps
	}
	return GetAppsFolderInfo(aumid, name, icon);
}

static bool GetAppsFolderInfo(const u16 *aumid, string *name, handle *icon)
{
	// Name and icon of the Start menu entry with this Application User Model ID
	u16 shellpath[MAX_PATH];
	StringCchPrintfW(shellpath, countof(shellpath), L"shell:AppsFolder\\%s", aumid);
	PIDLIST_ABSOLUTE pidl = null;
	if (FAILED(SHParseDisplayName(shellpath, null, &pidl, 0, null))) {
		return false;
	}
	SHFILEINFOW info = {0};
	bool found = SHGetFileInfoW((u16 *)pidl, 0, &info, sizeof info, SHGFI_PIDL | SHGFI_DISPLAYNAME | SHGFI_SYSICONINDEX) && info.szDisplayName[0];
	CoTaskMemFree(pidl);
	if (!found) {
		return false;
	}
	IImageList *list = {0};
	if (FAILED(SHGetImageList(SHIL_JUMBO, &IID_IImageList, (void **)&list))) {
		return false;
	}
	HICON hicon = {0};
	IImageList_GetIcon(list, info.iIcon, ILD_TRANSPARENT, &hicon);
	IImageList_Release(list);
	if (!hicon) {
		return false;
	}
	StringCchCopyW(name->text, countof(name->text), info.szDisplayName);
	name->length = (i16)lstrlenW(name->text);
	*icon = hicon; // Caller is responsible for calling DestroyIcon
	return true;
}

struct packagedapp {
	string path; // Exe path of the app's process, the same key AddToApps groups apps by
	string name; // Display name of the app's Start menu entry
	handle icon; // Icon of the app's Start menu entry. Kept for cmdtab's lifetime, apps get copies
};

static struct packagedapp PackagedApps[64]; // Filled by CachePackagedApp
static iz                 PackagedAppsCount;

static struct packagedapp *FindPackagedApp(string *path)
{
	for (iz i = 0; i < PackagedAppsCount; i++) {
		if (StringsAreEqual(path, &PackagedApps[i].path)) {
			return &PackagedApps[i];
		}
	}
	return null;
}

static void SmoothForget(string *path);
#define PACKAGED_TIMER_ID 3
#define PACKAGED_SCAN_MS  3000 // Re-scan for packaged apps this often (cheap: unpackaged windows stop at their AUMID check)

static void CachePackagedApp(handle hwnd)
{
	// GetPackagedAppInfo calls into the shell over COM, which fails inside the
	// low-level keyboard hook (RPC_E_CANTCALLOUT_ININPUTSYNCCALL) and would be
	// too slow there anyway (~50-150 ms per app the first time). So packaged
	// apps are resolved ahead of time, at startup and on window activation,
	// and AddToApps only reads the result from this cache.
	hwnd = GetCoreWindow(hwnd);
	if (!hwnd || !IsAltTabWindow(hwnd) || PackagedAppsCount >= countof(PackagedApps)) {
		return;
	}
	string path = GetExePath(hwnd);
	if (path.length <= 0) {
		return;
	}
	u16 aumid[APPLICATION_USER_MODEL_ID_MAX_LENGTH];
	if (GetWebAppId(hwnd, aumid, countof(aumid))) {
		// Browser web app: its own key, named after its Start menu shortcut
		string key = {0};
		if (FAILED(StringCchPrintfW(key.text, countof(key.text), L"%s|%s", path.text, aumid))) return;
		key.length = (i16)lstrlenW(key.text);
		struct packagedapp *known = FindPackagedApp(&key);
		if (!known && PackagedAppsCount < countof(PackagedApps)) {
			string name = {0};
			handle icon = null;
			if (!GetAppsFolderInfo(aumid, &name, &icon)) return; // No shortcut: leave it under the browser
			known = &PackagedApps[PackagedAppsCount++];
			known->path = key;
			known->name = name;
			known->icon = icon;
		}
		if (known) RememberWebAppWindow(hwnd, &key);
		return;
	}
	if (FindPackagedApp(&path)) {
		return;
	}
	string name = {0};
	handle icon = null;
	if (GetPackagedAppInfo(hwnd, &name, &icon)) {
		struct packagedapp *app = &PackagedApps[PackagedAppsCount++];
		app->path = path;
		app->name = name;
		app->icon = icon;
		SmoothForget(&path); // An icon drawn before this (the bare exe's) mustn't stay cached for the app (Doruk, 2026-12-01)
	}
}

static BOOL CALLBACK _CachePackagedApp(HWND hwnd, LPARAM lparam)
{
	// EnumWindowsProc used by CachePackagedApps
	CachePackagedApp(hwnd);
	return true; // Return true to continue EnumWindows
}

static void CachePackagedApps(void)
{
	EnumWindows(_CachePackagedApp, 0);
}

static bool IsDarkModeEnabled(void)
{
	ULONG value;
	ULONG size = sizeof value;
	if (!RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_DWORD, null, &value, &size)) {
		return !value; // 'value' is true for light mode
	} else {
		return true; // Default to dark mode
	}
}

static u32 GetAccentColor(void)
{
	ULONG value;
	ULONG size = sizeof value;
	if (!RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM\\", L"AccentColor", RRF_RT_DWORD, null, &value, &size)) {
		return value;
	} else {
		//       AABBGGRR
		return 0xFFFFC24C; // Default to aqua color, sampled from Windows 11 Alt-Tab
	}
}

static void SetAutorun(bool enabled, u16 *keyname, u16 *args)
{
	string filepath;
	string target;
	filepath.length = GetModuleFileNameW(null, filepath.text, countof(filepath.text)-1); // Get filepath of current module
	if (filepath.length <= 0) {
		filepath.length = -1;
	}
	StringCchPrintfW(target.text, countof(target.text)-1, L"\"%s\" %s", filepath.text, args);
	target.length = StringLength(target.text, countof(target.text));
	if (target.length <= 0) {
		target.length = -1;
	}
	HKEY regkey;
	i32 success; // BUG Not checking 'success' below
	if (enabled) {
		success = RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, null, 0, KEY_SET_VALUE, null, &regkey, null);
		success = RegSetValueExW(regkey, keyname, 0, REG_SZ, (UCHAR *)target.text, target.length * sizeof *target.text); // TODO Oof, that's a nasty cast
		success = RegCloseKey(regkey);
	} else {
		success = RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_ALL_ACCESS, &regkey);
		success = RegDeleteValueW(regkey, keyname);
		success = RegCloseKey(regkey);
	}
	(void)success;
}

static int GetRegKey(u16 *keyname) {
	ULONG value;
	ULONG size = sizeof value;
	if (!RegGetValueW(HKEY_CURRENT_USER, L"Software\\stianhoiland\\cmdtab\\", keyname, RRF_RT_DWORD, null, &value, &size)) {
		return value;
	} else {
		return -1;
	}
}

static void SetRegKey(u16 *keyname, int value) {
	HKEY regkey;
	i32 success; // BUG Not checking 'success' below
	success = RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\stianhoiland\\cmdtab\\", 0, null, 0, KEY_SET_VALUE, null, &regkey, null);
	success = RegSetValueExW(regkey, keyname, 0, REG_DWORD, (VOID *)&value, 4);
	success = RegCloseKey(regkey);
	(void)success;
}

static bool IsKeyDown(u32 key)
{
	return (bool)(GetAsyncKeyState(key) & 0x8000);
}

static bool ReportWindowHandle(handle hwnd, handle target)
{
	// Tell user the executable name and class so they can add it to the blacklist
	string class = GetWindowClass(target);
	string path = GetExePath(target);
	string name = StringFileName(&path, false);

	u16 buffer[2048];
	StringCchPrintfW(buffer, countof(buffer)-1, L"Add to blacklist?\n\nName:\t%s\nClass:\t%s\n\nPress Ctrl+C to copy this message.\n\nNote: Blacklist not working yet, it does nothing, TODO!", name.text, class.text);
	SetForegroundWindow(GetLastActivePopup(hwnd));
	return MessageBoxW(hwnd, buffer, L"cmdtab", MB_OK | MB_ICONASTERISK | MB_TASKMODAL) == IDYES;
}

static void ReceiveLastInputEvent(void)
{
	// Oh my, the fucking rabbit hole...
	//
	// This is a hack (one of many flavors) to bypass the restrictions on setting the foreground window
	// https://github.com/microsoft/PowerToys/blob/7d0304fd06939d9f552e75be9c830db22f8ff9e2/src/modules/fancyzones/FancyZonesLib/util.cpp#L376
	//
	// There's also all kinds of issues with stuck Alt-key that I've had to
	// figure out. See SendModKeysUp and KeyboardHookProcedure for more info.
	SendInput(1, &(INPUT){.type = INPUT_MOUSE}, sizeof(INPUT));
}

static void ShowWindowX(handle hwnd) // ShowWindow already taken
{
	if (GetForegroundWindow() != hwnd) {
		if (IsIconic(hwnd)) {
			ShowWindow(hwnd, SW_RESTORE);
		} else {
			ShowWindow(hwnd, SW_SHOWNA);
		}
		if (SetForegroundWindow(GetLastActivePopup(GetAppHost(hwnd)))) {
			Log(L"switch to ");
			LogWindow(hwnd);
		} else {
			Log(L"ERROR couldn't switch to:");
			LogWindow(hwnd);
			PlaySound(L"SystemHand", null, SND_ASYNC);
			//HideSwitcher(); // need forward decl
		}
	} else {
		Log(L"switch to: already foreground\n");
	}
}

static void HideWindow(handle hwnd)
{
	// WARNING Can't use this because we filter out hidden windows
	ShowWindow(hwnd, SW_HIDE); // Yes, call ShowWindow to hide window...
}

static void MinimizeWindow(handle hwnd)
{
	Log(L"minimize window ");
	LogWindow(hwnd);
	PostMessageW(hwnd, WM_SYSCOMMAND, SC_MINIMIZE, 0);
}

static void CloseWindowX(handle hwnd) // CloseWindow already taken
{
	Log(L"close window ");
	LogWindow(hwnd);
	PostMessageW(hwnd, WM_CLOSE, 0, 0);
}

// Some apps draw their window in a helper process that a supervisor restarts as
// soon as it dies (Steam's steamwebhelper.exe is relaunched by steam.exe). For
// those, Alt-Q ends the supervisor first, so the app really quits.
static const wchar_t *const RestartedHelpers[][2] = {
	{L"steamwebhelper.exe", L"steam.exe"},
	{L"EpicWebHelper.exe",  L"EpicGamesLauncher.exe"},
};

static ULONG SupervisorOf(ULONG pid)
{
	handle snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (snapshot == INVALID_HANDLE_VALUE) return 0;
	PROCESSENTRY32W entries[1024];
	int count = 0;
	PROCESSENTRY32W entry = {.dwSize = sizeof entry};
	for (BOOL more = Process32FirstW(snapshot, &entry); more && count < 1024; more = Process32NextW(snapshot, &entry)) {
		entries[count++] = entry;
	}
	CloseHandle(snapshot);

	const wchar_t *supervisor = NULL;
	ULONG current = pid;
	for (int depth = 0; depth < 6; depth++) {
		PROCESSENTRY32W *found = NULL;
		for (int i = 0; i < count; i++) if (entries[i].th32ProcessID == current) { found = &entries[i]; break; }
		if (!found) return 0;
		if (depth == 0) {
			for (size_t h = 0; h < sizeof RestartedHelpers / sizeof RestartedHelpers[0]; h++) {
				if (!_wcsicmp(found->szExeFile, RestartedHelpers[h][0])) supervisor = RestartedHelpers[h][1];
			}
			if (!supervisor) return 0; // Not a helper: end just this process, as before
		} else if (!_wcsicmp(found->szExeFile, supervisor)) {
			return found->th32ProcessID;
		}
		current = found->th32ParentProcessID;
	}
	return 0;
}

static bool TerminateWindowProcess(handle hwnd)
{
	ULONG pid;
	GetWindowThreadProcessId(hwnd, &pid);
	ULONG boss = SupervisorOf(pid);
	if (boss) {
		Log(L"ending supervisor %u of helper %u\n", boss, pid);
		handle supervisor = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, false, boss);
		if (supervisor && TerminateProcess(supervisor, 0)) WaitForSingleObject(supervisor, 50);
		if (supervisor) CloseHandle(supervisor);
	}
	handle process = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, false, pid); // NOTE See GetProcessHandleFromHwnd
	bool terminated = process && process != INVALID_HANDLE_VALUE && TerminateProcess(process, 0);
	if (!terminated) {
		Log(L"ERROR couldn't terminate process with pid: %u\n", pid);
	} else {
		WaitForSingleObject(process, 50); // TerminateProcess is asynchronous; a short wait (we're in the keyboard hook) usually covers it
	}
	if (process) CloseHandle(process);
	return terminated;
}

static u32 GetDpiForMouseMonitor(void)
{
	POINT mousePos = {0};
	GetCursorPos(&mousePos);
	HMONITOR mouseMonitor = MonitorFromPoint(mousePos, MONITOR_DEFAULTTONEAREST);
	UINT dpiX, dpiY;
	GetDpiForMonitor(mouseMonitor, 0, &dpiX, &dpiY);
	return (u32)dpiX;
}

static void AttachDebugConsole(wchar_t *title)
{
	FILE *out;
	FILE *err;
	AllocConsole();
	freopen_s(&out, "CONOUT$", "w", stdout);
	freopen_s(&err, "CONOUT$", "w", stderr);
	SetConsoleTitle(title ? title : L"");
}

//==============================================================================
// cmdtab impl
//==============================================================================

// Settings
struct ini {
	// Hotkeys
	struct { u32 mod, key, enabled; } hotkeyForApps;
	struct { u32 mod, key, enabled; } hotkeyForWindows;
	// Behavior
	bool groupByApp;
	bool fastSwitchingForApps;
	bool fastSwitchingForWindows;
	bool showSwitcherForApps;
	bool showSwitcherForWindows;
	bool wrapbump;
	// Appearance
	bool darkmode;
	u32 switcherHorzMargin;
	u32 switcherVertMargin;
	u32 iconSize;
	u32 iconHorzMargin;
	u32 fontSize;
	// Blacklist
	struct identifier {
		u16 *filename;          // Filename without file extension, ex. "explorer". Can be null
		u16 *windowClass;       // Window class name. Can be null
	} blacklist[32];
};

struct app {
	string path;                // Full path of app executable
	string title;               // Product description/name from ver. info, or filename without extension as fallback
	handle icon;                // Big app icon
	handle windows[64];         // App windows that can be switched to
	iz windowsCount;            // Number of elements in 'windows' array
	iz groupCount;              // > 0: a snap group, see "Snap groups"; windows[] are its snapped windows, most recent first
	handle groupIcons[4];       // Icons of the group's apps (copies, destroyed on slot reuse)
	string groupPaths[4];       // Exe paths of the group's apps (for the smooth-icon cache)
};

static void FreeGroupIcons(struct app *a)
{
	for (iz k = 0; k < a->groupCount && k < 4; k++) if (a->groupIcons[k]) DestroyIcon(a->groupIcons[k]);
	a->groupCount = 0;
}

struct gui {
	f32 drawScale; // DPI scale of the monitor where the cursor is, which is where the switcher will be displayed
	RECT drawRect; // Size of the scaled off-screen bitmap
	u32 switcherHorzMargin;
	u32 switcherVertMargin;
	u32 iconSize;
	u32 iconHorzMargin;
	u32 selOutline;
	u32 selRadius;
	u32 selHorzOff;
	u32 selVertOff;
};

static handle      Mutex;           // Singleton mutex to prevent running more than one cmdtab instance
static struct ini  Config;          // cmdtab settings
static handle      HistoryHooks[2]; // Hook handles for WinEvent window activation hooks
static handle      History[128];    // Window handles from window activation events (MRU). Deduplicated, so prior activations are moved to the front
static iz          HistoryCount;    // Number of elements in 'History' array
static handle      KeyboardHook;    // Handle for low-level keyboard hook
static u8          Keyboard[32];    // 256 bits to track key repeat for low-level keyboard hook
static struct app  Apps[128];       // Apps to be displayed in switcher
static iz          AppsCount;       // Number of elements in 'Apps' array
static struct app *SelectedApp;     // Pointer to one of the elements in 'Apps' array. The app for the 'SelectedWindow'
static handle     *SelectedWindow;  // Currently selected window in switcher. Non-NULL indicates switcher is active
// GUI
static handle      Switcher;        // Handle for main window (aka. switcher)
static handle      DrawingContext;  // Drawing context for double-buffered drawing of switcher window
static handle      DrawingBitmap;   // Off-screen bitmap used for double-buffered drawing of switcher
static u32        *DrawingPixels;   // DrawingBitmap's pixels (BGRA, top-down), for the glass alpha pass
static struct gui  DrawingDims;     // Scaled dimensions of GUI elements. Updated on resize
static HBRUSH      DrawingBg;       // Window background
static HBRUSH      SelectionBg;     // Selection background
static HPEN        SelectionOutline;// Selection rectangle pen
static HPEN        MouseOutline;    // Mouseover rectangle pen
static HPEN        NoneOutline;     // Pen with window background color
static i32         MouseX, MouseY;  // Mouse position, for highlighting and clicking app icons in switcher
static bool        MouseDown;       // Is left mouse button down?
static struct app *MouseApp;        // Pointer to one of the elements in 'Apps' array. The app under MouseX,MouseY
// Dock-style magnification: the selected app's icon is magnified like the
// macOS Dock under the pointer, its neighbours less with distance, and each
// Tab glides the magnification from the previous app to the new one.
#define DOCK_TIMER_ID   1
#define DOCK_FRAME_MS   8            // Animation timer period
#define DOCK_MOVE_MS    170          // Glide from one app to the next
#define DOCK_POP_MS     150          // Magnification growing in when the switcher opens
static const f32   DockMaxScale = 1.3f; // Size of the focused icon relative to the others
static const f32   DockRange    = 2.6f;  // Falloff radius, in icons, of the magnification
static f32         DockFocus;       // Animated focus position, as a (fractional) index into 'Apps'
static f32         DockFrom, DockTo;// Glide endpoints
static f32         DockMag;         // 0..1, how much of the magnification is applied (for the pop-in)
static u32         DockMoveStart;   // timeGetTime() when the current glide began
static u32         DockPopStart;    // timeGetTime() when the pop-in began
#define WM_SLIDE_DONE (WM_APP + 1)
#define SLIDE_MS 230

// The keyboard hook runs on its own thread, which only decides whether a key
// is cmdtab's and posts it (WM_HOOK_KEY) to the main thread, which does the
// work. Windows only waits a short time for a hook; while the main thread was
// busy (opening the switcher, capturing the glass, more so with a game on the
// GPU) keys waited, and late ones went to Windows' own Alt-Tab (Doruk, 2026-12-04/06).
#define WM_HOOK_KEY (WM_APP + 2)
#define HOOK_UP       0x010000 // wparam: vk in the low 16 bits, plus these flags
#define HOOK_INJECTED 0x020000
#define HOOK_ACTIVATE 0x040000 // The hook claimed this as the first Alt-Tab / Alt-Tilde
#define HOOK_WINDOWS  0x080000 // ...the windows hotkey (Alt-Tilde), not the apps one
#define HOOK_SHIFT    0x100000 // ...with Shift held
#define HOOK_REPEAT   0x200000 // ...as an auto-repeat
static volatile LONG OpenGen;   // Hook thread: bumped on each activation; lparam of HOOK_ACTIVATE
static volatile LONG ClosedGen; // Set to the activation that has closed; open while OpenGen != ClosedGen
static LONG          CurrentGen;   // Main thread: the activation the switcher is showing
static DWORD         HookThreadId;
static u8            HookKeys[256 / 8]; // Hook thread's own key-repeat tracking
static handle      SlideOverlay;    // Layered, click-through window that shows the snapshot while it slides
static handle      SlideFromWindow; // Window that was in front when Alt-Tab began
static RECT        SlideRect;       // Its on-screen bounds
static RECT        SlideMonitor;    // Bounds of the monitor it is on: the slide never leaves it
static HMONITOR    SlideMonitorHandle;
static HDC         SlideContext;    // Snapshot of SlideRect
static HBITMAP     SlideBitmap;
static HGDIOBJ     SlideOldBitmap;
static u32         SlideStart;
static bool        SlideAnimating;
static handle      SlideThread;     // Runs the frames (see SlideThreadProcedure)
static volatile LONG SlideCancel;
static u32         SlideGeneration; // Tells a finished slide's report from a later slide's
static bool        DockAnimating;   // Is the animation timer running?
static RECT        DockRects[128];  // Icon rectangles of the last layout, parallel to 'Apps'
// Pop: an app closed with Alt-Q swells and shrinks away while its gap closes
#define POP_MS          260
static handle      PopIcon;         // Copy of the closed app's icon (app icons are destroyed on slot reuse)
static handle      PopExtra[3];     // A closed snap group's other icons (copies)
static int         PopCount = 1;    // Icons in the pop: 1, or a snap group's count
static f32         PopUnits = 1;    // Width of the closed entry, in icon widths
static int         PopIndex = -1;   // Where its gap sits in 'Apps' (before this index); -1 when no pop is running
static f32         PopScale;        // Its magnification when it was closed
static u32         PopStart;
static RECT        PopRect;         // Where to draw it this frame (set by DockLayout)
static ULONG       DyingPids[4];    // Processes just terminated with Alt-Q: their windows are left out of
static int         DyingCount;
static u32         DyingUntil;      // the app list until this time, even if Windows still lists them

static bool IsDyingProcess(ULONG pid)
{
	for (int d = 0; d < DyingCount && (i32)(DyingUntil - timeGetTime()) > 0; d++) {
		if (DyingPids[d] == pid) return true;
	}
	return false;
}


//================
// Initialization
//================

static LRESULT CALLBACK SwitcherWindowProcedure(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
static VOID    CALLBACK EventHookProcedure(HWINEVENTHOOK hook, ULONG event, HWND hwnd, LONG objectid, LONG childid, ULONG threadid, ULONG timestamp);
static LRESULT CALLBACK KeyboardHookProcedure(INT code, WPARAM wparam, LPARAM lparam);

static void InitConfig(void)
{
	// Default cmdtab settings
	Config = (struct ini){
		// Hotkeys
		.hotkeyForApps =    { 0x38, 0x0F, true }, // Alt-Tab in scancodes, must be updated during runtime, see InitConfig
		.hotkeyForWindows = { 0x38, 0x29, true }, // Alt-Tilde/Backquote in scancodes, must be updated during runtime, see InitConfig
		// Behavior
		.groupByApp              = true,
		.fastSwitchingForApps    = false,
		.fastSwitchingForWindows = true,
		.showSwitcherForApps     = true,
		.showSwitcherForWindows  = false,
		.wrapbump                = true,
		// Appearance
		.darkmode                = false,
		.switcherHorzMargin      = 18,
		.switcherVertMargin      = 24,
		.iconSize                = 48,
		.iconHorzMargin          =  6,
		.fontSize                = 12,
		// Blacklist
		.blacklist = {
			{ null,                       L"ApplicationFrameWindow" },
			{ L"SearchHost",              L"Windows.UI.Core.CoreWindow" },
			{ L"StartMenuExperienceHost", L"Windows.UI.Core.CoreWindow" },
		},
	};
	// Initialize runtime-dependent settings, like those dependent on user's current kbd layout
	// The default key2 is scan code 0x29 (hex) / 41 (decimal)
	// This is the key that is physically below Esc, left of 1 and above Tab
	Config.hotkeyForApps.mod = MapVirtualKeyW(Config.hotkeyForApps.mod, MAPVK_VSC_TO_VK_EX);
	Config.hotkeyForApps.key = MapVirtualKeyW(Config.hotkeyForApps.key, MAPVK_VSC_TO_VK_EX);
	Config.hotkeyForWindows.mod = MapVirtualKeyW(Config.hotkeyForWindows.mod, MAPVK_VSC_TO_VK_EX);
	Config.hotkeyForWindows.key = MapVirtualKeyW(Config.hotkeyForWindows.key, MAPVK_VSC_TO_VK_EX);

	Config.groupByApp = GetRegKey(L"groupByApp");

	Config.darkmode = IsDarkModeEnabled();
	Log(L"darkmode %s\n", Config.darkmode ? L"YES" : L"NO");
}

static bool HasDebugLaunchArgument(u16 *args)
{
	return !!wcsstr(args, L"--debug");
}

static bool HasAutorunLaunchArgument(u16 *args)
{
	return !!wcsstr(args, L"--autorun");
}

static void AskAutorun(void)
{
	#ifndef _DEBUG // Can't be bothered to be asked about this every single debug run
	SetAutorun(Ask(Switcher, L"Start cmdtab automatically?\nRelaunch cmdtab.exe to change your mind."), L"cmdtab", L"--autorun");
	#endif
}

static bool AlreadyRunning(void)
{
	Mutex = CreateMutexW(null, true, L"cmdtabMutex");
	return GetLastError() == ERROR_ALREADY_EXISTS;
}

static void QuitSecondInstance(void)
{
	MessageBoxW(null, L"cmdtab is already running.", L"cmdtab", MB_OK | MB_ICONINFORMATION | MB_TASKMODAL);
	ExitProcess(0);
}

static void InitWindowActivationTracking(void)
{
	// Install event hooks for foreground window changes. Raymond Chen: https://devblogs.microsoft.com/oldnewthing/20130930-00/?p=3083
	HistoryHooks[0] = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, null, EventHookProcedure, 0, 0, WINEVENT_OUTOFCONTEXT);
	HistoryHooks[1] = SetWinEventHook(EVENT_OBJECT_UNCLOAKED, EVENT_OBJECT_UNCLOAKED, null, EventHookProcedure, 0, 0, WINEVENT_OUTOFCONTEXT);
}

static DWORD WINAPI HookThreadProcedure(LPVOID unused)
{
	(void)unused;
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL); // Answer Windows at once, even under load
	KeyboardHook = SetWindowsHookExW(WH_KEYBOARD_LL, KeyboardHookProcedure, null, 0);
	for (MSG msg; GetMessageW(&msg, null, 0, 0) > 0;) DispatchMessageW(&msg);
	UnhookWindowsHookEx(KeyboardHook);
	return 0;
}

static void InitKeyboardHook(void)
{
	// Install keyboard hook, on its own thread (see WM_HOOK_KEY)
	CloseHandle(CreateThread(null, 0, HookThreadProcedure, null, 0, &HookThreadId));
}

//================
// Glass background
//================

// Windows' own blur-behind isn't rendered on this machine, so the glass is
// made here: when the switcher opens, the screen behind it is captured once,
// blurred, tinted, bent at the edges like a lens, and given a sheen and rim.
// Each redraw starts from that image instead of a flat fill.

static u32 *GlassBack;              // Finished glass background (BGRX, top-down), same size as DrawingBitmap
static i32  GlassBackW, GlassBackH;
static LRESULT CALLBACK PreviewWindowProcedure(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
static handle Preview;              // Window-preview panel above the switcher (see "Window previews")
static const COLORREF MultiGlowColor = RGB(170, 105, 255); // Glow around apps with several windows
static const COLORREF BotGlowColor = RGB(56, 152, 255); // Blue halo on Claude while its Telegram bot window is open
static const COLORREF OpenCodeGlowColor = RGB(255, 48, 56); // Red halo on OpenCode
static const COLORREF SteamGlowColor = RGB(28, 64, 210); // Dark blue halo on Steam games

static void GlassBoxBlur(u32 *src, u32 *dst, i32 w, i32 h, i32 r, bool vertical) // One box pass, clamped edges
{
	i32 n = vertical ? h : w, lines = vertical ? w : h;
	iz step = vertical ? w : 1, lineStep = vertical ? 1 : w;
	for (i32 l = 0; l < lines; l++) {
		u32 *s = src + l * lineStep, *d = dst + l * lineStep;
		i32 sum[3] = {0};
		for (i32 i = -r; i <= r; i++) {
			u32 p = s[(i < 0 ? 0 : i >= n ? n - 1 : i) * step];
			sum[0] += p & 0xFF; sum[1] += p >> 8 & 0xFF; sum[2] += p >> 16 & 0xFF;
		}
		i32 count = 2 * r + 1;
		for (i32 i = 0; i < n; i++) {
			d[i * step] = (sum[2] / count) << 16 | (sum[1] / count) << 8 | (sum[0] / count);
			i32 out = i - r, in = i + r + 1;
			u32 po = s[(out < 0 ? 0 : out) * step], pi = s[(in >= n ? n - 1 : in) * step];
			sum[0] += (i32)(pi & 0xFF) - (i32)(po & 0xFF);
			sum[1] += (i32)(pi >> 8 & 0xFF) - (i32)(po >> 8 & 0xFF);
			sum[2] += (i32)(pi >> 16 & 0xFF) - (i32)(po >> 16 & 0xFF);
		}
	}
}

// Makes the finished glass for the on-screen rectangle 'area' into 'out' (its size)
static bool GlassMake(u32 *out, RECT area, f32 scale)
{
	i32 w = area.right - area.left;
	i32 h = area.bottom - area.top;
	if (w <= 0 || h <= 0 || !out) return false;
	u32 *shot = malloc((iz)w * h * 4), *tmp = malloc((iz)w * h * 4);
	if (!shot || !tmp) { free(shot); free(tmp); return false; }

	// Screen behind the (still hidden) switcher
	handle screen = GetDC(null);
	handle context = CreateCompatibleDC(screen);
	BITMAPINFO bmi = {0};
	bmi.bmiHeader.biSize = sizeof bmi.bmiHeader; bmi.bmiHeader.biWidth = w; bmi.bmiHeader.biHeight = -h;
	bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32; bmi.bmiHeader.biCompression = BI_RGB;
	u32 *bits = null;
	handle bitmap = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, (void **)&bits, null, 0);
	handle old = SelectObject(context, bitmap);
	BitBlt(context, 0, 0, w, h, screen, area.left, area.top, SRCCOPY);
	GdiFlush();
	memcpy(shot, bits, (iz)w * h * 4);
	SelectObject(context, old);
	DeleteObject(bitmap);
	DeleteDC(context);
	ReleaseDC(null, screen);

	// Frosted: three box passes each way approximate a Gaussian blur
	i32 r = scale * 10;
	for (int pass = 0; pass < 3; pass++) {
		GlassBoxBlur(shot, tmp, w, h, r, false);
		GlassBoxBlur(tmp, shot, w, h, r, true);
	}

	// Brighter backdrops get more dark tint, so the white app names stay readable
	f32 luma = 0;
	for (iz i = 0; i < (iz)w * h; i += 7) luma += 0.299f * (shot[i] >> 16 & 0xFF) + 0.587f * (shot[i] >> 8 & 0xFF) + 0.114f * (shot[i] & 0xFF);
	luma /= ((iz)w * h / 7 + 1) * 255.0f;
	f32 keep = 0.88f - 0.30f * luma; // Share of the backdrop that shows through

	f32 band = scale * 16; // Width of the lens-like bend along the edges
	i32 rim  = scale + 0.5f; if (rim < 1) rim = 1;
	for (i32 y = 0; y < h; y++) {
		f32 t = (f32)y / h;
		f32 sheen = 0.16f * (1 - t) * (1 - t) * (1 - t); // Light falling on the top of the glass
		f32 shade = t > 0.6f ? 0.18f * (t - 0.6f) / 0.4f : 0; // Slightly deeper at the bottom, under the app names
		for (i32 x = 0; x < w; x++) {
			// Refraction: near an edge, sample from further inside, as a rounded glass edge would
			f32 dx = 0, dy = 0;
			f32 dl = x, dr = w - 1 - x, dt = y, db = h - 1 - y;
			if (dl < band) dx += band * 0.9f * (1 - dl / band) * (1 - dl / band);
			if (dr < band) dx -= band * 0.9f * (1 - dr / band) * (1 - dr / band);
			if (dt < band) dy += band * 0.9f * (1 - dt / band) * (1 - dt / band);
			if (db < band) dy -= band * 0.9f * (1 - db / band) * (1 - db / band);
			i32 sx = x + (i32)dx, sy = y + (i32)dy;
			sx = sx < 0 ? 0 : sx >= w ? w - 1 : sx;
			sy = sy < 0 ? 0 : sy >= h ? h - 1 : sy;
			u32 p = shot[(iz)sy * w + sx];
			f32 c[3] = {p >> 16 & 0xFF, p >> 8 & 0xFF, p & 0xFF};
			// A little extra colour, as light passing through glass picks up
			f32 grey = 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2];
			f32 edgeGlow = 0;
			f32 d = dl < dr ? dl : dr; d = d < dt ? d : dt; d = d < db ? d : db;
			if (d < band) edgeGlow = 0.10f * (1 - d / band) * (1 - d / band);
			bool onRim = d < rim;
			u32 out_ = 0;
			for (int k = 0; k < 3; k++) {
				f32 v = grey + (c[k] - grey) * 1.3f;
				v = v * keep * (1 - shade) + 16 * (1 - keep);
				v += (255 - v) * (sheen + edgeGlow + (onRim ? (y < rim ? 0.55f : 0.28f) : 0));
				v = v < 0 ? 0 : v > 255 ? 255 : v;
				out_ = out_ << 8 | (u32)(v + 0.5f);
			}
			out[(iz)y * w + x] = out_;
		}
	}
	free(shot);
	free(tmp);
	return true;
}

static void GlassCapture(void)
{
	i32 w = DrawingDims.drawRect.right - DrawingDims.drawRect.left;
	i32 h = DrawingDims.drawRect.bottom - DrawingDims.drawRect.top;
	if (w <= 0 || h <= 0) return;
	if (GlassBackW != w || GlassBackH != h) {
		free(GlassBack);
		GlassBack = malloc((iz)w * h * 4);
		GlassBackW = GlassBack ? w : 0;
		GlassBackH = GlassBack ? h : 0;
		if (!GlassBack) return;
	}
	if (!GlassMake(GlassBack, DrawingDims.drawRect, DrawingDims.drawScale)) {
		GlassBackW = GlassBackH = 0;
	}
}

// The glass seen through a darker pane, inside a rounded rectangle, in any w×h pixel buffer
static void GlassDarkenOn(u32 *pixels, i32 w, i32 h, RECT r, i32 radius, f32 amount)
{
	if (!pixels) return;
	GdiFlush();
	f32 cr = radius / 2.0f; // RoundRect takes the corner ellipse's size, not its radius
	for (i32 y = r.top < 0 ? 0 : r.top; y < r.bottom && y < h; y++) {
		for (i32 x = r.left < 0 ? 0 : r.left; x < r.right && x < w; x++) {
			f32 ex = x < r.left + cr ? r.left + cr - x : x > r.right - 1 - cr ? x - (r.right - 1 - cr) : 0;
			f32 ey = y < r.top + cr ? r.top + cr - y : y > r.bottom - 1 - cr ? y - (r.bottom - 1 - cr) : 0;
			if (ex * ex + ey * ey > cr * cr) continue;
			u32 p = pixels[(iz)y * w + x];
			pixels[(iz)y * w + x] = (u32)((p >> 16 & 0xFF) * (1 - amount)) << 16 | (u32)((p >> 8 & 0xFF) * (1 - amount)) << 8 | (u32)((p & 0xFF) * (1 - amount));
		}
	}
}

// Selection background in the switcher
static void GlassDarken(RECT r, i32 radius, f32 amount)
{
	GlassDarkenOn(DrawingPixels, DrawingDims.drawRect.right - DrawingDims.drawRect.left, DrawingDims.drawRect.bottom - DrawingDims.drawRect.top, r, radius, amount);
}

// Soft coloured glow hugging the rounded rectangle 'r' (an app with several windows)
static void GlassGlow(RECT r, i32 radius, i32 spread, COLORREF color, f32 strength)
{
	if (!DrawingPixels || spread <= 0) return;
	GdiFlush();
	i32 w = DrawingDims.drawRect.right - DrawingDims.drawRect.left;
	i32 h = DrawingDims.drawRect.bottom - DrawingDims.drawRect.top;
	f32 cr = (f32)radius;
	f32 c[3] = {GetRValue(color), GetGValue(color), GetBValue(color)};
	for (i32 y = r.top - spread < 0 ? 0 : r.top - spread; y < r.bottom + spread && y < h; y++) {
		for (i32 x = r.left - spread < 0 ? 0 : r.left - spread; x < r.right + spread && x < w; x++) {
			f32 qx = r.left + cr - x > x - (r.right - 1 - cr) ? r.left + cr - x : x - (r.right - 1 - cr);
			f32 qy = r.top + cr - y > y - (r.bottom - 1 - cr) ? r.top + cr - y : y - (r.bottom - 1 - cr);
			f32 d;
			if (qx > 0 && qy > 0) d = sqrtf(qx * qx + qy * qy) - cr;
			else d = (qx > qy ? qx : qy) - cr; // Signed distance to the edge: negative inside
			f32 a;
			if (d >= spread) continue;
			if (d >= 0) { f32 t = 1 - d / spread; a = strength * t * t; }
			else { f32 t = 1 + d / (spread * 0.7f); if (t <= 0) continue; a = strength * t * t; }
			u32 p = DrawingPixels[(iz)y * w + x];
			u32 out = 0;
			for (int k = 0; k < 3; k++) {
				f32 v = (f32)(p >> (16 - 8 * k) & 0xFF);
				v = 255 - (255 - v) * (1 - a * c[k] / 255); // Screen blend: light added, never darker
				out = out << 8 | (u32)(v + 0.5f);
			}
			DrawingPixels[(iz)y * w + x] = out;
		}
	}
}

static void InitSwitcherWindow(handle instance)
{
	// Create switcher window
	WNDCLASSEXW wcex = {0};
	wcex.cbSize = sizeof wcex;
	wcex.lpfnWndProc = SwitcherWindowProcedure;
	wcex.hInstance = instance;
	wcex.hCursor = LoadCursorW(null, IDC_ARROW);
	wcex.lpszClassName = L"cmdtabSwitcher";
	// TOOLWINDOW so the switcher itself does not appear as an Alt-Tab window (see IsAltTabWindow)
	Switcher = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, MAKEINTATOM(RegisterClassExW(&wcex)), null, 0, 0, 0, 0, 0, null, null, instance, null);
	// Clear all window styles for very plain window
	SetWindowLongW(Switcher, GWL_STYLE, 0);
	// Rounded window corners
	DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_ROUND;
	DwmSetWindowAttribute(Switcher, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof corners);

	// Slide overlay: never activates, ignores the mouse, hidden from Alt-Tab
	WNDCLASSEXW slideClass = {0};
	slideClass.cbSize = sizeof slideClass;
	slideClass.lpfnWndProc = DefWindowProcW;
	slideClass.hInstance = instance;
	slideClass.lpszClassName = L"cmdtabSlide";
	SlideOverlay = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
	                               MAKEINTATOM(RegisterClassExW(&slideClass)), null, WS_POPUP, 0, 0, 0, 0, null, null, instance, null);
	// Square corners and no shadow, so the snapshot lines up with the window under it
	DWM_WINDOW_CORNER_PREFERENCE square = DWMWCP_DONOTROUND;
	DwmSetWindowAttribute(SlideOverlay, DWMWA_WINDOW_CORNER_PREFERENCE, &square, sizeof square);

	// Window-preview panel: never activates (the switcher keeps the keyboard), hidden from Alt-Tab
	WNDCLASSEXW previewClass = {0};
	previewClass.cbSize = sizeof previewClass;
	previewClass.lpfnWndProc = PreviewWindowProcedure;
	previewClass.hInstance = instance;
	previewClass.hCursor = LoadCursorW(null, IDC_ARROW);
	previewClass.lpszClassName = L"cmdtabPreview";
	Preview = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
	                          MAKEINTATOM(RegisterClassExW(&previewClass)), null, WS_POPUP, 0, 0, 0, 0, null, null, instance, null);
	DwmSetWindowAttribute(Preview, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof corners);
}

static int RunCmdTab(handle instance, u16 *args)
{
	if (HasDebugLaunchArgument(args)) {
		AttachDebugConsole(L"cmdtab Debug Output");
	}

	Print(L"ARGS: %s\n", args);

	if (!HasAutorunLaunchArgument(args)) {
		AskAutorun();
	}
	if (AlreadyRunning()) {
		QuitSecondInstance();
	}

	// Initialize runtime-dependent settings, for example dependent on user's current kbd layout
	InitConfig();

	// The keyboard hook must answer within Windows' time limit even on battery: run above normal
	// priority and opt out of power throttling (EcoQoS), which slows background processes (Doruk, 2026-12-04)
	SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);
	PROCESS_POWER_THROTTLING_STATE throttling = {
		.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION,
		.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED,
		.StateMask = 0, // Never throttle
	};
	SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &throttling, sizeof throttling);

	//
	i32 _ = CoInitialize(null);

	InitSwitcherWindow(instance);
	InitWindowActivationTracking();
	InitKeyboardHook();
	CachePackagedApps(); // Resolve packaged apps' names and icons now, see CachePackagedApp
	// ...and keep looking: a packaged app that opens without coming to the front (e.g. WhatsApp
	// started minimized at login) fires neither activation event (Doruk, 2026-12-01)
	SetTimer(Switcher, PACKAGED_TIMER_ID, PACKAGED_SCAN_MS, null);

	// Run message loop
	// All of this thread's windows (the preview panel gets mouse input too); WM_DESTROY of the switcher ends it
	for (MSG msg; GetMessageW(&msg, null, 0, 0) > 0;) DispatchMessageW(&msg); // Not handling -1 errors. Whatever

	// Uninstall keyboard & event hooks
	PostThreadMessageW(HookThreadId, WM_QUIT, 0, 0); // The hook thread unhooks and ends
	UnhookWinEvent(HistoryHooks[1]);
	UnhookWinEvent(HistoryHooks[0]);

	//
	CoUninitialize();

	if (Mutex) ReleaseMutex(Mutex);

	Log(L"cmdtab quit\n");
	bool hasLeaks = _CrtDumpMemoryLeaks();
	Log(L"leaks? %s\n", hasLeaks ? L"YES" : L"No leaks.");
	if (hasLeaks) {
		Error(null, L"There were memory leaks.");
	}
	return hasLeaks;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpCmdLine, int nShowCmd)
{
	return RunCmdTab(hInstance, lpCmdLine);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nShowCmd)
{
	return RunCmdTab(hInstance, GetCommandLineW());
}

//=============
// Application
//=============

static void PrintApps(void)
{
	int windowsCount = 0;
	for (int i = 0; i < AppsCount; i++) {
		Log(L"%i ", i);
		struct app *app = &Apps[i];
		LogWindow(app->windows[0]);
		windowsCount += app->windowsCount;
		for (int j = 1; j < app->windowsCount; j++) {
			Log(L"  %i ", j);
			LogWindow(app->windows[j]);
		}
	}
	Log(L"%i apps %i windows, %i history:\n", AppsCount, windowsCount, HistoryCount);
	// And print History
	for (int i = 0; i < HistoryCount; i++) {
		Log(L"%i ", i);
		LogWindow(History[i]);
	}
}

static bool WindowIsBlacklisted(string *filename, string *windowClass)
{
	#define wcseq(str1, str2) (wcscmp(str1, str2) == 0)

	// Iterate blacklist. I allow three kinds of entries in the black list:
	// 1) {name,class} both name and class are specified and both must match
	// 2) {name,null}  only name is specified and must match
	// 3) {null,class} only class is specified and must match
	// 4) {null,null}  terminates array

	for (iz i = 0; i < countof(Config.blacklist); i++) {
		struct identifier ignored = Config.blacklist[i];
		if (ignored.filename && ignored.windowClass) {
			if (wcseq(ignored.filename, filename->text) &&
				wcseq(ignored.windowClass, windowClass->text)) {
				return true;
			}
		} else if (ignored.filename && !ignored.windowClass && wcseq(ignored.filename, filename->text)) {
			return true;
		} else if (!ignored.filename && ignored.windowClass && wcseq(ignored.windowClass, windowClass->text)) {
			return true;
		} else if (!ignored.filename && !ignored.windowClass) {
			break;
		}
	}
	return false;
}

static void AddToHistory(handle hwnd) {
	// Get hosted window in case of UWP host
	hwnd = GetCoreWindow(hwnd);
	// Already added and first?
	if (History[0] == hwnd) {
		Log(L"(already first in history) ");
		Log(L"activate window %s", GetAppHost(hwnd) != hwnd ? L"(uwp) " : L"");
		LogWindow(hwnd);
		return;
	}
	// Find 'hwnd' in previous history, shift other hwnds down to position of 'hwnd', and put 'hwnd' first
	for (int i = 1; i < HistoryCount; i++) {
		if (History[i] == hwnd) {
			memmove(&History[1], &History[0], sizeof History[0] * i);
			History[0] = hwnd;
			return;
		}
	}

	// 'hwnd' is not already tracked in activation history; so validate and add it

	// Basic checks for eligibility in Alt-Tab
	if (!IsAltTabWindow(hwnd)) {
		Log(L"(ignored) ");
		Log(L"activate window %s", GetAppHost(hwnd) != hwnd ? L"(uwp) " : L"");
		LogWindow(hwnd);
		return;
	}
	// Get module filepath, abort if failed (most likely access denied)
	string filepath = GetExePath(hwnd);
	if (filepath.length <= 0) {
		return; // Don't have to print error, since GetExePath already does that
	}
	// Check window against user-defined blacklist
	string exepath = filepath;
	u16 *bar = StrChrW(exepath.text, L'|'); // Web app key, see GetWebAppId
	if (bar) { *bar = 0; exepath.length = (i16)(bar - exepath.text); }
	string filename = StringFileName(&exepath, false);
	string class = GetWindowClass(hwnd);
	if (WindowIsBlacklisted(&filename, &class)) {
		Log(L"(blacklisted) ");
		Log(L"activate window %s", GetAppHost(hwnd) != hwnd ? L"(uwp) " : L"");
		LogWindow(hwnd);
		return;
	}

	// 'hwnd' is valid and should be added to activation history

	// Shift all hwnds down one position and put 'hwnd' first
	if (HistoryCount < countof(History)) {
		HistoryCount++;
	}
	memmove(&History[1], &History[0], sizeof History[0] * HistoryCount);
	History[0] = hwnd;
	Log(L"activate window %s", GetAppHost(hwnd) != hwnd ? L"(uwp) " : L"");
	LogWindow(hwnd);
}

static void AddToApps(handle hwnd)
{
	// 1. Get hosted window in case of UWP host
	hwnd = GetCoreWindow(hwnd);
	// 2. Basic checks for eligibility in Alt-Tab
	if (!IsAltTabWindow(hwnd)) {
		// These prints are very spammy since looots of windows are ignored
		//Log(L"(ignored) ");
		//Log(L"add window %s", GetAppHost(hwnd) != hwnd ? L"(uwp) " : L"");
		//LogWindow(hwnd);
		return;
	}
	// 3. Get module filepath, abort if failed (most likely access denied)
	string filepath = GetGroupingExePath(hwnd);
	if (filepath.length <= 0) {
		return; // Don't have to print error, since GetExePath already does that
	}
	// 4. Check window against user-defined blacklist
	string filename = StringFileName(&filepath, false);
	string class = GetWindowClass(hwnd);
	if (WindowIsBlacklisted(&filename, &class)) {
		Log(L"(blacklisted) ");
		Log(L"add window %s", GetAppHost(hwnd) != hwnd ? L"(uwp) " : L"");
		LogWindow(hwnd);
		return;
	}
	// 5. Find existing app with same module filepath
	struct app *app = null;
	for (int i = 0; i < AppsCount; i++) {
		if (StringsAreEqual(&filepath, &Apps[i].path)) {
			app = &Apps[i];
			break;
		}
	}
	// 6. If needed, create new app entry
	if (app && !Config.groupByApp) {
		if (AppsCount >= countof(Apps)) {
			Error(Switcher, L"ERROR reached max. apps\n");
			return;
		}
		// This app is already listed, but we're not grouping by app so create
		// additional entries for each app window and *copy the existing app info*
		// (except title ofc)
		struct app *window = &Apps[AppsCount++];
		if (window->icon) DestroyIcon(window->icon);
		FreeGroupIcons(window);
		window->path = app->path;
		window->title = GetWindowTitle(hwnd);
		window->icon = app->icon; // TODO Does this lead to double free app->icon?
		window->windowsCount = 0;
		//
		app = window;
	} else if (!app) {
		if (AppsCount >= countof(Apps)) {
			Error(Switcher, L"ERROR reached max. apps\n");
			return;
		}
		struct packagedapp *packaged = FindPackagedApp(&filepath); // Filled outside this kbd hook, see CachePackagedApp
		string title = Config.groupByApp ? (packaged ? packaged->name : GetAppName(&filepath)) : GetWindowTitle(hwnd); // TODO Fall back to app name for empty window titles
		// This app is not previously added, so create new app entry for it
		// Since I reset by truncating (setting AppsCount to 0), make sure to overwrite all struct fields when reusing array slots
		app = &Apps[AppsCount++];
		if (app->icon) DestroyIcon(app->icon); // In fact, I have to do a little lazy cleanup
		FreeGroupIcons(app);
		app->path = filepath;
		app->title = title;
		app->icon = packaged ? CopyIcon(packaged->icon) : GetAppIcon(&filepath); // Copy, since app icons are destroyed on reuse
		app->windowsCount = 0; // Same truncation trick here (but hwnds are not structs, so no fields to overwrite)
	}
	if (app->windowsCount >= countof(app->windows)) {
		Error(Switcher, L"ERROR reached max. windows for app\n");
		return;
	}
	// 7. Add window to app's window list (even if only 1 per entry in case of !Config.groupByApp)
	app->windows[app->windowsCount++] = hwnd;
	//
	Log(L"add window %s", GetAppHost(hwnd) != hwnd ? L"(uwp) " : L"");
	LogWindow(hwnd);
}

static void ActivateWindow(handle hwnd)
{
	// Find existing app and window
	struct app *app = null;
	handle *window = null;
	for (int i = 0; i < AppsCount; i++) {
		app = &Apps[i];
		for (int j = 0; j < app->windowsCount; j++) {
			if (app->windows[j] == hwnd) {
				window = &app->windows[j];
				break;
			}
		}
		if (window) break;
	}
	// Put window first in app's window list and app first in app list
	if (window) {
		if (window > &app->windows[0]) { // Don't shift if already first
			// Shift other windows down to position of 'window' and put 'window' first
			memmove(&app->windows[1], &app->windows[0], sizeof app->windows[0] * (window - app->windows)); // i.e. index of 'window'
			app->windows[0] = hwnd;
		}
		if (app > &Apps[0]) { // Don't shift if already first
			// Shift other apps down to position of 'app' and put 'app' first
			struct app temp = *app; // This is a 1.6kb copy
			memmove(&Apps[1], &Apps[0], sizeof Apps[0] * (app - Apps)); // i.e. index of 'app'
			Apps[0] = temp;
		}
	}
}

static BOOL CALLBACK _AddToApps(HWND hwnd, LPARAM lparam)
{
	// EnumWindowsProc used by UpdateApps to call AddToApps with every top-level window enumerated by EnumWindows
	(*((int *)lparam))++; // Increment window counter arg
	AddToApps(hwnd);
	return true; // Return true to continue EnumWindows
}

// Windows just asked to close by Alt-Q on a snap group: left out of the list until DyingUntil,
// even if they take a moment to close (one that refuses, e.g. to ask about saving, comes back)
static handle ClosingWindows[4];
static int    ClosingCount;

static void RemoveClosingWindows(void)
{
	for (int i = 0; i < AppsCount; i++) {
		struct app *app = &Apps[i];
		iz kept = 0;
		for (iz j = 0; j < app->windowsCount; j++) {
			bool closing = false;
			for (int c = 0; c < ClosingCount; c++) closing |= ClosingWindows[c] == app->windows[j];
			if (!closing) app->windows[kept++] = app->windows[j];
		}
		app->windowsCount = kept;
		if (kept == 0) {
			struct app removed = *app;
			memmove(&Apps[i], &Apps[i+1], (AppsCount - i - 1) * sizeof *app);
			Apps[AppsCount-1] = removed;
			AppsCount--;
			i--;
		}
	}
}

// Drops the windows of 'pid' from 'Apps'; an app left without windows moves
// past the end of the list (swapped, not overwritten, so its icon handle
// stays owned by exactly one slot)
static void RemoveProcessWindows(ULONG pid)
{
	for (int i = 0; i < AppsCount; i++) {
		struct app *app = &Apps[i];
		iz kept = 0;
		for (iz j = 0; j < app->windowsCount; j++) {
			ULONG owner = 0;
			GetWindowThreadProcessId(app->windows[j], &owner);
			if (owner != pid) app->windows[kept++] = app->windows[j];
		}
		app->windowsCount = kept;
		if (kept == 0) {
			struct app removed = *app;
			memmove(&Apps[i], &Apps[i+1], (AppsCount - i - 1) * sizeof *app);
			Apps[AppsCount-1] = removed;
			AppsCount--;
			i--;
		}
	}
}

// ========================================
// Taskbar pairs (Doruk, 2026-12-27)
// ========================================
// Claude + its Telegram bot console, and OpenCode + the Qwen server console, get one taskbar button
// each: while the app has a window, the console's own button is taken off the taskbar, so one click
// opens the app instead of a choice of two thumbnails. The console is reached with Alt-T in the
// switcher. Without an app window the console gets its button back. Repeated from a timer and on
// activation, because Windows adds the button again when a window is shown or Explorer restarts.

static const CLSID PairTaskbarCLSID = {0x56FDF344, 0xFD6D, 0x11D0, {0x95, 0x8A, 0x00, 0x60, 0x97, 0xC9, 0xA0, 0x90}}; // CLSID_TaskbarList
static const IID PairTaskbarIID = {0x56FDF342, 0xFD6D, 0x11D0, {0x95, 0x8A, 0x00, 0x60, 0x97, 0xC9, 0xA0, 0x90}}; // IID_ITaskbarList

static struct pair { handle consoles[4]; int count; handle app; bool hidden; } TaskbarPairs[2] = {{.hidden = true}, {.hidden = true}}; // 0: Claude, 1: OpenCode. An earlier cmdtab may have been ended before giving the buttons back

static BOOL CALLBACK _FindPairConsoles(HWND hwnd, LPARAM lparam)
{
	if (!IsWindowVisible(hwnd)) return true;
	int i = IsClaudeBotWindow(hwnd) ? 0 : IsQwenWindow(hwnd) ? 1 : -1;
	if (i >= 0 && TaskbarPairs[i].count < countof(TaskbarPairs[i].consoles)) {
		TaskbarPairs[i].consoles[TaskbarPairs[i].count++] = hwnd;
	}
	return true;
}

static BOOL CALLBACK _FindPairApp(HWND hwnd, LPARAM lparam)
{
	struct pair *pair = (struct pair *)lparam;
	if (!IsAltTabWindow(hwnd) || GetWindowTextLengthW(hwnd) <= 0) return true;
	string path = GetExePath(hwnd);
	if (path.length <= 0) return true;
	if (pair == &TaskbarPairs[0] ? !IsClaudeAppPath(path.text) : !IsOpenCodePath(path.text)) return true;
	pair->app = hwnd;
	return false; // Stop looking
}

static void SyncTaskbarPairs(bool restore) // restore: give every console its button back (cmdtab is quitting)
{
	for (int i = 0; i < countof(TaskbarPairs); i++) TaskbarPairs[i].count = 0;
	EnumWindows(_FindPairConsoles, 0);
	ITaskbarList *taskbar = null;
	for (int i = 0; i < countof(TaskbarPairs); i++) {
		struct pair *pair = &TaskbarPairs[i];
		if (!pair->count) { pair->hidden = false; continue; }
		if (!pair->app || !IsAltTabWindow(pair->app)) { // Looked up again only when the known window is gone
			pair->app = null;
			EnumWindows(_FindPairApp, (LPARAM)pair);
		}
		bool hide = pair->app && !restore;
		if (!hide && !pair->hidden) continue;
		if (!taskbar) {
			if (FAILED(CoCreateInstance(&PairTaskbarCLSID, null, CLSCTX_INPROC_SERVER, &PairTaskbarIID, (void **)&taskbar))) return;
			if (FAILED(ITaskbarList_HrInit(taskbar))) { ITaskbarList_Release(taskbar); return; }
		}
		for (int c = 0; c < pair->count; c++) {
			if (hide) ITaskbarList_DeleteTab(taskbar, pair->consoles[c]);
			else ITaskbarList_AddTab(taskbar, pair->consoles[c]);
		}
		pair->hidden = hide;
	}
	if (taskbar) ITaskbarList_Release(taskbar);
}

// ========================================
// Steam games (Doruk, 2026-11-26)
// ========================================
// While a Steam game (e.g. Overwatch, CS2) is open, Steam itself is left out of the switcher; the
// game gets a dark blue halo, and Alt+S on it brings Steam up.

static handle SteamWindow; // Most recent Steam window left out of the list (null: none listed, e.g. Steam in the tray)

static bool IsSteamGamePath(const u16 *path)
{
	return StrStrIW(path, L"\\steamapps\\common\\") && !StrStrIW(path, L"\\wallpaper_engine\\"); // Wallpaper Engine isn't a game
}

static bool IsSteamClientPath(const u16 *path)
{
	const u16 *name = PathFindFileNameW(path);
	return !_wcsicmp(name, L"steamwebhelper.exe") || !_wcsicmp(name, L"steam.exe");
}

static void HideSteamBehindGames(void)
{
	SteamWindow = null;
	bool game = false;
	for (int i = 0; i < AppsCount && !game; i++) {
		game = IsSteamGamePath(Apps[i].path.text);
		for (int m = 0; m < Apps[i].groupCount && !game; m++) game = IsSteamGamePath(Apps[i].groupPaths[m].text);
	}
	if (!game) return;
	for (int i = 0; i < AppsCount; i++) {
		struct app *app = &Apps[i];
		if (app->groupCount || !IsSteamClientPath(app->path.text)) continue;
		if (!SteamWindow && app->windowsCount) SteamWindow = app->windows[0];
		struct app removed = *app; // Rotated to the end, so its icon stays owned by one slot
		memmove(&Apps[i], &Apps[i + 1], (AppsCount - i - 1) * sizeof *app);
		Apps[AppsCount - 1] = removed;
		AppsCount--;
		i--;
	}
}

// ========================================
// Snap groups (Doruk, 2026-11-24)
// ========================================
// Like the taskbar's snap groups: windows snapped side by side (Snap Layouts) that together fill
// a monitor get one entry instead of their apps, drawn as the apps' icons close together, which
// brings them all back at once. Windows doesn't expose its own snap groups, so a group is: two to four
// arranged (snapped) windows on one monitor, not overlapping, covering at least 85% of its work
// area, picked in order of recent use.

#define GROUP_MAX 4
#define GROUP_GAP 0.1f // Gap between a group's icons, in icon widths (other icons sit ~0.75 apart)

static f32 AppUnits(struct app *a) // Width of an entry, in icon widths
{
	return a->groupCount ? a->groupCount + (a->groupCount - 1) * GROUP_GAP : 1;
}

static i64 RectArea(RECT r)
{
	return r.right > r.left && r.bottom > r.top ? (i64)(r.right - r.left) * (r.bottom - r.top) : 0;
}

typedef BOOL (WINAPI *IsWindowArrangedFn)(HWND);

static void AddSnapGroups(void)
{
	static IsWindowArrangedFn isArranged;
	static bool looked;
	if (!looked) {
		looked = true;
		isArranged = (IsWindowArrangedFn)(void *)GetProcAddress(GetModuleHandleW(L"user32.dll"), "IsWindowArranged"); // Windows 10 2004+
	}
	if (!isArranged) return;

	struct cand { handle hwnd; int app; HMONITOR mon; RECT r; bool used; };
	static struct cand c[64];
	int n = 0;
	for (int i = 0; i < AppsCount && n < 64; i++) {
		for (iz j = 0; j < Apps[i].windowsCount && n < 64; j++) {
			handle w = Apps[i].windows[j];
			handle host = GetAppHost(w);
			if (IsIconic(host) || !isArranged(host)) continue;
			RECT r = {0};
			if (FAILED(DwmGetWindowAttribute(host, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r))) GetWindowRect(host, &r);
			c[n++] = (struct cand){w, i, MonitorFromWindow(host, MONITOR_DEFAULTTONEAREST), r, false};
		}
	}

	struct spec { int pos, count; handle windows[GROUP_MAX]; handle icons[GROUP_MAX]; string paths[GROUP_MAX]; string title; };
	static struct spec specs[8];
	int specCount = 0;
	handle fg = GetCoreWindow(GetForegroundWindow());
	for (int s = 0; s < n && specCount < 8; s++) {
		if (c[s].used) continue;
		MONITORINFO mi = {.cbSize = sizeof mi};
		if (!GetMonitorInfoW(c[s].mon, &mi)) continue;
		i64 work = RectArea(mi.rcWork);
		if (!work) continue;
		int members[GROUP_MAX], count = 0;
		i64 covered = 0;
		for (int k = s; k < n && count < GROUP_MAX; k++) {
			if (c[k].used || c[k].mon != c[s].mon) continue;
			RECT in;
			IntersectRect(&in, &c[k].r, &mi.rcWork);
			i64 a = RectArea(in);
			if (a < work / 20) continue;
			bool overlaps = false;
			for (int m = 0; m < count && !overlaps; m++) {
				RECT o;
				IntersectRect(&o, &c[k].r, &c[members[m]].r);
				overlaps = RectArea(o) * 10 > a;
			}
			if (overlaps) continue;
			members[count++] = k;
			covered += a;
		}
		if (count < 2 || covered * 100 < work * 85) continue;
		struct spec *g = &specs[specCount++];
		*g = (struct spec){0};
		int minApp = 1 << 30, maxApp = -1;
		bool active = false;
		for (int m = 0; m < count; m++) {
			struct cand *k = &c[members[m]];
			k->used = true;
			g->windows[m] = k->hwnd;
			g->icons[m] = Apps[k->app].icon;
			g->paths[m] = Apps[k->app].path;
			if (k->app < minApp) minApp = k->app;
			if (k->app > maxApp) maxApp = k->app;
			if (k->hwnd == fg) active = true;
			i32 len = g->title.length > 0 ? g->title.length : 0;
			i32 wrote = swprintf(g->title.text + len, countof(g->title.text) - len, m ? L" + %ls" : L"%ls", Apps[k->app].title.text);
			if (wrote > 0) g->title.length = (i16)(len + wrote);
		}
		g->count = count;
		(void)active; (void)maxApp;
		g->pos = minApp; // Takes the place of its most recently used app
	}

	// Insert from the back, so earlier positions stay valid
	for (int a = 0; a < specCount; a++) {
		int best = a;
		for (int b = a + 1; b < specCount; b++) if (specs[b].pos > specs[best].pos) best = b;
		struct spec t = specs[a]; specs[a] = specs[best]; specs[best] = t;
	}
	for (int a = 0; a < specCount && AppsCount < countof(Apps); a++) {
		struct spec *g = &specs[a];
		int pos = g->pos > AppsCount ? AppsCount : g->pos;
		struct app *spare = &Apps[AppsCount]; // Stale slot about to be overwritten by the shift
		if (spare->icon) DestroyIcon(spare->icon);
		spare->icon = null;
		FreeGroupIcons(spare);
		memmove(&Apps[pos + 1], &Apps[pos], sizeof Apps[0] * (AppsCount - pos));
		AppsCount++;
		struct app *e = &Apps[pos]; // Still a shallow copy of its neighbour: overwrite, don't free
		e->path = (string){.text = L"", .length = 0};
		e->title = g->title;
		e->icon = null;
		e->windowsCount = g->count;
		e->groupCount = g->count;
		for (int m = 0; m < g->count; m++) {
			e->windows[m] = g->windows[m];
			e->groupIcons[m] = CopyIcon(g->icons[m]);
			e->groupPaths[m] = g->paths[m];
		}
		Log(L"snap group of %i windows at %i\n", g->count, pos);
	}

	// A grouped window shows only in its group (Doruk, 2026-11-24): take it out of its app, and drop
	// apps left with no windows. An app that still has other, ungrouped windows stays for those.
	// Dropped slots rotate to the end, so each icon stays owned by exactly one slot.
	if (!specCount) return;
	for (int i = 0; i < AppsCount; i++) {
		struct app *app = &Apps[i];
		if (app->groupCount) continue;
		iz kept = 0;
		for (iz j = 0; j < app->windowsCount; j++) {
			bool grouped = false;
			for (int a = 0; a < specCount && !grouped; a++)
				for (int m = 0; m < specs[a].count && !grouped; m++) grouped = specs[a].windows[m] == app->windows[j];
			if (!grouped) app->windows[kept++] = app->windows[j];
		}
		app->windowsCount = kept;
		if (kept == 0) {
			struct app removed = *app;
			memmove(&Apps[i], &Apps[i + 1], (AppsCount - i - 1) * sizeof *app);
			Apps[AppsCount - 1] = removed;
			AppsCount--;
			i--;
		}
	}
}

static void UpdateApps(void)
{
	// Rebuild the whole window list and measure how long it takes
	i64 start = StartMeasuring();
	int windowsCount = 0;
	AppsCount = 0;
	// Add all running windows on the system to the Apps array, filtering unwanted
	// windows and grouping them by app
	// EnumWindows enumerates windows by Z-order, not activation order
	EnumWindows(_AddToApps, (LPARAM)&windowsCount); // _AddToApps calls AddToApps with every top-level window enumerated by EnumWindows
	// Now run all added windows through our own History record, sorting them
	// by the order we've observed them to be activated
	// First time this function is called we may not have observed any window
	// activations yet, but we know that the foreground window is the most
	// recently activated window
	AddToHistory(GetForegroundWindow()); // "Activate" foreground window to record it in window activation history
	for (int i = HistoryCount-1; i >= 0; i--) {
		ActivateWindow(History[i]);
	}
	for (int d = 0; d < DyingCount && (i32)(DyingUntil - timeGetTime()) > 0; d++) {
		RemoveProcessWindows(DyingPids[d]);
	}
	if (ClosingCount && (i32)(DyingUntil - timeGetTime()) > 0) {
		RemoveClosingWindows();
	}
	if (Config.groupByApp) AddSnapGroups();
	if (Config.groupByApp) HideSteamBehindGames();
	Print(L"UpdateApps (%i windows) %llims elapsed\n", windowsCount, FinishMeasuring(start));
	PrintApps();
}

static void SelectFirstApp(void)
{
	// Contrary to 0da13fd's commit message, this function is not split into
	// *App and *Window variants like the SelectNext* functions below are
	/*dbg*/ handle *oldWindow = SelectedWindow;
	if (AppsCount > 0) {
		SelectedApp = &Apps[0];
		SelectedWindow = &Apps[0].windows[0];
	} else {
		SelectedApp = null;
		SelectedWindow = null;
		Log(L"nothing to select\n");
	}
	/*dbg*/
	if (oldWindow != SelectedWindow) {
		Log(L"select first ");
		LogWindow(*SelectedWindow);
	}
}

static void SelectNextApp(bool reverse, bool wrap)
{
	//assert(SelectedApp && SelectedWindow);
	/*dbg*/ handle *oldWindow = SelectedWindow;
	struct app *firstApp = &Apps[0];
	struct app  *lastApp = &Apps[AppsCount-1];
	if (reverse) {
		if (SelectedApp > firstApp) {
			SelectedApp--;
		} else if (wrap) {
			SelectedApp = lastApp;
		}
	} else {
		if (SelectedApp < lastApp) {
			SelectedApp++;
		} else if (wrap) {
			SelectedApp = firstApp;
		}
	}
	SelectedWindow = &SelectedApp->windows[0];
	/*dbg*/
	if (oldWindow != SelectedWindow) {
		Log(L"select app ");
		LogWindow(*SelectedWindow);
	}
}

static void SelectSameApp(bool reverse, bool wrap)
{
	struct app *firstApp = &Apps[0];
	struct app  *lastApp = &Apps[AppsCount-1];
	if (reverse) {
		for (struct app *app = SelectedApp-1; app >= firstApp; app--) {
			if (StringsAreEqual(&app->path, &SelectedApp->path)) {
				SelectedApp = app;
				SelectedWindow = &SelectedApp->windows[0];
				return;
			}
		}
		if (!wrap) return;
		for (struct app *app = lastApp; app > SelectedApp; app--) {
			if (StringsAreEqual(&app->path, &SelectedApp->path)) {
				SelectedApp = app;
				SelectedWindow = &SelectedApp->windows[0];
				return;
			}
		}
	} else {
		for (struct app *app = SelectedApp+1; app <= lastApp; app++) {
			if (StringsAreEqual(&app->path, &SelectedApp->path)) {
				SelectedApp = app;
				SelectedWindow = &SelectedApp->windows[0];
				return;
			}
		}
		if (!wrap) return;
		for (struct app *app = firstApp; app < SelectedApp; app++) {
			if (StringsAreEqual(&app->path, &SelectedApp->path)) {
				SelectedApp = app;
				SelectedWindow = &SelectedApp->windows[0];
				return;
			}
		}
	}
}

static void SelectNextWindow(bool reverse, bool wrap)
{
	if (!Config.groupByApp) {
		SelectSameApp(reverse, wrap);
		return;
	}

	//assert(SelectedApp && SelectedWindow);
	/*dbg*/ handle *oldWindow = SelectedWindow;
	handle *firstWindow = &SelectedApp->windows[0];
	handle  *lastWindow = &SelectedApp->windows[SelectedApp->windowsCount-1];
	if (reverse) {
		if (SelectedWindow > firstWindow) {
			SelectedWindow--;
		} else if (wrap) {
			SelectedWindow = lastWindow;
		}
	} else {
		if (SelectedWindow < lastWindow) {
			SelectedWindow++;
		} else if (wrap) {
			SelectedWindow = firstWindow;
		}
	}
	/*dbg*/
	if (oldWindow != SelectedWindow) {
		Log(L"select window ");
		LogWindow(*SelectedWindow);
	}
}

static void ResizeSwitcher(void)
{
	// Get DPI of monitor where the mouse pointer is
	f32 scale = GetDpiForMouseMonitor() / 96.0;

	u32 iconSize           = scale * Config.iconSize;
	u32 iconHorzMargin     = scale * Config.iconHorzMargin;
	u32 switcherHorzMargin = scale * Config.switcherHorzMargin;
	u32 switcherVertMargin = scale * Config.switcherVertMargin;

	// Use the monitor where the mouse pointer is currently placed (#5)
	POINT mousePos = {0};
	MONITORINFO mi = {.cbSize = sizeof mi};
	GetCursorPos(&mousePos);
	GetMonitorInfoW(MonitorFromPoint(mousePos, MONITOR_DEFAULTTONEAREST), &mi);

	f32 units = 0, maxUnits = 1;
	for (int i = 0; i < AppsCount; i++) {
		units += AppUnits(&Apps[i]);
		if (AppUnits(&Apps[i]) > maxUnits) maxUnits = AppUnits(&Apps[i]);
	}
	u32   iconsWidth = (u32)(units * iconSize + 0.5f);
	u32 paddingWidth = AppsCount * iconHorzMargin * 2;
	u32  marginWidth =         2 * switcherHorzMargin;
	u32     iconRows = 1;
	u32  iconsHeight =  iconRows * iconSize;
	u32 marginHeight =         2 * switcherVertMargin;

	// Room for the magnification: at most about DockRange icons' worth of
	// extra width across the bulge, and the focused icon's extra height
	u32 dockWidth  = (DockMaxScale - 1) * iconSize * (DockRange + 0.5f) * maxUnits;
	u32 dockHeight = (DockMaxScale - 1) * iconSize;

	u32 w = iconsWidth + paddingWidth + marginWidth + dockWidth;
	u32 h = iconsHeight + marginHeight + dockHeight;
	i32 x = mi.rcMonitor.left + (mi.rcMonitor.right - mi.rcMonitor.left - w) / 2;
	i32 y = mi.rcMonitor.top + (mi.rcMonitor.bottom - mi.rcMonitor.top - h) / 2;

	MoveWindow(Switcher, x, y, w, h, false); // Yes, "MoveWindow" means "ResizeWindow"

	// Prevent accidental mouse selection
	MouseX = 0;
	MouseY = 0;

	// Resize off-screen double-buffering bitmap and save calculated dimensions
	RECT resized = {x, y, x+w, y+h};
	if (!EqualRect(&DrawingDims.drawRect, &resized)) {
		DrawingDims.drawRect           = resized;
		DrawingDims.drawScale          = scale;
		DrawingDims.iconSize           = iconSize;
		DrawingDims.iconHorzMargin     = iconHorzMargin;
		DrawingDims.switcherHorzMargin = switcherHorzMargin;
		DrawingDims.switcherVertMargin = switcherVertMargin;
		DrawingDims.selOutline         = scale *  3.5;
		DrawingDims.selRadius          = scale * 10;
		DrawingDims.selHorzOff         = scale *  6; // Selection rectangle offset (actual pixel offsets depends on SEL_RADIUS)
		DrawingDims.selVertOff         = scale * 10; // Selection rectangle offset (actual pixel offsets depends on SEL_RADIUS)

		handle context = GetDC(Switcher);
		DeleteDC(DrawingContext);
		DrawingContext = CreateCompatibleDC(context);
		DeleteObject(DrawingBitmap);
		// 32-bit top-down DIB so GlassFinish can write per-pixel alpha
		BITMAPINFO bmi = {0};
		bmi.bmiHeader.biSize        = sizeof bmi.bmiHeader;
		bmi.bmiHeader.biWidth       = w;
		bmi.bmiHeader.biHeight      = -(i32)h;
		bmi.bmiHeader.biPlanes      = 1;
		bmi.bmiHeader.biBitCount    = 32;
		bmi.bmiHeader.biCompression = BI_RGB;
		DrawingBitmap = CreateDIBSection(context, &bmi, DIB_RGB_COLORS, (void **)&DrawingPixels, null, 0);
		handle oldBitmap = (handle)SelectObject(DrawingContext, DrawingBitmap);
		DeleteObject(oldBitmap);
		ReleaseDC(Switcher, context);
	}
}

// ========================================
// Smooth icons (Doruk, 2026-11-24)
// ========================================
// DrawIconEx shrinks a 256 px icon by skipping pixels, which looks jagged at switcher sizes
// (most visible on a large, low-DPI monitor). Each app's icon is turned into a chain of
// half-size copies (mipmaps) once, and every draw is area-filtered from the nearest larger copy
// straight into the switcher's pixels. Old icons that come as a small image in the corner of an
// empty 256 px square are cropped to that image.

#define SMOOTH_MAX    64
#define SMOOTH_LEVELS 9

struct smoothicon {
	string path;
	i32 levels;
	i32 size[SMOOTH_LEVELS];
	u32 *pix[SMOOTH_LEVELS]; // Premultiplied BGRA, size*size each
	bool failed;             // Couldn't read the icon: draw it with DrawIconEx
};
static struct smoothicon SmoothIcons[SMOOTH_MAX];
static int SmoothCount, SmoothNext;

static void SmoothFree(struct smoothicon *s)
{
	for (int i = 0; i < s->levels; i++) free(s->pix[i]);
	memset(s, 0, sizeof *s);
}

static void SmoothForget(string *path) // Drop a cached icon, so it is read again from the app's current icon
{
	for (int i = 0; i < SmoothCount; i++) {
		if (StringsAreEqual(path, &SmoothIcons[i].path)) SmoothFree(&SmoothIcons[i]);
	}
}

// Reads an icon's pixels as premultiplied BGRA (square), cropping the empty padding around a small image
static u32 *SmoothReadIcon(HICON icon, i32 *outSize)
{
	ICONINFO ii = {0};
	if (!GetIconInfo(icon, &ii)) return null;
	u32 *px = null, *mask = null;
	BITMAP bm = {0};
	if (!ii.hbmColor || !GetObjectW(ii.hbmColor, sizeof bm, &bm) || bm.bmWidth != bm.bmHeight || bm.bmWidth <= 0 || bm.bmWidth > 512) goto done;
	i32 n = bm.bmWidth;
	BITMAPINFO bi = {.bmiHeader = {.biSize = sizeof bi.bmiHeader, .biWidth = n, .biHeight = -n, .biPlanes = 1, .biBitCount = 32, .biCompression = BI_RGB}};
	px = malloc((iz)n * n * 4);
	HDC dc = GetDC(null);
	bool ok = px && GetDIBits(dc, ii.hbmColor, 0, n, px, &bi, DIB_RGB_COLORS) == n;
	bool hasAlpha = false;
	for (iz i = 0; ok && i < (iz)n * n; i++) if (px[i] >> 24) { hasAlpha = true; break; }
	if (ok && !hasAlpha) { // Old icon without alpha: transparency comes from the mask
		mask = malloc((iz)n * n * 4);
		ok = mask && GetDIBits(dc, ii.hbmMask, 0, n, mask, &bi, DIB_RGB_COLORS) == n;
		for (iz i = 0; ok && i < (iz)n * n; i++) px[i] = (px[i] & 0xFFFFFF) | ((mask[i] & 0xFFFFFF) ? 0u : 0xFF000000u);
	}
	ReleaseDC(null, dc);
	if (!ok) { free(px); px = null; goto done; }
	// Premultiply, and find where the visible pixels are
	i32 right = 0, bottom = 0;
	for (i32 y = 0; y < n; y++) for (i32 x = 0; x < n; x++) {
		u32 p = px[(iz)y * n + x], a = p >> 24;
		if (!a) { px[(iz)y * n + x] = 0; continue; }
		u32 b = (p & 0xFF) * a / 255, g = (p >> 8 & 0xFF) * a / 255, r = (p >> 16 & 0xFF) * a / 255;
		px[(iz)y * n + x] = a << 24 | r << 16 | g << 8 | b;
		if (x + 1 > right) right = x + 1;
		if (y + 1 > bottom) bottom = y + 1;
	}
	i32 side = right > bottom ? right : bottom;
	if (side > 0 && side <= n / 2) { // A small image in the corner of a big empty square: keep just the image
		for (i32 y = 0; y < side; y++) memmove(&px[(iz)y * side], &px[(iz)y * n], (iz)side * 4);
		n = side;
	}
	*outSize = n;
done:
	free(mask);
	if (ii.hbmColor) DeleteObject(ii.hbmColor);
	if (ii.hbmMask) DeleteObject(ii.hbmMask);
	return px;
}

static struct smoothicon *SmoothGet(string *path, HICON icon)
{
	for (int i = 0; i < SmoothCount; i++) {
		if (StringsAreEqual(path, &SmoothIcons[i].path)) return &SmoothIcons[i];
	}
	struct smoothicon *s;
	if (SmoothCount < SMOOTH_MAX) {
		s = &SmoothIcons[SmoothCount++];
	} else {
		s = &SmoothIcons[SmoothNext];
		SmoothNext = (SmoothNext + 1) % SMOOTH_MAX;
		SmoothFree(s);
	}
	s->path = *path;
	i32 n = 0;
	u32 *px = SmoothReadIcon(icon, &n);
	if (!px) { s->failed = true; return s; }
	s->pix[0] = px; s->size[0] = n; s->levels = 1;
	while (s->levels < SMOOTH_LEVELS && n / 2 >= 8) { // Each level: 2x2 average of the one above
		i32 m = n / 2;
		u32 *src = s->pix[s->levels - 1], *dst = malloc((iz)m * m * 4);
		if (!dst) break;
		for (i32 y = 0; y < m; y++) for (i32 x = 0; x < m; x++) {
			u32 q[4] = {src[(iz)(2 * y) * n + 2 * x], src[(iz)(2 * y) * n + 2 * x + 1], src[(iz)(2 * y + 1) * n + 2 * x], src[(iz)(2 * y + 1) * n + 2 * x + 1]};
			u32 out = 0;
			for (int k = 24; k >= 0; k -= 8) out = out << 8 | (((q[0] >> k & 0xFF) + (q[1] >> k & 0xFF) + (q[2] >> k & 0xFF) + (q[3] >> k & 0xFF) + 2) >> 2);
			dst[(iz)y * m + x] = out;
		}
		s->pix[s->levels] = dst; s->size[s->levels] = m; s->levels++;
		n = m;
	}
	return s;
}

struct smoothtap { i32 i0, n; f32 w[4]; };

// Filter taps for one axis: area average when shrinking (ratio 1..2), linear when enlarging
static void SmoothTaps(struct smoothtap *taps, i32 dst, i32 src)
{
	f32 r = (f32)src / dst;
	for (i32 d = 0; d < dst; d++) {
		struct smoothtap *t = &taps[d];
		memset(t, 0, sizeof *t);
		if (r >= 1) {
			f32 a = d * r, b = a + r;
			t->i0 = (i32)a;
			for (i32 i = t->i0; i < src && (f32)i < b && t->n < 4; i++) {
				f32 lo = a > i ? a : (f32)i, hi = b < i + 1 ? b : (f32)(i + 1);
				t->w[t->n++] = (hi - lo) / r;
			}
		} else {
			f32 c = (d + 0.5f) * r - 0.5f;
			if (c < 0) c = 0;
			i32 i = (i32)c;
			f32 f = c - i;
			t->i0 = i;
			t->w[0] = 1 - f; t->n = 1;
			if (i + 1 < src) { t->w[1] = f; t->n = 2; } else t->w[0] = 1;
		}
	}
}

// Draws an app's icon area-filtered into the switcher's pixels; false means use DrawIconEx instead
static bool DrawIconSmooth(string *path, HICON icon, i32 left, i32 top, i32 size)
{
	if (!DrawingPixels || !icon || size <= 0 || size > 1024) return false;
	struct smoothicon *s = SmoothGet(path, icon);
	if (!s || s->failed || s->levels <= 0) return false;
	int L = 0; // Smallest copy that is still at least as big as the target
	while (L + 1 < s->levels && s->size[L + 1] >= size) L++;
	i32 n = s->size[L];
	u32 *src = s->pix[L];
	struct smoothtap taps[1024];
	SmoothTaps(taps, size, n);
	i32 w = DrawingDims.drawRect.right - DrawingDims.drawRect.left;
	i32 h = DrawingDims.drawRect.bottom - DrawingDims.drawRect.top;
	GdiFlush();
	for (i32 dy = 0; dy < size; dy++) {
		i32 y = top + dy;
		if (y < 0 || y >= h) continue;
		struct smoothtap *ty = &taps[dy];
		for (i32 dx = 0; dx < size; dx++) {
			i32 x = left + dx;
			if (x < 0 || x >= w) continue;
			struct smoothtap *tx = &taps[dx];
			f32 c[4] = {0};
			for (i32 j = 0; j < ty->n; j++) {
				u32 *row = &src[(iz)(ty->i0 + j) * n + tx->i0];
				for (i32 i = 0; i < tx->n; i++) {
					u32 p = row[i];
					if (!p) continue;
					f32 wt = ty->w[j] * tx->w[i];
					c[0] += wt * (p & 0xFF); c[1] += wt * (p >> 8 & 0xFF); c[2] += wt * (p >> 16 & 0xFF); c[3] += wt * (p >> 24);
				}
			}
			if (c[3] < 0.5f) continue;
			u32 *d = &DrawingPixels[(iz)y * w + x];
			f32 inv = 1 - c[3] / 255;
			u32 out = *d & 0xFF000000u; // Keep the switcher's own alpha byte
			for (int k = 0; k < 3; k++) {
				f32 v = c[k] + (f32)(*d >> (8 * k) & 0xFF) * inv;
				out |= (u32)(v > 255 ? 255 : v + 0.5f) << (8 * k);
			}
			*d = out;
		}
	}
	return true;
}

// Draws an entry's icon, or a snap group's icons side by side, close together
static void DrawAppIcon(struct app *app, RECT r, HBRUSH bg)
{
	i32 size = r.bottom - r.top;
	if (app->groupCount) {
		f32 step = size * (1 + GROUP_GAP);
		for (iz k = 0; k < app->groupCount; k++) {
			i32 x = r.left + (i32)(k * step + 0.5f);
			if (!DrawIconSmooth(&app->groupPaths[k], app->groupIcons[k], x, r.top, size))
				DrawIconEx(DrawingContext, x, r.top, app->groupIcons[k], size, size, 0, bg, DI_NORMAL);
		}
		return;
	}
	if (r.right - r.left != size || !DrawIconSmooth(&app->path, app->icon, r.left, r.top, size))
		DrawIconEx(DrawingContext, r.left, r.top, app->icon, r.right - r.left, size, 0, bg, DI_NORMAL);
}

static void DrawApp(struct app *app, RECT appRect, RECT windowRect)
{
	u32 ICON_WIDTH = DrawingDims.iconSize;
	u32 ICON_PAD   = DrawingDims.iconHorzMargin;

	u32 SEL_OUTLINE  = DrawingDims.selOutline;
	u32 SEL_RADIUS   = DrawingDims.selRadius;
	u32 SEL_HORZ_OFF = DrawingDims.selHorzOff;
	u32 SEL_VERT_OFF = DrawingDims.selVertOff;

	// The rect carries the icon's magnified size
	i32  width = appRect.right - appRect.left;
	i32 height = appRect.bottom - appRect.top;
	(void)ICON_WIDTH;

	bool hasMouseover = MouseApp != null;
	bool hasMousedown = hasMouseover && MouseDown;
	bool isSelected = SelectedApp == app && app;
	bool isMouseover = MouseApp == app && app;
	bool isMousedown = hasMousedown && isMouseover;

	// Select background brush for RoundRect (used to draw selection rectangle background)
	HBRUSH backgroundBrush;
	if ((isSelected && !hasMouseover) || isMouseover) {
		backgroundBrush = SelectionBg;
	} else {
		backgroundBrush = DrawingBg;
	}
	HBRUSH oldBrush = (HBRUSH)SelectObject(DrawingContext, backgroundBrush);

	// Select foreground pen for RoundRect (used to draw selection rectangle)
	HPEN foregroundPen;
	if ((isSelected && !hasMousedown) || isMousedown) {
		foregroundPen = SelectionOutline;
	} else if (isMouseover) {
		foregroundPen = MouseOutline;
	} else {
		foregroundPen = NoneOutline;
	}
	HPEN oldPen = (HPEN)SelectObject(DrawingContext, foregroundPen);

	RECT selRect = {appRect.left - SEL_VERT_OFF, appRect.top - SEL_HORZ_OFF, appRect.right + SEL_VERT_OFF, appRect.bottom + SEL_HORZ_OFF};
	// Several windows: a purple glow around the icon (on the glass, under the icon)
	// The Claude Telegram bot window turns the glow blue (a halo on the Claude icon)
	bool bot = false;
	for (int j = 0; j < app->windowsCount; j++) {
		if (IsClaudeBotWindow(app->windows[j])) { bot = true; break; }
	}
	bool claude = bot || IsClaudeAppPath(app->path.text); // Claude always has a blue halo, a bit stronger than the purple one
	bool steamGame = !app->groupCount && IsSteamGamePath(app->path.text); // Dark blue halo on Steam games
	bool openCode = !app->groupCount && IsOpenCodePath(app->path.text); // Red halo on OpenCode
	bool glow = GlassBack != null && !app->groupCount && (app->windowsCount > 1 || claude || openCode || steamGame);
	COLORREF glowColor = claude ? BotGlowColor : openCode ? OpenCodeGlowColor : steamGame ? SteamGlowColor : MultiGlowColor;
	f32 glowBoost = claude || openCode ? 1.4f : steamGame ? 1.5f : 1.0f;
	claude = claude || openCode || steamGame; // Same full-strength halo
	f32 s = DrawingDims.drawScale;
	RECT glowRect = {appRect.left + (i32)(s * 2), appRect.top + (i32)(s * 2), appRect.right - (i32)(s * 2), appRect.bottom - (i32)(s * 2)};
	if (isSelected || isMouseover) {
		// Draw selection rectangle (darker glass with the outline pen) and icon
		bool glass = GlassBack != null && backgroundBrush == SelectionBg;
		if (glass) {
			GlassDarken(selRect, SEL_RADIUS, 0.45f);
			SelectObject(DrawingContext, GetStockObject(NULL_BRUSH));
		}
		if (glow) GlassGlow(glowRect, (i32)(width * 0.22f), (i32)(s * 9 * glowBoost), glowColor, claude ? 1.0f : 0.85f);
		RoundRect(DrawingContext, selRect.left, selRect.top, selRect.right, selRect.bottom, SEL_RADIUS, SEL_RADIUS);
		DrawAppIcon(app, appRect, glass ? null : backgroundBrush);
	} else {
		// Draw icon straight onto the background (the glass shows around its edges)
		if (glow) GlassGlow(glowRect, (i32)(width * 0.22f), (i32)(s * 8 * glowBoost), glowColor, claude ? 1.0f : 0.7f);
		if (app->groupCount && GlassBack) { // A faint shared pane makes the group's icons read as one
			i32 pad = (i32)(height * 0.1f);
			RECT pane = {appRect.left - pad, appRect.top - pad, appRect.right + pad, appRect.bottom + pad};
			GlassDarken(pane, (i32)(height * 0.3f), 0.22f);
		}
		DrawAppIcon(app, appRect, GlassBack ? null : backgroundBrush);
	}

	if ((isSelected && !hasMouseover) || isMouseover) {
		// Add window count to app name
		string title = {0};
		// The console grouped under Claude (Telegram bot) or OpenCode (Qwen) shows as "T", not as a window (Doruk, 2026-12-10)
		u32 bots = 0;
		for (int w = 0; w < app->windowsCount; w++) bots += IsCompanionWindow(app->path.text, app->windows[w]);
		u32 others = app->windowsCount - bots;
		if (bots && !app->groupCount && others <= 1) {
			title.length = swprintf(title.text, countof(title.text), L"%ls (T)", app->title.text);
		} else if (bots && !app->groupCount) {
			title.length = swprintf(title.text, countof(title.text), L"%ls (%u + T)", app->title.text, others);
		} else if (app->windowsCount > 1 && !app->groupCount) {
			title.length = swprintf(title.text, countof(title.text), L"%ls (%u)", app->title.text, app->windowsCount);
		} else {
			title.length = swprintf(title.text, countof(title.text), L"%ls", app->title.text);
		}
		if (title.length <= 0) {
			title.length = -1;
		}

		// Draw app name
		u16 *titleText = title.text;
		RECT titleRect = {0}; // DrawTextW uses a destination rect for drawing

		// Measure text width
		DrawTextW(DrawingContext, titleText, -1, &titleRect, DT_CALCRECT | DT_SINGLELINE | DT_CENTER | DT_BOTTOM);
		i32 titleWidth = (titleRect.right - titleRect.left) + 2; // Hmm, measured size seems a teensy bit too small, so +2

		titleRect.left = appRect.left;
		titleRect.right = appRect.right;
		titleRect.bottom = windowRect.bottom;

		i32 widthDiff = titleWidth - (titleRect.right - titleRect.left);
		if (widthDiff > 0) {
			// titleRect is too small for text, grow the rect
			titleRect.left  -= (i32)ceil(widthDiff / 2.0);
			titleRect.right += (i32)floor(widthDiff / 2.0);
		}

		titleRect.bottom -= ICON_PAD; // *** this lifts the app text up a little ***

		// If the app name, when centered, extends past window bounds, adjust label position to be inside window bounds
		if (titleRect.right > windowRect.right) {
			titleRect.left -= (titleRect.right - windowRect.right) + ICON_PAD;
			titleRect.right = windowRect.right - ICON_PAD;
		}
		if (titleRect.left < 0) {
			titleRect.right += ICON_PAD + abs(titleRect.left);
			titleRect.left   = ICON_PAD + 0;
		}

		///* dbg */ FillRect(DrawingContext, &titleRect, CreateSolidBrush(RGB(255, 0, 0))); // Check the size of the text box
		DrawTextW(DrawingContext, titleText, -1, &titleRect, DT_SINGLELINE | DT_CENTER | DT_BOTTOM);
	}
}

//================
// Dock magnification
//================

static f32 DockEase(f32 t) // Ease-out cubic: quick start, soft landing
{
	if (t <= 0) return 0;
	if (t >= 1) return 1;
	f32 u = 1 - t;
	return 1 - u * u * u;
}

static f32 DockScale(int i) // Magnification of app 'i' for the current focus
{
	f32 d = fabsf((f32)i - DockFocus);
	if (d >= DockRange) return 1;
	f32 falloff = (cosf(3.14159265f * d / DockRange) + 1) / 2; // 1 at the focus, 0 at DockRange
	return 1 + (DockMaxScale - 1) * falloff * DockMag;
}

// Lays out every icon for the current focus into 'DockRects': icons sit on a
// shared baseline and grow upward, and the row stays centered as it widens
static void DockLayout(void)
{
	u32 ICON_WIDTH = DrawingDims.iconSize;
	u32 ICON_PAD   = DrawingDims.iconHorzMargin;
	u32 VERT_PAD   = DrawingDims.switcherVertMargin;
	i32 windowWidth = DrawingDims.drawRect.right - DrawingDims.drawRect.left;

	// A closed app's slot narrows to nothing while its icon pops
	f32 gap = 0, popSize = 0;
	if (PopIndex >= 0) {
		f32 t = (timeGetTime() - PopStart) / (f32)POP_MS;
		t = t < 0 ? 0 : t > 1 ? 1 : t;
		// Swell to 118% in the first 30%, then shrink away, faster towards the end
		f32 grow = t < 0.3f ? 1 + 0.18f * DockEase(t / 0.3f) : 1.18f * (1 - ((t - 0.3f) / 0.7f) * ((t - 0.3f) / 0.7f));
		popSize = ICON_WIDTH * PopScale * grow;
		// The gap follows the icon (never wider than its slot), so neighbours close in without covering it
		gap = (ICON_PAD + ICON_WIDTH * PopScale * PopUnits + ICON_PAD) * (grow < 1 ? grow : 1);
	}

	f32 rowWidth = gap;
	for (int i = 0; i < AppsCount; i++) {
		rowWidth += ICON_PAD + ICON_WIDTH * DockScale(i) * AppUnits(&Apps[i]) + ICON_PAD;
	}

	i32 baseline = VERT_PAD + (i32)(ICON_WIDTH * DockMaxScale);
	f32 x = (windowWidth - rowWidth) / 2;
	for (int i = 0; i <= AppsCount && i < countof(DockRects); i++) {
		if (i == PopIndex) {
			// The popping icon stays centered in its gap, on the same baseline
			f32 center = x + gap / 2;
			PopRect.left   = (i32)(center - popSize * PopUnits / 2 + 0.5f);
			PopRect.right  = PopRect.left + (i32)(popSize * PopUnits + 0.5f);
			PopRect.bottom = baseline - (i32)((ICON_WIDTH * PopScale - popSize) / 2);
			PopRect.top    = PopRect.bottom - (i32)(popSize + 0.5f);
			x += gap;
		}
		if (i == AppsCount) break;
		i32 size = (i32)(ICON_WIDTH * DockScale(i) + 0.5f);
		i32 span = (i32)(size * AppUnits(&Apps[i]) + 0.5f); // A snap group is several icons wide
		DockRects[i].left   = (i32)(x + ICON_PAD + 0.5f);
		DockRects[i].right  = DockRects[i].left + span;
		DockRects[i].bottom = baseline;
		DockRects[i].top    = baseline - size;
		x += ICON_PAD + span + ICON_PAD;
	}
}

static void DockStopTimer(void)
{
	if (DockAnimating) {
		KillTimer(Switcher, DOCK_TIMER_ID);
		timeEndPeriod(1);
		DockAnimating = false;
	}
}

static void DockStartTimer(void)
{
	if (!DockAnimating) {
		timeBeginPeriod(1); // Smooth frames while animating only
		SetTimer(Switcher, DOCK_TIMER_ID, DOCK_FRAME_MS, null);
		DockAnimating = true;
	}
}

// The switcher is opening: start from the app in front (index 0), glide to
// the selection and let the magnification grow in
static void DockOpen(void)
{
	i32 target = SelectedApp ? (i32)(SelectedApp - Apps) : 0;
	DockFocus = DockFrom = 0;
	DockTo = (f32)target;
	DockMag = 0;
	DockMoveStart = DockPopStart = timeGetTime();
	DockStartTimer();
}

// Called on every redraw: a new selection glides the focus from wherever it
// is now (mid-glide included) to the new app
static void DockFollowSelection(void)
{
	if (!SelectedApp) return;
	f32 target = (f32)(SelectedApp - Apps);
	if (target != DockTo) {
		DockFrom = DockFocus;
		DockTo = target;
		DockMoveStart = timeGetTime();
		DockStartTimer();
	}
}

static void PopEnd(void)
{
	if (PopIcon) DestroyIcon(PopIcon);
	PopIcon = null;
	for (int k = 0; k < 3; k++) { if (PopExtra[k]) DestroyIcon(PopExtra[k]); PopExtra[k] = null; }
	PopCount = 1;
	PopUnits = 1;
	PopIndex = -1;
}

// 'icon' is a copy the pop now owns; 'index' is where the app was in 'Apps'
static void PopBegin(handle icon, int index, f32 scale)
{
	PopEnd(); // A pop still running just finishes early
	PopIcon = icon;
	PopIndex = index;
	PopScale = scale;
	PopStart = timeGetTime();
	DockStartTimer();
}

// ========================================
// Slide: when switching apps, a snapshot of the window being left slides off
// to the left and fades out, uncovering the newly activated window
// ========================================

static f32 SlideEase(f32 t) // Ease-out cubic: moves at once, settles softly
{
	if (t >= 1) return 1;
	return 1 - powf(1 - t, 3);
}

// Frames run on their own thread, paced by DwmFlush (one frame per display
// refresh) instead of WM_TIMER, which only fires about every 16 ms
static DWORD WINAPI SlideThreadProcedure(LPVOID param)
{
	u32 generation = (u32)(uintptr_t)param;
	i32 w = SlideRect.right - SlideRect.left;
	while (!SlideCancel) {
		f32 t = (timeGetTime() - SlideStart) / (f32)SLIDE_MS;
		if (t >= 1) break;
		i32 left = SlideRect.left - (i32)(w * SlideEase(t));
		f32 fade = (1 - t) / 0.6f; // Fully opaque for the first 40%, then fades out
		BLENDFUNCTION blend = {AC_SRC_OVER, 0, (BYTE)(255 * (fade > 1 ? 1 : fade)), 0};
		// Clip at the monitor's left edge, so the snapshot never slides onto the screen next to it
		i32 cut = SlideMonitor.left - left;
		if (cut < 0) cut = 0;
		if (cut >= w) break;
		POINT pos = {left + cut, SlideRect.top}, src = {cut, 0};
		SIZE size = {w - cut, SlideRect.bottom - SlideRect.top};
		UpdateLayeredWindow(SlideOverlay, null, &pos, &size, SlideContext, &src, 0, &blend, ULW_ALPHA);
		DwmFlush();
	}
	PostMessageW(Switcher, WM_SLIDE_DONE, generation, 0);
	return 0;
}

static void SlideStopThread(void)
{
	if (SlideAnimating) {
		InterlockedExchange(&SlideCancel, 1);
		WaitForSingleObject(SlideThread, 100);
		CloseHandle(SlideThread);
		SlideThread = null;
		timeEndPeriod(1);
		SlideAnimating = false;
	}
}

// Ends a running slide and forgets the snapshot
static void SlideDiscard(void)
{
	SlideStopThread();
	if (SlideOverlay) ShowWindow(SlideOverlay, SW_HIDE);
	if (SlideBitmap) {
		SelectObject(SlideContext, SlideOldBitmap);
		DeleteObject(SlideBitmap);
		DeleteDC(SlideContext);
		SlideBitmap = null;
		SlideContext = null;
	}
	SlideFromWindow = null;
}

// Snapshot the on-screen area of the foreground window, before the switcher covers it
static void SlideCapture(handle hwnd)
{
	SlideDiscard();
	if (!hwnd || IsIconic(hwnd)) return;

	RECT r;
	if (DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r) != S_OK) {
		GetWindowRect(hwnd, &r);
	}
	MONITORINFO mi = {.cbSize = sizeof mi};
	HMONITOR monitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
	GetMonitorInfoW(monitor, &mi);
	if (!IntersectRect(&r, &r, &mi.rcMonitor)) return;
	SlideMonitor = mi.rcMonitor;
	SlideMonitorHandle = monitor;

	i32 w = r.right - r.left, h = r.bottom - r.top;
	HDC screen = GetDC(null);
	SlideContext = CreateCompatibleDC(screen);
	SlideBitmap = CreateCompatibleBitmap(screen, w, h);
	SlideOldBitmap = SelectObject(SlideContext, SlideBitmap);
	BitBlt(SlideContext, 0, 0, w, h, screen, r.left, r.top, SRCCOPY);
	ReleaseDC(null, screen);

	SlideFromWindow = hwnd;
	SlideRect = r;
}

// Called just before 'target' is activated: put the snapshot on screen where
// the old window is, then let the timer slide it away
// Picking Claude goes to the Claude app's own window, never the Telegram bot console grouped
// under it (same for OpenCode and the Qwen server); Alt+T (KeepSelectedWindow) and Alt+` (which walks windows) are the ways to the bot
static bool KeepSelectedWindow;
static void CompanionRedirect(void)
{
	if (KeepSelectedWindow || !SelectedApp || SelectedApp->groupCount || !SelectedWindow || !IsCompanionWindow(SelectedApp->path.text, *SelectedWindow)) return;
	for (int j = 0; j < SelectedApp->windowsCount; j++) {
		if (!IsCompanionWindow(SelectedApp->path.text, SelectedApp->windows[j])) { SelectedWindow = &SelectedApp->windows[j]; return; }
	}
}

static void SlideBegin(handle target)
{
	if (SelectedWindow && target == *SelectedWindow) { CompanionRedirect(); target = *SelectedWindow; }
	if (!SlideBitmap || SlideAnimating) return;
	if (GetAppHost(target) == SlideFromWindow || target == SlideFromWindow) {
		SlideDiscard(); // Same window, nothing to uncover
		return;
	}
	// Only slide on the screen where the new window opens: if it opens on another monitor, the old
	// window isn't being covered, so there is nothing to uncover (Doruk, 2026-11-24)
	handle host = GetAppHost(target);
	HMONITOR targetMonitor;
	if (IsIconic(host)) {
		WINDOWPLACEMENT wp = {.length = sizeof wp};
		GetWindowPlacement(host, &wp);
		targetMonitor = MonitorFromRect(&wp.rcNormalPosition, MONITOR_DEFAULTTONEAREST);
	} else {
		targetMonitor = MonitorFromWindow(host, MONITOR_DEFAULTTONEAREST);
	}
	if (targetMonitor != SlideMonitorHandle) {
		SlideDiscard();
		return;
	}

	i32 w = SlideRect.right - SlideRect.left, h = SlideRect.bottom - SlideRect.top;
	POINT pos = {SlideRect.left, SlideRect.top}, zero = {0, 0};
	SIZE size = {w, h};
	BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, 0};
	SetWindowPos(SlideOverlay, HWND_TOPMOST, pos.x, pos.y, w, h, SWP_NOACTIVATE);
	UpdateLayeredWindow(SlideOverlay, null, &pos, &size, SlideContext, &zero, 0, &blend, ULW_ALPHA);
	ShowWindow(SlideOverlay, SW_SHOWNOACTIVATE);

	SlideStart = timeGetTime();
	timeBeginPeriod(1);
	SlideCancel = 0;
	SlideGeneration++;
	SlideThread = CreateThread(null, 0, SlideThreadProcedure, (LPVOID)(uintptr_t)SlideGeneration, 0, null);
	SlideAnimating = SlideThread != null;
	if (!SlideAnimating) {
		timeEndPeriod(1);
		SlideDiscard();
	}
}

// The slide thread finished; ignore reports from slides that were already cancelled
static i64 OnSlideDone(u32 generation)
{
	if (SlideAnimating && generation == SlideGeneration) {
		SlideDiscard();
	}
	return 0;
}

static void RedrawSwitcher(void);
static void ShowSelectedWindow(void);
static void HideSwitcher(void);

// ========================================
// Window previews: resting on an app with several windows (Tab or mouse) for a
// moment zooms a glass panel of live window previews out of its icon, above
// the switcher. Tab walks through those windows before moving on to the next
// app; Up enters the panel at once, Left/Right move in it, Down goes back to
// the icon. Hovering a preview selects it, clicking switches to it.
// ========================================

#define PREVIEW_TIMER_ID 2
#define PREVIEW_FRAME_MS 8
#define PREVIEW_DELAY_MS 450         // Rest on an app this long before its windows show
#define PREVIEW_OPEN_MS  260
#define PREVIEW_CLOSE_MS 170
#define PREVIEW_HOVER_MS 130
#define PREVIEW_MAX      12
static struct app *PreviewApp;        // App whose windows the panel shows; null while hidden
static iz          PreviewCount;
static handle      PreviewWindows[PREVIEW_MAX];
static bool        PreviewIconic[PREVIEW_MAX];   // Minimized: DWM has no picture, the app icon stands in
static HTHUMBNAIL  PreviewThumbs[PREVIEW_MAX];
static RECT        PreviewThumbRects[PREVIEW_MAX];// Picture area of each window, panel coordinates at full size
static RECT        PreviewCells[PREVIEW_MAX];     // Whole cell (picture and title), for highlight and hit-testing
static f32         PreviewHot[PREVIEW_MAX];       // 0..1 highlight animation of each cell
static int         PreviewSel = -1;   // Highlighted window, -1 for none (the app icon itself)
static f32         PreviewP;          // 0 hidden .. 1 fully open
static int         PreviewDir;        // +1 opening, -1 closing, 0 at rest
static bool        PreviewDirty;      // Needs a new frame even at rest
static u32         PreviewLast;       // timeGetTime() of the last tick
static u32         PreviewHiddenAt;
static RECT        PreviewFinal;      // On-screen rectangle when fully open
static f32         PreviewCurScale = 1;// Current size relative to full, for hit-testing
static bool        PreviewMouseInside;
static bool        PreviewTicking;
static bool        LastInputMouse;    // Was the mouse (not the keyboard) used last? Then the hovered app wins
static struct app *WantApp;           // App the panel should show, and since when
static u32         WantSince;
static bool        WantFromMouse;
static bool        WantEnterFirst;    // Up was pressed: highlight the first window once open
static HDC         PreviewDC;         // Full-size frame (glass, highlights, titles), stretched while zooming
static HBITMAP     PreviewBitmap;
static HGDIOBJ     PreviewOldBitmap;
static u32        *PreviewPixels;
static u32        *PreviewGlass;
static i32         PreviewW, PreviewH;
static HFONT       PreviewFont;
static f32         PreviewFontScale;

static f32 PreviewEase(f32 t) // Ease-out quart: a quick zoom that settles softly, like a macOS window opening
{
	if (t <= 0) return 0;
	if (t >= 1) return 1;
	f32 u = 1 - t;
	return 1 - u * u * u * u;
}

static void PreviewHideNow(void)
{
	for (iz i = 0; i < PreviewCount; i++) {
		if (PreviewThumbs[i]) DwmUnregisterThumbnail(PreviewThumbs[i]);
		PreviewThumbs[i] = 0;
	}
	if (PreviewApp) PreviewHiddenAt = timeGetTime();
	PreviewCount = 0;
	PreviewApp = null;
	PreviewSel = -1;
	PreviewP = 0;
	PreviewDir = 0;
	PreviewMouseInside = false;
	if (Preview) ShowWindow(Preview, SW_HIDE);
}

// The app list is about to change (Alt-Q, Alt-W...): forget the panel and what it wanted
static void PreviewReset(void)
{
	PreviewHideNow();
	WantApp = null;
	WantEnterFirst = false;
}

// Center of the app's icon on screen, where the panel grows from and shrinks into
static POINT PreviewOrigin(void)
{
	POINT p = {(PreviewFinal.left + PreviewFinal.right) / 2, PreviewFinal.bottom};
	if (PreviewApp && PreviewApp >= Apps && PreviewApp < Apps + AppsCount) {
		RECT r = DockRects[PreviewApp - Apps];
		p.x = DrawingDims.drawRect.left + (r.left + r.right) / 2;
		p.y = DrawingDims.drawRect.top + (r.top + r.bottom) / 2;
	}
	return p;
}

static bool PreviewOpen(struct app *app)
{
	f32 s = DrawingDims.drawScale;
	PreviewHideNow();
	PreviewCount = app->windowsCount < PREVIEW_MAX ? app->windowsCount : PREVIEW_MAX;
	PreviewApp = app;

	// Live pictures of the windows, and their sizes for the layout
	f32 aspect[PREVIEW_MAX];
	for (iz i = 0; i < PreviewCount; i++) {
		handle hwnd = app->windows[i];
		PreviewWindows[i] = hwnd;
		PreviewIconic[i] = IsIconic(GetAppHost(hwnd));
		PreviewThumbs[i] = 0;
		aspect[i] = 16 / 10.0f;
		if (!PreviewIconic[i] && DwmRegisterThumbnail(Preview, GetAppHost(hwnd), &PreviewThumbs[i]) == S_OK) {
			SIZE size = {0};
			if (DwmQueryThumbnailSourceSize(PreviewThumbs[i], &size) == S_OK && size.cx > 0 && size.cy > 0) {
				aspect[i] = (f32)size.cx / size.cy;
				aspect[i] = aspect[i] < 0.5f ? 0.5f : aspect[i] > 3 ? 3 : aspect[i];
			}
		} else {
			PreviewThumbs[i] = 0;
		}
	}

	// Layout: one row of cells, shrunk as a whole if it doesn't fit the monitor
	MONITORINFO mi = {.cbSize = sizeof mi};
	GetMonitorInfoW(MonitorFromRect(&DrawingDims.drawRect, MONITOR_DEFAULTTONEAREST), &mi);
	i32 availW = (mi.rcWork.right - mi.rcWork.left) - (i32)(s * 48);
	f32 k = 1;
	i32 pad, gap, inner, titleH, thumbH, w, h;
	for (int attempt = 0; attempt < 2; attempt++) {
		pad = s * 14 * k; gap = s * 10 * k; inner = s * 8 * k; titleH = s * 22;
		thumbH = s * 128 * k;
		i32 thumbMaxW = s * 228 * k, minW = s * 96 * k;
		i32 x = pad;
		for (iz i = 0; i < PreviewCount; i++) {
			i32 tw = thumbH * aspect[i], th = thumbH;
			if (tw > thumbMaxW) { tw = thumbMaxW; th = thumbMaxW / aspect[i]; }
			i32 cw = tw > minW ? tw : minW;
			PreviewCells[i] = (RECT){x, pad, x + cw + 2 * inner, pad + inner + thumbH + titleH};
			i32 tx = x + inner + (cw - tw) / 2, ty = pad + inner + (thumbH - th) / 2;
			PreviewThumbRects[i] = (RECT){tx, ty, tx + tw, ty + th};
			x += cw + 2 * inner + gap;
		}
		w = x - gap + pad;
		h = pad + inner + thumbH + titleH + pad;
		if (w <= availW) break;
		k *= (f32)availW / w;
	}

	// Centered over the icon, just above the switcher, inside the monitor
	POINT origin = PreviewOrigin();
	i32 left = origin.x - w / 2;
	if (left + w > mi.rcWork.right - (i32)(s * 24)) left = mi.rcWork.right - (i32)(s * 24) - w;
	if (left < mi.rcWork.left + (i32)(s * 24)) left = mi.rcWork.left + (i32)(s * 24);
	i32 bottom = DrawingDims.drawRect.top - (i32)(s * 14);
	if (bottom - h < mi.rcWork.top) bottom = mi.rcWork.top + h;
	PreviewFinal = (RECT){left, bottom - h, left + w, bottom};

	// Full-size frame buffer and the glass behind the panel's spot (the panel is hidden, so not in the capture)
	if (PreviewW != w || PreviewH != h || !PreviewBitmap) {
		if (!PreviewDC) PreviewDC = CreateCompatibleDC(null);
		if (PreviewBitmap) { SelectObject(PreviewDC, PreviewOldBitmap); DeleteObject(PreviewBitmap); }
		free(PreviewGlass);
		BITMAPINFO bmi = {0};
		bmi.bmiHeader.biSize = sizeof bmi.bmiHeader; bmi.bmiHeader.biWidth = w; bmi.bmiHeader.biHeight = -h;
		bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32; bmi.bmiHeader.biCompression = BI_RGB;
		PreviewBitmap = CreateDIBSection(PreviewDC, &bmi, DIB_RGB_COLORS, (void **)&PreviewPixels, null, 0);
		PreviewOldBitmap = SelectObject(PreviewDC, PreviewBitmap);
		PreviewGlass = malloc((iz)w * h * 4);
		PreviewW = PreviewBitmap ? w : 0;
		PreviewH = PreviewBitmap ? h : 0;
	}
	if (!PreviewBitmap || !PreviewGlass) { PreviewHideNow(); return false; }
	if (timeGetTime() - PreviewHiddenAt < 50) DwmFlush(); // Let a panel that was just hidden leave the screen first
	if (!GlassMake(PreviewGlass, PreviewFinal, s)) {
		for (iz i = 0; i < (iz)w * h; i++) PreviewGlass[i] = 0x202020;
	}

	if (PreviewFont && PreviewFontScale != s) { DeleteObject(PreviewFont); PreviewFont = null; }
	if (!PreviewFont) {
		PreviewFont = CreateFontW(-(i32)(s * Config.fontSize + 0.5f), 0, 0, 0, FW_SEMIBOLD, false, false, false,
		                          DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS,
		                          L"Segoe UI Variable Text");
		PreviewFontScale = s;
	}

	for (iz i = 0; i < PREVIEW_MAX; i++) PreviewHot[i] = 0;
	PreviewSel = -1;
	PreviewP = 0;
	PreviewDir = 1;
	PreviewDirty = true;
	Log(L"previews for %s (%i windows)\n", app->title.text, (int)PreviewCount);
	return true;
}

// Draws the full-size frame: glass, the highlighted cell's darker pane and outline, titles, icons of minimized windows
static void PreviewRender(void)
{
	f32 s = DrawingDims.drawScale;
	GdiFlush();
	memcpy(PreviewPixels, PreviewGlass, (iz)PreviewW * PreviewH * 4);
	i32 radius = s * 12;
	for (iz i = 0; i < PreviewCount; i++) {
		if (PreviewHot[i] > 0.01f) {
			GlassDarkenOn(PreviewPixels, PreviewW, PreviewH, PreviewCells[i], radius, 0.42f * PreviewHot[i]);
		}
	}
	SetBkMode(PreviewDC, TRANSPARENT);
	SetTextColor(PreviewDC, RGB(240, 240, 240));
	HGDIOBJ oldFont = SelectObject(PreviewDC, PreviewFont ? PreviewFont : GetStockObject(DEFAULT_GUI_FONT));
	COLORREF accent = GetAccentColor() & 0x00FFFFFF;
	for (iz i = 0; i < PreviewCount; i++) {
		RECT cell = PreviewCells[i], thumb = PreviewThumbRects[i];
		f32 hot = PreviewHot[i];
		if (hot > 0.01f) {
			// Outline fades in with the highlight, from the dark glass to the accent colour
			COLORREF c = RGB(28 + (GetRValue(accent) - 28) * hot, 28 + (GetGValue(accent) - 28) * hot, 28 + (GetBValue(accent) - 28) * hot);
			HPEN pen = CreatePen(PS_SOLID, (i32)(s * 2.5f + 0.5f), c);
			HGDIOBJ oldPen = SelectObject(PreviewDC, pen);
			HGDIOBJ oldBrush = SelectObject(PreviewDC, GetStockObject(NULL_BRUSH));
			RoundRect(PreviewDC, cell.left, cell.top, cell.right, cell.bottom, radius, radius);
			SelectObject(PreviewDC, oldBrush);
			SelectObject(PreviewDC, oldPen);
			DeleteObject(pen);
		}
		if (PreviewIconic[i] || !PreviewThumbs[i]) {
			// No live picture: a dim pane with the app icon in it
			GlassDarkenOn(PreviewPixels, PreviewW, PreviewH, thumb, (i32)(s * 8), 0.25f);
			i32 size = (thumb.bottom - thumb.top) / 2;
			i32 max = s * 48; if (size > max) size = max;
			DrawIconEx(PreviewDC, (thumb.left + thumb.right - size) / 2, (thumb.top + thumb.bottom - size) / 2, PreviewApp->icon, size, size, 0, null, DI_NORMAL);
		}
		string title = GetWindowTitle(PreviewWindows[i]);
		if (title.length <= 0) title = GetWindowTitle(GetAppHost(PreviewWindows[i]));
		if (title.length <= 0) title = PreviewApp->title;
		RECT textRect = {cell.left + (i32)(s * 6), cell.bottom - (i32)(s * 22), cell.right - (i32)(s * 6), cell.bottom - (i32)(s * 2)};
		DrawTextW(PreviewDC, title.text, -1, &textRect, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
	}
	SelectObject(PreviewDC, oldFont);
	GdiFlush();
}

// Puts the current frame on screen: the panel's rectangle zooms between the icon and its full size
static void PreviewPresent(void)
{
	f32 e = PreviewEase(PreviewP);
	POINT origin = PreviewOrigin();
	f32 startScale = DrawingDims.iconSize / (f32)(PreviewH > 0 ? PreviewH : 1);
	if (startScale < 0.12f) startScale = 0.12f;
	if (startScale > 0.6f) startScale = 0.6f;
	f32 scale = startScale + (1 - startScale) * e;
	f32 cx = origin.x + ((PreviewFinal.left + PreviewFinal.right) / 2.0f - origin.x) * e;
	f32 cy = origin.y + ((PreviewFinal.top + PreviewFinal.bottom) / 2.0f - origin.y) * e;
	i32 w = (i32)(PreviewW * scale + 0.5f), h = (i32)(PreviewH * scale + 0.5f);
	if (w < 2) w = 2;
	if (h < 2) h = 2;
	i32 x = (i32)(cx - w / 2.0f), y = (i32)(cy - h / 2.0f);
	PreviewCurScale = (f32)w / PreviewW;

	bool shown = IsWindowVisible(Preview);
	SetWindowPos(Preview, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_NOREDRAW | SWP_NOCOPYBITS | (shown ? 0 : SWP_SHOWWINDOW));
	HDC dc = GetDC(Preview);
	if (w == PreviewW && h == PreviewH) {
		BitBlt(dc, 0, 0, w, h, PreviewDC, 0, 0, SRCCOPY);
	} else {
		SetStretchBltMode(dc, HALFTONE);
		SetBrushOrgEx(dc, 0, 0, null);
		StretchBlt(dc, 0, 0, w, h, PreviewDC, 0, 0, PreviewW, PreviewH, SRCCOPY);
	}
	ReleaseDC(Preview, dc);
	ValidateRect(Preview, null);

	// The live pictures follow the zoom; the highlighted one grows a little; they fade in as the panel opens
	f32 fade = (e - 0.15f) / 0.55f;
	fade = fade < 0 ? 0 : fade > 1 ? 1 : fade;
	for (iz i = 0; i < PreviewCount; i++) {
		if (!PreviewThumbs[i]) continue;
		RECT t = PreviewThumbRects[i];
		f32 grow = 1 + 0.05f * PreviewHot[i];
		f32 tcx = (t.left + t.right) / 2.0f, tcy = (t.top + t.bottom) / 2.0f;
		f32 hw = (t.right - t.left) * grow / 2, hh = (t.bottom - t.top) * grow / 2;
		DWM_THUMBNAIL_PROPERTIES props = {0};
		props.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_OPACITY | DWM_TNP_VISIBLE | DWM_TNP_SOURCECLIENTAREAONLY;
		props.rcDestination = (RECT){(LONG)((tcx - hw) * scale), (LONG)((tcy - hh) * scale), (LONG)((tcx + hw) * scale), (LONG)((tcy + hh) * scale)};
		props.opacity = (BYTE)(255 * fade);
		props.fVisible = fade > 0;
		props.fSourceClientAreaOnly = false;
		DwmUpdateThumbnailProperties(PreviewThumbs[i], &props);
	}
}

static struct app *PreviewWanted(void)
{
	if (PreviewMouseInside && PreviewApp) return PreviewApp;
	if (LastInputMouse && MouseApp) return MouseApp;
	return SelectedApp;
}

static void PreviewTick(void)
{
	u32 now = timeGetTime();
	u32 dt = now - PreviewLast;
	PreviewLast = now;
	if (dt > 50) dt = 50;

	struct app *want = PreviewWanted();
	if (want != WantApp) {
		WantApp = want;
		WantSince = now;
		WantFromMouse = LastInputMouse;
		WantEnterFirst = false;
	}
	bool settled = now - WantSince >= PREVIEW_DELAY_MS;
	if (PreviewApp) {
		if (PreviewApp != WantApp) {
			// Leaving: at once from the keyboard; from the mouse only once it rests elsewhere (it may be on its way to the panel)
			if (PreviewDir >= 0 && (!WantFromMouse || settled)) PreviewDir = -1;
		} else if (PreviewDir < 0) {
			PreviewDir = 1; // Came back while it was closing: open again from where it is
		}
	} else if (WantApp && WantApp->windowsCount > 1 && !WantApp->groupCount && settled && Config.groupByApp && !HasCompanion(WantApp->path.text)) {
		PreviewOpen(WantApp);
	}
	if (!PreviewApp) return;

	if (WantEnterFirst && PreviewApp == SelectedApp && PreviewDir >= 0) {
		WantEnterFirst = false;
		PreviewSel = 0;
		SelectedWindow = &SelectedApp->windows[0];
		PreviewDirty = true;
	}

	bool moving = PreviewDir != 0;
	if (PreviewDir > 0) {
		PreviewP += dt / (f32)PREVIEW_OPEN_MS;
		if (PreviewP >= 1) { PreviewP = 1; PreviewDir = 0; }
	} else if (PreviewDir < 0) {
		PreviewP -= dt / (f32)PREVIEW_CLOSE_MS;
		if (PreviewP <= 0) { PreviewHideNow(); return; }
	}
	for (iz i = 0; i < PreviewCount; i++) {
		f32 target = i == PreviewSel ? 1 : 0;
		f32 step = dt / (f32)PREVIEW_HOVER_MS;
		if (PreviewHot[i] < target) { PreviewHot[i] += step; if (PreviewHot[i] > target) PreviewHot[i] = target; moving = true; }
		else if (PreviewHot[i] > target) { PreviewHot[i] -= step; if (PreviewHot[i] < target) PreviewHot[i] = target; moving = true; }
	}
	if (moving || PreviewDirty) {
		PreviewDirty = false;
		PreviewRender();
		PreviewPresent();
	}
}

static void PreviewStartTicking(void)
{
	if (!PreviewTicking) {
		timeBeginPeriod(1);
		SetTimer(Switcher, PREVIEW_TIMER_ID, PREVIEW_FRAME_MS, null);
		PreviewTicking = true;
		PreviewLast = timeGetTime();
		WantApp = null;
		LastInputMouse = false;
	}
}

static void PreviewStopTicking(void)
{
	PreviewReset();
	if (PreviewTicking) {
		KillTimer(Switcher, PREVIEW_TIMER_ID);
		timeEndPeriod(1);
		PreviewTicking = false;
	}
}

// Can the keyboard move through the panel's windows right now?
static bool PreviewNavigable(void)
{
	return PreviewApp && PreviewApp == SelectedApp && PreviewDir >= 0;
}

static void PreviewSetSel(int i)
{
	PreviewSel = i;
	SelectedWindow = &SelectedApp->windows[i < 0 ? 0 : i];
	PreviewDirty = true;
}

// Up on an app with several windows: show them without waiting, first one highlighted
static void PreviewOpenNow(void)
{
	WantApp = SelectedApp;
	WantSince = timeGetTime() - PREVIEW_DELAY_MS;
	WantFromMouse = false;
	WantEnterFirst = true;
}

static int PreviewHit(i32 x, i32 y)
{
	if (PreviewCurScale <= 0) return -1;
	POINT p = {(LONG)(x / PreviewCurScale), (LONG)(y / PreviewCurScale)};
	for (iz i = 0; i < PreviewCount; i++) {
		if (PtInRect(&PreviewCells[i], p)) return (int)i;
	}
	return -1;
}

static LRESULT CALLBACK PreviewWindowProcedure(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
	switch (message) {
		case WM_MOUSEACTIVATE:
			return MA_NOACTIVATE;
		case WM_ERASEBKGND:
			return 1;
		case WM_PAINT: {
			PAINTSTRUCT ps;
			if (BeginPaint(hwnd, &ps)) EndPaint(hwnd, &ps);
			if (PreviewApp) PreviewDirty = true; // Next tick redraws it
			return 0;
		}
		case WM_MOUSEMOVE: {
			TrackMouseEvent(&(TRACKMOUSEEVENT){.cbSize = sizeof(TRACKMOUSEEVENT), .dwFlags = TME_LEAVE, .hwndTrack = hwnd});
			if (!PreviewApp || PreviewDir < 0) return 0;
			PreviewMouseInside = true;
			LastInputMouse = true;
			int hit = PreviewHit((i16)LOWORD(lparam), (i16)HIWORD(lparam));
			if (hit >= 0 && (hit != PreviewSel || SelectedApp != PreviewApp)) {
				// Hovering a window selects it, so releasing Alt switches to it too
				SelectedApp = PreviewApp;
				PreviewSetSel(hit);
				RedrawSwitcher();
			}
			SetCursor(LoadCursorW(null, hit >= 0 ? IDC_HAND : IDC_ARROW));
			return 0;
		}
		case WM_MOUSELEAVE:
			PreviewMouseInside = false;
			return 0;
		case WM_LBUTTONUP: {
			if (!PreviewApp || !SelectedWindow) return 0;
			int hit = PreviewHit((i16)LOWORD(lparam), (i16)HIWORD(lparam));
			if (hit < 0) return 0;
			SelectedApp = PreviewApp;
			SelectedWindow = &SelectedApp->windows[hit];
			Log(L"select previewed window ");
			LogWindow(*SelectedWindow);
			SlideBegin(*SelectedWindow);
			ShowSelectedWindow();
			HideSwitcher();
			return 0;
		}
		default:
			return DefWindowProcW(hwnd, message, wparam, lparam);
	}
}

static i64 OnSwitcherTimer(void)
{
	u32 now = timeGetTime();
	f32 move = (now - DockMoveStart) / (f32)DOCK_MOVE_MS;
	f32 pop  = (now - DockPopStart)  / (f32)DOCK_POP_MS;
	DockFocus = DockFrom + (DockTo - DockFrom) * DockEase(move);
	DockMag   = DockEase(pop);
	if (PopIndex >= 0 && now - PopStart >= POP_MS) {
		PopEnd();
	}
	if (move >= 1 && pop >= 1 && PopIndex < 0) {
		DockFocus = DockTo;
		DockMag = 1;
		DockStopTimer();
	}
	RedrawSwitcher();
	return 0;
}

static void RedrawSwitcher(void)
{
	// TODO Use 'Config.style'

	COLORREF WIN_COLOR_BG = RGB(32, 32, 32); // dark mode?
	COLORREF TXT_COLOR    = RGB(235, 235, 235);
	COLORREF SEL_COLOR    = GetAccentColor() & 0x00FFFFFF; // RGB(76, 194, 255); // Sampled from Windows 11 Alt-Tab
	COLORREF SEL_COLOR_BG = RGB(11, 11, 11); // Sampled from Windows 11 Alt-Tab
	COLORREF MOUSE_COLOR  = RGB(40, 40, 40); // Sampled from Windows 11 Alt-Tab

	u32 ICON_WIDTH = DrawingDims.iconSize;
	u32 ICON_PAD   = DrawingDims.iconHorzMargin;
	u32 HORZ_PAD   = DrawingDims.switcherHorzMargin;
	u32 VERT_PAD   = DrawingDims.switcherVertMargin;

	u32 SEL_OUTLINE = DrawingDims.selOutline;

	// Init drawing brushes
	if (!DrawingBg) DrawingBg = CreateSolidBrush(WIN_COLOR_BG);
	if (!SelectionBg) SelectionBg = CreateSolidBrush(SEL_COLOR_BG);
	// Follow accent color changes made while cmdtab is running
	static COLORREF SelectionOutlineColor;
	if (SelectionOutline && SelectionOutlineColor != SEL_COLOR) {
		DeleteObject(SelectionOutline);
		SelectionOutline = null;
	}
	if (!SelectionOutline) SelectionOutline = CreatePen(PS_SOLID, SEL_OUTLINE, SEL_COLOR), SelectionOutlineColor = SEL_COLOR;
	if (!MouseOutline) MouseOutline = CreatePen(PS_SOLID, SEL_OUTLINE, MOUSE_COLOR);
	if (!NoneOutline) NoneOutline = CreatePen(PS_SOLID, SEL_OUTLINE, WIN_COLOR_BG);

	// Select text color & background for DrawTextW (used to draw title text)
	SetTextColor(DrawingContext, TXT_COLOR);
	SetBkMode(DrawingContext, TRANSPARENT);

	// Window rect
	RECT windowRect = {0};
	GetClientRect(Switcher, &windowRect);

	// Fill window background: the glass if it was captured at this size, else flat
	if (GlassBack && DrawingPixels && GlassBackW == windowRect.right && GlassBackH == windowRect.bottom) {
		GdiFlush();
		memcpy(DrawingPixels, GlassBack, (iz)GlassBackW * GlassBackH * 4);
	} else {
		FillRect(DrawingContext, &windowRect, DrawingBg);
	}

	// Select text font for DrawTextW (used to draw title text)
	// Windows 11 UI font, sized for the monitor's DPI (recreated when the scale changes)
	static HFONT TitleFont;
	static f32 TitleFontScale;
	if (TitleFont && TitleFontScale != DrawingDims.drawScale) {
		DeleteObject(TitleFont);
		TitleFont = null;
	}
	if (!TitleFont) {
		TitleFont = CreateFontW(-(i32)(DrawingDims.drawScale * Config.fontSize + 0.5f), 0, 0, 0, FW_SEMIBOLD, false, false, false,
		                        DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS,
		                        L"Segoe UI Variable Text");
		TitleFontScale = DrawingDims.drawScale;
	}
	HFONT oldFont = (HFONT)SelectObject(DrawingContext, TitleFont ? TitleFont : GetStockObject(DEFAULT_GUI_FONT));

	// This is how GDI handles memory?
	//DeleteObject(oldPen);
	//DeleteObject(oldBrush);
	//DeleteObject(oldFont);

	RECT selectedRect = {0};
	RECT mousedownRect = {0};

	DockFollowSelection();
	DockLayout();
	(void)ICON_WIDTH; (void)ICON_PAD; (void)HORZ_PAD; (void)VERT_PAD;

	// The popping icon goes under the others
	if (PopIndex >= 0 && PopIcon && PopRect.right > PopRect.left) {
		i32 popSize = PopRect.bottom - PopRect.top;
		for (int k = 0; k < PopCount; k++) { // A snap group pops as a whole, its icons side by side
			handle icon = k ? PopExtra[k - 1] : PopIcon;
			i32 x = PopRect.left + (i32)(k * popSize * (1 + GROUP_GAP) + 0.5f);
			if (icon) DrawIconEx(DrawingContext, x, PopRect.top, icon, popSize, popSize, 0, GlassBack ? null : DrawingBg, DI_NORMAL);
		}
	}

	for (int i = 0; i < AppsCount && i < countof(DockRects); i++) {
		struct app *app = &Apps[i];

		RECT appRect = DockRects[i];

		if (SelectedApp == app) {
			selectedRect = appRect;
		}
		if (MouseApp == app && MouseDown) {
			mousedownRect = appRect;
		}
		if (SelectedApp == app || (MouseApp == app && MouseDown)) {
			continue; // Draw these later
		}

		DrawApp(app, appRect, windowRect);
	}

	if (SelectedApp) {
		DrawApp(SelectedApp, selectedRect, windowRect);
	}
	if (MouseApp && MouseDown) {
		DrawApp(MouseApp, mousedownRect, windowRect);
	}

	// Invalidate window rectangle
	RedrawWindow(Switcher, null, null, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
}

static struct app *GetAppForPosition(i32 x, i32 y)
{
	// Iteration logic copy/pasted from RedrawSwitcher, so if something changes
	// there update this:

	u32 ICON_PAD   = DrawingDims.iconHorzMargin;

	// Same layout as the last redraw (the magnified one)
	for (int i = 0; i < AppsCount && i < countof(DockRects); i++) {
		struct app *app = &Apps[i];

		RECT appRect = DockRects[i];

		// This is specific to GetAppForPosition
		// Ignore padding for mouse selection, for uSaBiLiTy
		appRect.left  -= ICON_PAD;
		appRect.right += ICON_PAD;
		appRect.top    = 0;
		appRect.bottom = appRect.top + (DrawingDims.drawRect.bottom - DrawingDims.drawRect.top); // aka. switcherHeight;

		if (PtInRect(&appRect, (POINT){x, y})) {
			return app;
		}
	}

	return null;
}

static void ShowSwitcher(void)
{
	if (!IsWindowVisible(Switcher)) {
		DockOpen(); // Opening (not a later Tab): glide in from the app in front
		GlassCapture(); // While hidden, so the glass shows what's behind it
	}
	///*dbg*/i64 start = StartMeasuring();
	RedrawSwitcher();
	///*dbg*/Print(L"RedrawSwitcher %llims elapsed\n", FinishMeasuring(start));
	ReceiveLastInputEvent();
	ShowWindowX(Switcher);
	LockSetForegroundWindow(LSFW_LOCK);
	PreviewStartTicking(); // Watches for a rest on an app with several windows
}

static void SendModKeysUp(void)
{
	SendInput(2,
		(INPUT[]){
			(INPUT){.type = INPUT_KEYBOARD, .ki.wVk = Config.hotkeyForApps.mod, .ki.dwFlags = KEYEVENTF_KEYUP},
			(INPUT){.type = INPUT_KEYBOARD, .ki.wVk = Config.hotkeyForWindows.mod, .ki.dwFlags = KEYEVENTF_KEYUP},
		},
		sizeof(INPUT));
}

static void ShowSelectedWindow(void)
{
	///*dbg*/i64 start = StartMeasuring();
	RedrawSwitcher();
	///*dbg*/Print(L"RedrawSwitcher %llims elapsed\n", FinishMeasuring(start));
	ReceiveLastInputEvent();
	CompanionRedirect();
	if (SelectedApp && SelectedApp->groupCount && !KeepSelectedWindow) {
		// Snap group: bring the other snapped windows up first, then the chosen one on top
		for (iz k = SelectedApp->windowsCount - 1; k >= 0; k--) {
			handle w = SelectedApp->windows[k];
			if (w == *SelectedWindow) continue;
			if (IsIconic(w)) ShowWindow(w, SW_RESTORE);
			SetForegroundWindow(GetLastActivePopup(GetAppHost(w)));
		}
	}
	ShowWindowX(*SelectedWindow);
}

static void HideSwitcher(void)
{
	Log(L"cancel/close\n");
	DockStopTimer();
	PreviewStopTicking();
	PopEnd();
	if (!SlideAnimating) SlideDiscard(); // Cancelled (Esc etc.): the snapshot isn't needed
	HideWindow(Switcher);
	LockSetForegroundWindow(LSFW_UNLOCK);
	// Reset selection
	SelectedApp = null;
	SelectedWindow = null;
	MouseApp = null;
	KeepSelectedWindow = false;
	InterlockedExchange(&ClosedGen, CurrentGen); // Keys go back to apps (unless a newer Alt-Tab is on its way)
}

//static void CloseWindows(handle hwnd) // Alternative to TerminateWindowProcess
//{
//	if (AppsCount <= 0) {
//		return;
//	}
//	struct app *app = null;
//	handle *window = null;
//	for (int i = 0; i < AppsCount; i++) {
//		app = &Apps[i];
//		for (int j = 0; j < app->windowsCount; j++) {
//			if (app->windows[j] == hwnd) {
//				Log(L"quit app %s\n", app->name);
//				for (int k = 0; k < app->windowsCount; k++) {
//					CloseWindowX(app->windows[k]);
//				}
//				return;
//			}
//		}
//	}
//}

static bool SetKey(u32 key, bool down)
{
	#ifndef CHAR_BIT
	#define CHAR_BIT 8
	#endif

	bool wasdown = Keyboard[key/CHAR_BIT] & (1 << (key % CHAR_BIT)); // getbit
	if (down) {
		Keyboard[key/CHAR_BIT] |= (1 << (key % CHAR_BIT)); // setbit1
	} else {
		Keyboard[key/CHAR_BIT] &= ~(1 << (key % CHAR_BIT)); // setbit0
	}
	return wasdown && down; // Return true if this was a key repeat
}

// The first Alt-Tab / Alt-Tilde, claimed by the hook thread (HOOK_ACTIVATE)
static void OpenSwitcher(bool forWindows, bool shiftHeld, bool keyRepeat, LONG gen)
{
	CurrentGen = gen;
	UpdateApps();
	if (AppsCount <= 0) {
		Log(L"no apps\n");
		if (OpenGen == gen) InterlockedExchange(&ClosedGen, gen); // Nothing to show: keys go back to apps
		return;
	}
	SelectFirstApp(); // Initialize selection
	if (forWindows) {
		KeepSelectedWindow = true; // Walking windows: the bot window is a valid stop
		SelectNextWindow(shiftHeld, !keyRepeat || !Config.wrapbump);
	} else {
		SlideDiscard(); // A slide still running from the last switch ends here
		KeepSelectedWindow = false;
		if (*SelectedWindow == GetCoreWindow(GetForegroundWindow())) { // Don't select next when on blank desktop
			if (!Config.fastSwitchingForApps) {
				SlideCapture(GetForegroundWindow());
			}
			SelectNextApp(shiftHeld, !keyRepeat || !Config.wrapbump);
		}
	}
	bool released = ClosedGen == gen; // Quick Alt-Tab, already let go: the queued keyup switches, no need to show
	if (forWindows ? Config.fastSwitchingForWindows : Config.fastSwitchingForApps) {
		ShowSelectedWindow();
	}
	if (!released && (forWindows ? Config.showSwitcherForWindows : Config.showSwitcherForApps)) {
		ResizeSwitcher(); // Since we have called UpdateApps() above
		ShowSwitcher();
	}
}

// Hook thread: decide at once whether the key is cmdtab's, hand it to the main thread
static LRESULT CALLBACK KeyboardHookProcedure(int code, WPARAM wparam, LPARAM lparam)
{
	if (code < 0) { // "If code is less than zero, the hook procedure must pass the message to..."
		return CallNextHookEx(null, code, wparam, lparam);
	}
	KBDLLHOOKSTRUCT *kbd = (KBDLLHOOKSTRUCT *)lparam;
	u32 key = kbd->vkCode & 0xFF;
	bool down = !(kbd->flags & LLKHF_UP);
	bool injected = kbd->flags & LLKHF_INJECTED;
	bool repeat = (HookKeys[key / 8] & (1 << (key % 8))) && down;
	if (down) HookKeys[key / 8] |= (u8)(1 << (key % 8));
	else HookKeys[key / 8] &= (u8)~(1 << (key % 8));

	bool isMod = key == Config.hotkeyForApps.mod || key == Config.hotkeyForWindows.mod;
	// Our own mod keyups (SendModKeysUp, against stuck keys) must not close the switcher
	if (injected && !down && isMod) {
		return CallNextHookEx(null, code, wparam, lparam);
	}

	WPARAM msg = key | (down ? 0 : HOOK_UP) | (injected ? HOOK_INJECTED : 0);
	LPARAM gen = 0;
	bool consume;
	if (OpenGen == ClosedGen) { // Switcher closed
		bool shift = IsKeyDown(VK_LSHIFT) || IsKeyDown(VK_RSHIFT) || IsKeyDown(VK_SHIFT);
		bool apps = key == Config.hotkeyForApps.key && down && IsKeyDown(Config.hotkeyForApps.mod) && Config.hotkeyForApps.enabled;
		bool windows = key == Config.hotkeyForWindows.key && down && IsKeyDown(Config.hotkeyForWindows.mod) && Config.hotkeyForWindows.enabled;
		consume = apps || windows;
		if (consume) {
			gen = InterlockedIncrement(&OpenGen);
			msg |= HOOK_ACTIVATE | (apps ? 0 : HOOK_WINDOWS) | (shift ? HOOK_SHIFT : 0) | (repeat ? HOOK_REPEAT : 0);
		}
	} else if (isMod && !down) { // Letting go of Alt always closes it
		consume = true;
		InterlockedExchange(&ClosedGen, OpenGen);
	} else { // Open: everything is cmdtab's except modifiers (so they don't stick) and Print Screen
		consume = !(key == VK_CONTROL || key == VK_LCONTROL || key == VK_RCONTROL ||
		            key == VK_MENU    || key == VK_LMENU    || key == VK_RMENU    ||
		            key == VK_SHIFT   || key == VK_LSHIFT   || key == VK_RSHIFT   ||
		            key == VK_CAPITAL || key == VK_SNAPSHOT);
	}
	PostMessageW(Switcher, WM_HOOK_KEY, msg, gen);
	return consume ? 1 : CallNextHookEx(null, code, wparam, lparam);
}

// Main thread: a key the hook thread passed on (WM_HOOK_KEY). Returns whether it was
// cmdtab's; the hook thread has already decided that, this only does the work.
static bool HandleKey(u32 keyCode, bool keyDown)
{
	// (SelectedWindow == null) means Switcher is not active/visible
	if (!SelectedWindow) {
		SetKey(keyCode, keyDown); // Manually track key repeat
		goto passMessage;
	} else { // (SelectedWindow != null) means switcher is active/visible

		bool mod1Up = keyCode == Config.hotkeyForApps.mod && !keyDown;
		bool mod2Up = keyCode == Config.hotkeyForWindows.mod && !keyDown;

		if (mod1Up || mod2Up) {

			// ========================================
			// Deactivation
			// ========================================

			// After much experimentation it seems to work best to consume
			// these mod keyups and manually inject mod keyups. I dunno why.
			SendModKeysUp();
			SlideBegin(*SelectedWindow);
			ShowSelectedWindow();
			HideSwitcher();
			goto consumeMessage;

		} else {

			bool keyRepeat = SetKey(keyCode, keyDown); // Manually track key repeat
			bool shiftHeld = IsKeyDown(VK_LSHIFT) || IsKeyDown(VK_RSHIFT) || IsKeyDown(VK_SHIFT);

			// ========================================
			// Navigation
			// ========================================

			bool key1Down = keyCode == Config.hotkeyForApps.key && keyDown;
			bool key2Down = keyCode == Config.hotkeyForWindows.key && keyDown;
			bool upDown    = keyCode == VK_UP && keyDown;
			bool downDown  = keyCode == VK_DOWN && keyDown;
			bool leftDown  = keyCode == VK_LEFT && keyDown;
			bool rightDown = keyCode == VK_RIGHT && keyDown;

			// Subsequent Alt-Tab - next app (hold Shift for previous)
			// Also arrow keys, left and right
			// With the window previews open, Tab first walks through the
			// app's windows; Up enters them, Left/Right move, Down leaves
			if (key1Down || upDown || downDown || leftDown || rightDown) {
				LastInputMouse = false;
				bool back = key1Down ? shiftHeld : (leftDown || upDown);
				bool handled = false;
				if (PreviewNavigable()) {
					if (key1Down) {
						if (!back && PreviewSel < PreviewCount - 1) { PreviewSetSel(PreviewSel + 1); handled = true; }
						else if (back && PreviewSel >= 0) { PreviewSetSel(PreviewSel - 1); handled = true; }
					} else if (upDown) {
						if (PreviewSel < 0) PreviewSetSel(0);
						handled = true;
					} else if (downDown) {
						PreviewSetSel(-1);
						handled = true;
					} else if (PreviewSel >= 0) {
						PreviewSetSel((int)((PreviewSel + (back ? PreviewCount - 1 : 1)) % PreviewCount));
						handled = true;
					}
				} else if (upDown && SelectedApp && SelectedApp->windowsCount > 1 && Config.groupByApp && Config.showSwitcherForApps && !SelectedApp->groupCount && !HasCompanion(SelectedApp->path.text)) {
					PreviewOpenNow();
					handled = true;
				}
				if (!handled) {
					SelectNextApp(back, !keyRepeat || !Config.wrapbump);
				}
				if (Config.fastSwitchingForApps) {
					ShowSelectedWindow();
				}
				if (Config.showSwitcherForApps) {
					ShowSwitcher();
				}
				goto consumeMessage;
			}

			// Subsequent Alt-Tilde/Backquote - next window (hold Shift for previous)
			// TODO Also arrow keys, up and down
			if (key2Down) {
				LastInputMouse = false;
				SelectNextWindow(shiftHeld, !keyRepeat || !Config.wrapbump);
				if (PreviewNavigable()) {
					iz index = SelectedWindow - SelectedApp->windows;
					if (index < PreviewCount) PreviewSetSel((int)index); // Keep the panel's highlight on the same window
				}
				if (Config.fastSwitchingForWindows) {
					ShowSelectedWindow();
				}
				if (Config.showSwitcherForWindows) {
					ShowSwitcher();
				}
				goto consumeMessage;
			}

			// ========================================
			// Deactivation
			// ========================================

			bool escUp = keyCode == VK_ESCAPE && !keyDown;
			bool enterUp = keyCode == VK_RETURN && !keyDown;

			// Alt-Enter - switch to selected window
			if (enterUp) {
				SlideBegin(*SelectedWindow);
				ShowSelectedWindow();
				HideSwitcher();
				goto consumeMessage;
			}
			// Alt-Esc - cancel switching and restore initial window
			if (escUp) { // BUG There's a bug here if mod1Held and mod2Held aren't both the same key. In that case I'll still pass through the key event, even though I should own it since it's not Alt-Esc
				HideSwitcher();
				goto consumeMessage;
			}

			// ========================================
			// Extended window management
			// ========================================

			bool keyF4Down  = keyCode == VK_F4 && keyDown;
			bool keyQDown   = keyCode == 'Q' && keyDown;
			bool keyWDown   = keyCode == 'W' && keyDown;
			bool deleteDown = keyCode == VK_DELETE && keyDown;
			bool keyMDown   = keyCode == 'M' && keyDown;
			bool keyHDown   = keyCode == 'H' && keyDown;
			bool keyBUp     = keyCode == 'B' && !keyDown;
			bool keyGDown   = keyCode == 'G' && keyDown;
			bool keyTDown   = keyCode == 'T' && keyDown;
			bool keySDown   = keyCode == 'S' && keyDown;

			// Alt-S on a Steam game (selected, or under the mouse) - bring up Steam (Doruk, 2026-11-26)
			if (keySDown) {
				struct app *app = MouseApp ? MouseApp : SelectedApp;
				if (app && !app->groupCount && IsSteamGamePath(app->path.text)) {
					if (SteamWindow && IsWindow(SteamWindow)) {
						ReceiveLastInputEvent();
						ShowWindowX(SteamWindow);
					} else { // No Steam window listed (Steam in the tray): ask Steam to open its main window
						AllowSetForegroundWindow(ASFW_ANY);
						ShellExecuteW(null, L"open", L"steam://open/main", null, null, SW_SHOWNORMAL);
					}
					HideSwitcher();
				}
				goto consumeMessage;
			}

			// Alt-T on Claude (selected, or under the mouse) - switch to the Claude Telegram bot window;
			// on OpenCode - to the Qwen server window
			if (keyTDown) {
				struct app *app = MouseApp ? MouseApp : SelectedApp;
				for (int j = 0; app && j < app->windowsCount; j++) {
					if (IsCompanionWindow(app->path.text, app->windows[j])) {
						SelectedApp = app;
						SelectedWindow = &app->windows[j];
						KeepSelectedWindow = true;
						SlideBegin(*SelectedWindow);
						ShowSelectedWindow();
						HideSwitcher();
						break;
					}
				}
				goto consumeMessage;
			}

			// Alt-F4 - quit cmdtab
			if (keyF4Down) {
				CloseWindowX(Switcher);
				goto consumeMessage;
			}
			// Alt-Q on a snap group - close just the group's windows (the apps keep running with their
			// other windows), and pop the group away (Doruk, 2026-11-24)
			if (keyQDown && SelectedApp && SelectedApp->groupCount) {
				int index = (int)(SelectedApp - Apps);
				f32 scale = DockScale(index);
				struct app group = *SelectedApp; // Before UpdateApps reuses the slot
				int closed = 0;
				for (iz k = 0; k < group.windowsCount && k < GROUP_MAX; k++) {
					CloseWindowX(group.windows[k]); // Asks politely, like the window's X button
					ClosingWindows[closed++] = group.windows[k];
				}
				handle icons[GROUP_MAX] = {0};
				for (iz k = 0; k < group.groupCount && k < GROUP_MAX; k++) icons[k] = CopyIcon(group.groupIcons[k]);
				PreviewReset();
				ClosingCount = closed;
				DyingCount = 0;
				DyingUntil = timeGetTime() + 1000;
				UpdateApps();
				if (AppsCount == 0) {
					for (int k = 0; k < GROUP_MAX; k++) if (icons[k]) DestroyIcon(icons[k]);
					HideSwitcher();
					goto consumeMessage;
				}
				if (SelectedApp >= &Apps[AppsCount]) SelectedApp = &Apps[AppsCount-1];
				SelectedWindow = &SelectedApp->windows[0];
				PopBegin(icons[0], index, scale);
				PopCount = (int)(group.groupCount < GROUP_MAX ? group.groupCount : GROUP_MAX);
				PopUnits = AppUnits(&group);
				for (int k = 1; k < PopCount; k++) PopExtra[k - 1] = icons[k];
				RedrawSwitcher();
				goto consumeMessage;
			}
			// Alt-Q with a window highlighted in the window-preview panel - close just that window,
			// not the whole app (Doruk, 2026-11-24); the panel then reopens with the windows left
			if (keyQDown && PreviewApp && PreviewApp == SelectedApp && PreviewDir >= 0 && PreviewSel >= 0 && SelectedWindow) {
				string path = SelectedApp->path;
				CloseWindowX(*SelectedWindow); // Asks politely, like the window's X button
				ClosingWindows[0] = *SelectedWindow;
				ClosingCount = 1;
				DyingCount = 0;
				DyingUntil = timeGetTime() + 1000;
				PreviewReset();
				UpdateApps();
				if (AppsCount == 0) {
					HideSwitcher();
					goto consumeMessage;
				}
				SelectedApp = &Apps[0];
				for (int i = 0; i < AppsCount; i++) {
					if (!Apps[i].groupCount && StringsAreEqual(&Apps[i].path, &path)) { SelectedApp = &Apps[i]; break; }
				}
				SelectedWindow = &SelectedApp->windows[0];
				ResizeSwitcher(); // The list can change (e.g. a snap group losing a window)
				RedrawSwitcher();
				goto consumeMessage;
			}
			// Close/minimize/hide don't apply to a snap group entry (it is several apps)
			if (SelectedApp && SelectedApp->groupCount && (keyWDown || deleteDown || keyMDown || keyHDown)) {
				goto consumeMessage;
			}
			// Alt-Q - close all windows of selected application
			if (keyQDown) {
				//CloseWindows(*SelectedWindow);
				int index = (int)(SelectedApp - Apps);
				string path = SelectedApp->path;
				f32 scale = DockScale(index);
				// Quit the app itself (Claude, OpenCode), not the console grouped under it (Qwen: closed below)
				handle target = *SelectedWindow;
				for (int j = 0; IsCompanionWindow(path.text, target) && j < SelectedApp->windowsCount; j++) {
					target = SelectedApp->windows[j];
				}
				if (IsCompanionWindow(path.text, target)) target = *SelectedWindow; // Only the console is listed
				ULONG pid = 0;
				GetWindowThreadProcessId(target, &pid);
				// A browser web app (Snapchat) shares the browser's process: close just its
				// windows, like their X buttons, so the browser stays open (Doruk, 2026-12-10)
				bool webApp = StrChrW(path.text, L'|') != null; // Web app key, see GetWebAppId
				if (webApp) {
					ClosingCount = 0;
					for (int j = 0; j < SelectedApp->windowsCount; j++) {
						CloseWindowX(SelectedApp->windows[j]);
						if (ClosingCount < countof(ClosingWindows)) ClosingWindows[ClosingCount++] = SelectedApp->windows[j];
					}
				} else if (!TerminateWindowProcess(target)) {
					goto consumeMessage; // e.g. access denied: leave the switcher as it is
				}
				if (!webApp) {
					// OpenCode takes its Qwen server along: closing the console ends the server and frees
					// its memory (Doruk, 2026-12-28). Claude's Telegram bot keeps running.
					ClosingCount = 0;
					for (int j = 0; IsOpenCodePath(path.text) && j < SelectedApp->windowsCount; j++) {
						handle console = SelectedApp->windows[j];
						if (!IsQwenWindow(console) || ClosingCount >= countof(ClosingWindows)) continue;
						CloseWindowX(console);
						ClosingWindows[ClosingCount++] = console;
					}
				}
				handle icon = CopyIcon(SelectedApp->icon); // Before UpdateApps may reuse the slot
				PreviewReset(); // The app list changes under it
				// Leave the dying process out even while Windows still lists its windows,
				// so the app disappears now instead of lingering (and briefly magnifying)
				if (!webApp) {
					DyingPids[0] = pid;
					DyingCount = 1;
				} else {
					DyingCount = 0;
				}
				DyingUntil = timeGetTime() + 1000;
				UpdateApps();
				if (AppsCount == 0) {
					if (icon) DestroyIcon(icon);
					HideSwitcher();
					goto consumeMessage;
				}
				// The window keeps its size (and its glass); the row recenters as the gap closes
				if (SelectedApp >= &Apps[AppsCount]) {
					SelectedApp = &Apps[AppsCount-1];
				}
				SelectedWindow = &SelectedApp->windows[0];
				bool gone = index >= AppsCount || !StringsAreEqual(&Apps[index].path, &path);
				if (gone && icon) {
					PopBegin(icon, index, scale);
				} else if (icon) {
					DestroyIcon(icon); // Other processes of the same app keep it in the list
				}
				RedrawSwitcher();
				goto consumeMessage;
			}
			// Alt-W or Alt-Delete - close selected window
			if (keyWDown || deleteDown) {
				CompanionRedirect(); // Not the console grouped under Claude or OpenCode
				CloseWindowX(*SelectedWindow);
				PreviewReset();
				UpdateApps();
				// TODO fix selection
				ResizeSwitcher(); // Since we called UpdateApps above
				RedrawSwitcher();
				goto consumeMessage;
			}
			// Alt-M - minimize selected window
			if (keyMDown) {
				MinimizeWindow(*SelectedWindow);
				goto consumeMessage;
			}
			// Alt-H - hide selected window
			if (keyHDown) {
				MinimizeWindow(*SelectedWindow); // Can't *actually* hide windows, because we filter out hidden windows
				goto consumeMessage;
			}
			// Alt-B - display app name and window class to user, to add in blacklist
			if (keyBUp) {
				handle selectedWindow = *SelectedWindow; // HideSwitcher resets SelectedWindow
				HideSwitcher();
				ReportWindowHandle(Switcher, selectedWindow);
				goto consumeMessage;
			}
			if (keyGDown) {
				// TODO Refactor
				handle selectedWindow = *SelectedWindow;
				Config.groupByApp = !Config.groupByApp;
				SetRegKey(L"groupByApp", Config.groupByApp);
				PreviewReset();
				UpdateApps();
				ResizeSwitcher(); // Since we have called UpdateApps() above
				// Find existing app and window
				struct app *app = null;
				handle *window = null;
				for (int i = 0; i < AppsCount; i++) {
					app = &Apps[i];
					for (int j = 0; j < app->windowsCount; j++) {
						if (app->windows[j] == selectedWindow) {
							window = &app->windows[j];
							break;
						}
					}
					if (window) break;
				}
				SelectedApp = app;
				SelectedWindow = window;
				//
				RedrawSwitcher();
				goto consumeMessage;
			}

			// ========================================
			// Debug
			// ========================================
            #ifdef _DEBUG
			bool keyF11Down = keyCode == VK_F11 && keyDown && !keyRepeat;
			bool keyF12Down = keyCode == VK_F12 && keyDown && !keyRepeat;

			if (keyF12Down) {
				Print(L"debug hotkey");
				__debugbreak();
			}
			if (keyF11Down) {
				PrintApps();
			}
			#endif

			// ========================================
			// Hook management
			// ========================================

			// Pass through modifiers so they don't get stuck
			if (keyCode == VK_CONTROL || keyCode == VK_LCONTROL || keyCode == VK_RCONTROL ||
				keyCode == VK_MENU    || keyCode == VK_LMENU    || keyCode == VK_RMENU    ||
				keyCode == VK_SHIFT   || keyCode == VK_LSHIFT   || keyCode == VK_RSHIFT   ||
				keyCode == VK_CAPITAL) {
				Log(L"modifier passthrough\n");
				goto passMessage;
			}
			// Other passthrough
			if (keyCode == VK_SNAPSHOT) {
				goto passMessage;
			}
			// Input sink - consume keystrokes when activated
			if (true) {
				Log(L"input sink %u %s\n", keyCode, keyDown ? L"down" : L"up");
				goto consumeMessage;
			}
		}
	}

	passMessage:
		return false;
	consumeMessage:
		return true;
}

static void OnHookKey(WPARAM msg, LPARAM gen)
{
	u32 key = (u32)(msg & 0xFFFF);
	bool down = !(msg & HOOK_UP);
	if (msg & HOOK_ACTIVATE) {
		SetKey(key, down);
		OpenSwitcher(msg & HOOK_WINDOWS, msg & HOOK_SHIFT, msg & HOOK_REPEAT, (LONG)gen);
		return;
	}
	HandleKey(key, down);
}

static i64 OnSwitcherCreate(void)
{
	// Make the codepath hot to prevent kbd hook from timing out on first use
	UpdateApps();
	ResizeSwitcher();
	RedrawSwitcher();
	return 1;
}

static i64 OnSwitcherDPIChanged(u16 newDPI, RECT newRect)
{
	Log(L"WM_DPICHANGED, current scale: %f, new scale: %f\n", DrawingDims.drawScale, newDPI / 96.0);
	return 1;
}

static i64 OnSwitcherPaint(void)
{
	// Double buffered drawing, just blit the DrawingContext
	// I draw off-screen in-memory to 'DrawingContext' whenever changes occur,
	// and whenever I get the WM_PAINT message I just blit the
	// off-screen buffer to screen ("screen" means the 'hdc' returned by
	// BeginPaint passed our 'hwnd')
	PAINTSTRUCT ps;
	if (BeginPaint(Switcher, &ps)) {
		if (ps.fErase) {
		}
		BitBlt(ps.hdc, 0, 0, DrawingDims.drawRect.right - DrawingDims.drawRect.left, DrawingDims.drawRect.bottom - DrawingDims.drawRect.top, DrawingContext, 0, 0, SRCCOPY);
		EndPaint(Switcher, &ps);
	}
	return 1;
}

static i64 OnSwitcherFocusChange(bool focused)
{
	// TODO Cancel on mouse clicking outside window
	if (focused) {
		Log(L"switcher got focus\n");
		return 0;
	} else {
		Log(L"switcher lost focus\n");
		return 1; // Nu-uh!
	}
}

static i64 OnSwitcherMouseMove(i32 x, i32 y)
{
	// The switcher window is sent a mouse move event if the mouse happens to be
	// over the window on window show. So this is to prevent accidental mouse
	// selection.
	// This depends on setting MouseX & Y to 0 at init (already happens because
	// static) and when the switcher dimensions change, which is currently
	// done in ResizeSwitcher. Previously this was done in OnSwitcherFocusChange
	// or CloseSwitcher, but this meant that resizing the switcher window (which
	// neither loses focus nor closes the switcher, yet changes its dimensions)
	// still caused the same accidental mouse selection
	bool skip = (!MouseX && !MouseY) || (MouseX == x && MouseY == y);
	MouseX = x;
	MouseY = y;
	//Log(L"x%i y%i\n", MouseX, MouseY);
	if (skip) {
		return 0;
	}

	struct app *newMouseApp = GetAppForPosition(MouseX, MouseY);
	LastInputMouse = true; // The hovered app now decides which windows the previews show

	if (MouseApp != newMouseApp) {
		MouseApp = newMouseApp;
		/*dbg*/Log(L"mouseover app ");
		/*dbg*/LogWindow(MouseApp ? MouseApp->windows[0] : null);
		RedrawSwitcher();
	}
	if (MouseApp) {
		SetCursor(LoadCursorW(null, IDC_HAND));
	} else {
		SetCursor(LoadCursorW(null, IDC_ARROW));
	}

	return 1;
}

static i64 OnSwitcherMouseDown(void)
{
	MouseDown = true;
	RedrawSwitcher();
	if (MouseApp) {
		SetCursor(LoadCursorW(null, IDC_HAND));
	} else {
		SetCursor(LoadCursorW(null, IDC_ARROW));
	}
	return 1;
}

static i64 OnSwitcherMouseUp(void)
{
	MouseDown = false;
	if (MouseApp) {
		SelectedApp = MouseApp;
		SelectedWindow = &SelectedApp->windows[0];
		/*dbg*/Log(L"select app ");
		/*dbg*/LogWindow(*SelectedWindow);
		SlideBegin(*SelectedWindow);
		ShowSelectedWindow();
		HideSwitcher();
	}
	SetCursor(LoadCursorW(null, IDC_ARROW));
	return 1;
}

static i64 OnSwitcherClose(void)
{
	HideSwitcher();
	if (Ask(Switcher, L"Quit cmdtab?")) {
		DestroyWindow(Switcher);
	}
	return 1;
}

static i64 OnShellWindowActivated(handle hwnd)
{
	AddToHistory(hwnd);
	return 1;
}

static LRESULT CALLBACK SwitcherWindowProcedure(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
	switch (message) {
		case WM_CREATE:
			return OnSwitcherCreate();
	    case WM_DPICHANGED:
	    	return OnSwitcherDPIChanged(LOWORD(wparam), *(RECT*)lparam);
		case WM_PAINT:
			return OnSwitcherPaint();
		case WM_TIMER:
			if (wparam == DOCK_TIMER_ID) return OnSwitcherTimer();
			if (wparam == PREVIEW_TIMER_ID) { PreviewTick(); return 0; }
			if (wparam == PACKAGED_TIMER_ID) { CachePackagedApps(); SyncTaskbarPairs(false); return 0; }
			return DefWindowProcW(hwnd, message, wparam, lparam);
		case WM_SLIDE_DONE:
			return OnSlideDone((u32)wparam);
		case WM_HOOK_KEY:
			OnHookKey(wparam, lparam);
			return 0;
		case WM_ACTIVATEAPP:
			return OnSwitcherFocusChange(wparam != WA_INACTIVE);
		case WM_MOUSEMOVE:
			TrackMouseEvent(&(TRACKMOUSEEVENT){.cbSize = sizeof(TRACKMOUSEEVENT), .dwFlags = TME_LEAVE, .hwndTrack = hwnd});
			return OnSwitcherMouseMove(LOWORD(lparam), HIWORD(lparam));
		case WM_MOUSELEAVE:
			return OnSwitcherMouseMove(0, 0);
		case WM_LBUTTONDOWN:
			SetCapture(hwnd);
			return OnSwitcherMouseDown();
		case WM_LBUTTONUP:
			// The order should reversed, but can't be bothered to store ret value and break every case
			ReleaseCapture();
			return OnSwitcherMouseUp();
		case WM_CAPTURECHANGED:
			if ((HWND)lparam != hwnd) {}
			return 1;
		case WM_CLOSE:
			return OnSwitcherClose();
		case WM_DESTROY:
			SyncTaskbarPairs(true);
			PostQuitMessage(0); // Ends the message loop in RunCmdTab
			return 0;
		default:
			return DefWindowProcW(hwnd, message, wparam, lparam);
	}
}

static VOID CALLBACK EventHookProcedure(HWINEVENTHOOK hook, ULONG event, HWND hwnd, LONG objectid, LONG childid, ULONG threadid, ULONG timestamp)
{
	switch (event) {
		case EVENT_SYSTEM_FOREGROUND:
			Log(L"FOREGROUND WINDOW EVENT\n");
			OnShellWindowActivated(hwnd);
			CachePackagedApp(hwnd); // Catch packaged apps started after cmdtab
			if (IsClaudeBotWindow(hwnd) || IsQwenWindow(hwnd)) SyncTaskbarPairs(false);
			break;
		case EVENT_OBJECT_UNCLOAKED:
			Log(L"UNCLOAKED WINDOW EVENT\n");
			OnShellWindowActivated(hwnd);
			CachePackagedApp(hwnd);
			break;
	}
}
