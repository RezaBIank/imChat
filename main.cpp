#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d9.h>
#include <wincodec.h>
#include <objbase.h>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <climits>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <deque>
#include <mutex>
#include <algorithm>
#include <map>

#include "imgui/imgui.h"
#include "imgui/imgui_impl_dx9.h"
#include "imgui/imgui_impl_win32.h"
#include "emoji_catalog.h"
static_assert(ImChatEmojiCatalog::kEntryCount == 4009u, "Unicode 17 / Twemoji 17.0.3 catalogue must contain all 4009 PNG assets");

typedef HRESULT (WINAPI* EndScene_t)(IDirect3DDevice9*);
typedef HRESULT (WINAPI* Reset_t)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);
typedef LONG (NTAPI* NtProtectVirtualMemory_t)(HANDLE, PVOID*, PSIZE_T, ULONG, PULONG);
typedef void (__thiscall* AddEntry_t)(void* th, int type, const char* text, const char* prefix, DWORD textColor, DWORD prefixColor);
typedef HFONT (WINAPI* CreateFontA_t)(int, int, int, int, int, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, LPCSTR);

static const DWORD kGtaDevicePtr = 0xC97C28;
static const DWORD kOffAddEntry = 0x64010;
static const DWORD kOffChatInfo = 0x21A0E4;
static const DWORD kOffSkipChatDraw = 0x71480;
static const DWORD kOffCChatDraw = 0x64230;

static const DWORD kOffInputBox = 0x21A0E8;
static const DWORD kOffCInputSend = 0x65C60;
static const DWORD kOffCInputClose = 0x658E0;
static const DWORD kOffCInputOpen = 0x657E0;
static const DWORD kOffCInputProcess = 0x65D30;
static const DWORD kOffCInputEnableCursor = 0x65A50;

static const DWORD kCPadPlayer          = 0xB73458;
static const DWORD kNewMouseCtrlState   = 0xB73418;
static const DWORD kOldMouseCtrlState   = 0xB7342C;
static const DWORD kPCTempMouseCtrlState= 0xB73404;
static const DWORD kTempKeyState        = 0xB72CB0;
static const DWORD kOldKeyState         = 0xB72F20;
static const DWORD kNewKeyState         = 0xB73190;
static const DWORD kCPadUpdatePads      = 0x541DD0;
static const DWORD kCPadClearMouseHist  = 0x541BD0;
static const DWORD kCPadClearKeyHist    = 0x53F1E0;
static const DWORD kGtaKeyboardPollCall = 0x541DF5;

static const DWORD kGtaMouseStateCall   = 0x53F417;
static const DWORD kGtaMouseBranch      = 0x53F41F;
static const DWORD kGtaCursorRetSite    = 0x6194A0;
static const DWORD kGtaMouseHistX       = 0xB73424;
static const DWORD kGtaMouseHistY       = 0xB73428;

static const BYTE  kOrigKeyStateCall[5]   = { 0xE8, 0x46, 0xF3, 0xFE, 0xFF };

static const size_t kControllerStateSize = 0x30;
static const size_t kMouseControllerSize = 0x14;
static const size_t kKeyboardStateSize   = 0x270;

static const size_t kSampChatMaxBytes = 127;

#pragma pack(push, 1)

struct SAMPInputR1 {
    void* m_pDevice;
    void* m_pGameUi;
    void* m_pEditbox;
    void* m_pCommandProc[144];
    char  m_szCommandName[144][33];
    int   m_nCommandCount;
    int   m_bEnabled;
    char  m_szInput[129];
    char  m_szRecallBuffer[10][129];
    char  m_szCurrentBuffer[129];
    int   m_nCurrentRecall;
    int   m_nTotalRecall;
    void* m_pDefaultCommand;
};
#pragma pack(pop)
static SAMPInputR1* GetInputBoxR1();
static char g_recall[10][129];
static int g_recallTotal = 0;
static int g_recallAt = -1;
static char g_recallSaved[129];
static bool g_focusInput = false;
static bool g_inputTextActive = false;
static DWORD g_emojiPickerGraceUntil = 0;
static bool g_hudForcedOff = false;
static BYTE g_hudPrev = 1;
static bool g_keysDisabled = false;
static BYTE g_savedGetKeyState[5] = {0};
static bool g_savedGetKeyStateOk = false;
static BYTE g_savedMouseStateCall[5] = {0};
static bool g_savedMouseStateOk = false;
static BYTE g_savedMouseBranch[4] = {0};
static bool g_savedMouseBranchOk = false;
static BYTE g_savedCursorRet = 0;
static bool g_savedCursorRetOk = false;

static bool g_d3dCursorVisible = false;
static IDirect3DDevice9* g_cursorDevice = nullptr;
static bool g_systemCursorHidden = false;
static bool g_systemCursorStateKnown = false;
static POINT g_nativeCursorScreenPos = { 0, 0 };
static bool g_nativeCursorPosValid = false;
static bool g_cursorRestorePending = false;
static POINT g_cursorRestorePos = { 0, 0 };
static bool g_cursorRestorePosValid = false;
static bool g_gtaVersionOk = false;

static bool g_gateUntilRelease[256] = {};
static bool g_gateActive = false;
static int g_gateQuietFrames = 0;
static const int kGateQuietFrames = 3;
static WCHAR g_pendingSurrogate = 0;
static DWORD g_suppressOpenTCharUntil = 0;
static DWORD g_suppressLayoutYDiaeresisUntil = 0;
static DWORD g_ignoreOpenUntil = 0;

static const ImU32 COL_TEXT   = IM_COL32(255, 255, 255, 255);
static const ImU32 COL_INFO   = IM_COL32(136, 170,  98, 255);
static const ImU32 COL_DEBUG  = IM_COL32(169, 196, 228, 255);
static const ImU32 COL_SHADOW = IM_COL32(0, 0, 0, 255);

enum { CHAT_TYPE_CHAT = 2, CHAT_TYPE_INFO = 4, CHAT_TYPE_DEBUG = 8 };
enum { MODE_OFF = 0, MODE_LIGHT = 1, MODE_FULL = 2 };

struct Seg { ImU32 col; std::string text; };
struct Line {
    int type;
    std::vector<Seg> segs;
    ImU32 baseCol;
    ImU32 nickCol;
    std::string nick;
    char stamp[16];
    bool hasStamp;
    bool fromLocal;
};

static std::mutex g_mtx;
static std::deque<Line> g_lines;
static const int kMaxLines = 100;
static int g_pageSize = 10;
static int g_scroll = 0;
static float g_fontPx = 18.0f;
static float g_lineH = 19.0f;
static float g_timeW = 0.0f;
static int g_showStamp = 0;
static int g_chatMode = MODE_FULL;
static bool g_cmdOpen = false;
static bool g_wantForceBottom = false;

static char g_baseFont[64] = "Inter-Medium.ttf";
static char g_persianFont[64] = "Vazirmatn-Medium.ttf";
static std::string g_embeddedIni;

static DWORD g_samp = 0;
static void* g_pChat = nullptr;
static char g_sampCfg[MAX_PATH];
static char g_gameDir[MAX_PATH];
static HMODULE g_self = nullptr;
static volatile long g_started = 0, g_ready = 0;
static bool g_aeOk = false, g_imgui = false, g_drawSkipPatched = false;
static bool g_fontNeedReload = false, g_fontsRegistered = false;

static EndScene_t g_origEndScene = nullptr;
static Reset_t g_origReset = nullptr;
static AddEntry_t g_origAddEntry = nullptr;
static bool g_openHooked = false;
static bool g_openHookBlocked = false;

static NtProtectVirtualMemory_t g_NtProtect = nullptr;
static CreateFontA_t g_origCreateFontA = nullptr;
static IDirect3DDevice9* g_dev = nullptr;
static HWND g_hwnd = nullptr;
static ImGuiContext* g_ctx = nullptr;
static WNDPROC g_oldWnd = nullptr;
static int g_lastFontCfg = 999;
static std::vector<std::string> g_chatFonts;
static char g_inputBuf[256];
static int g_inputLen = 0;
static int g_inputCursorBytePos = 0;
static int g_inputSelectionStart = 0, g_inputSelectionEnd = 0;
static bool g_emojiPickerOpen = false;
static bool g_emojiButtonPressed = false;
static std::deque<std::string> g_recentEmojiNames;
static int g_emojiCategory = 0;
static float g_emojiButtonLeft = 0.0f, g_emojiButtonTop = 0.0f;
static float g_emojiButtonRight = 0.0f, g_emojiButtonBottom = 0.0f;
static float g_inputRectLeft = 0.0f, g_inputRectTop = 0.0f;
static float g_inputRectRight = 0.0f, g_inputRectBottom = 0.0f;
static float g_emojiPickerLeft = 0.0f, g_emojiPickerTop = 0.0f;
static float g_emojiPickerRight = 0.0f, g_emojiPickerBottom = 0.0f;
static bool g_inputMouseSelecting = false;
static std::string g_pendingEmojiInsert;
static std::string g_pendingEmojiName;
static bool g_inputCursorOverridePending = false;
static int g_inputCursorOverrideBytePos = 0;
static bool g_inputSelectionRestorePending = false;
static int g_inputSelectionRestoreStart = 0, g_inputSelectionRestoreEnd = 0;
static bool g_emojiPickerCursorSnapshotValid = false;
static int g_emojiPickerCursorBytePos = 0;
static int g_emojiPickerSelectionStart = 0, g_emojiPickerSelectionEnd = 0;
static bool g_pendingEmojiSelectionValid = false;
static int g_pendingEmojiSelectionStart = 0, g_pendingEmojiSelectionEnd = 0;
struct TwemojiPickerEntry { std::string name; std::string utf8; int category; unsigned int order; std::string subgroup; std::vector<int> skinVariants; bool hiddenSkinVariant; };
struct EmojiPickerGridRow { bool header; size_t start; int count; std::string label; };
static std::vector<TwemojiPickerEntry> g_twemojiPickerEntries;
static std::vector<int> g_twemojiPickerByCategory[9];
static std::vector<EmojiPickerGridRow> g_twemojiPickerRows[9][2];
static bool g_twemojiPickerScanned = false;
static void ScanTwemojiPickerAssets();
static size_t Utf8SafePrefixLength(const char* text, size_t maxBytes);
static bool g_f6Down = false;
static bool g_tDown = false;
static std::string g_lastSelectedEmojiName;
static void RememberTwemoji(const std::string& name);
static bool g_hideForF5 = false;
static bool g_hideForTab = false;

#define TwemojiLog(...) ((void)0)
static void SetCrashStage(const char*) {}
#define Log(...) ((void)0)

static bool FileExists(const char* p) { return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES; }
static BOOL CALLBACK EnumEmbeddedFontResource(HMODULE, LPCSTR, LPSTR resourceName, LONG_PTR userData) {
    if (!resourceName || IS_INTRESOURCE(resourceName)) return TRUE;
    std::vector<std::string>* fonts = (std::vector<std::string>*)userData;
    const char* extension = strrchr(resourceName, '.');
    if (extension && _stricmp(extension, ".ttf") == 0 &&
        _stricmp(resourceName, "lucide.ttf") != 0)
        fonts->push_back(resourceName);
    return TRUE;
}
static void ScanChatFonts() {
    g_chatFonts.clear();
    if (!g_self) return;
    EnumResourceNamesA(g_self, RT_RCDATA, EnumEmbeddedFontResource, (LONG_PTR)&g_chatFonts);
    std::sort(g_chatFonts.begin(), g_chatFonts.end());
}
static std::string TrimIniValue(const std::string& value) {
    const size_t first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return std::string();
    const size_t last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

static std::string GetIniValue(const char* section, const char* key, const char* fallback) {
    if (!section || !key) return fallback ? fallback : "";
    bool inSection = false;
    size_t offset = 0;
    while (offset < g_embeddedIni.size()) {
        const size_t end = g_embeddedIni.find('\n', offset);
        const size_t count = end == std::string::npos ? g_embeddedIni.size() - offset : end - offset;
        const std::string line = TrimIniValue(g_embeddedIni.substr(offset, count));
        offset = end == std::string::npos ? g_embeddedIni.size() : end + 1;
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[' && line[line.size() - 1] == ']') {
            const std::string name = TrimIniValue(line.substr(1, line.size() - 2));
            inSection = _stricmp(name.c_str(), section) == 0;
            continue;
        }
        if (!inSection) continue;
        const size_t equal = line.find('=');
        if (equal == std::string::npos) continue;
        const std::string name = TrimIniValue(line.substr(0, equal));
        if (_stricmp(name.c_str(), key) == 0)
            return TrimIniValue(line.substr(equal + 1));
    }
    return fallback ? fallback : "";
}

static int GetIniInt(const char* section, const char* key, int fallback) {
    const std::string value = GetIniValue(section, key, "");
    if (value.empty()) return fallback;
    char* end = nullptr;
    const long parsed = strtol(value.c_str(), &end, 10);
    if (end == value.c_str()) return fallback;
    return (int)parsed;
}

static void GetIniString(const char* section, const char* key, const char* fallback,
                         char* output, size_t outputSize) {
    if (!output || outputSize == 0) return;
    const std::string value = GetIniValue(section, key, fallback);
    strncpy(output, value.c_str(), outputSize - 1);
    output[outputSize - 1] = 0;
}

static void LoadIni() {
    g_embeddedIni.clear();
    if (g_self) {
        HRSRC resource = FindResourceA(g_self, "IMCHAT_INI", RT_RCDATA);
        if (resource) {
            const DWORD dataSize = SizeofResource(g_self, resource);
            HGLOBAL loaded = LoadResource(g_self, resource);
            const char* data = loaded ? (const char*)LockResource(loaded) : nullptr;
            if (data && dataSize > 0)
                g_embeddedIni.assign(data, dataSize);
        }
    }

    int px = GetIniInt("Chat", "FontPixel", 18);
    if (px < 14) px = 14;
    if (px > 28) px = 28;
    g_fontPx = (float)px;
    g_lineH = g_fontPx + 1.0f;
    GetIniString("Chat", "BaseFont", "Inter-Medium.ttf", g_baseFont, sizeof(g_baseFont));
    GetIniString("Chat", "PersianFont", "Vazirmatn-Medium.ttf", g_persianFont, sizeof(g_persianFont));
}
static void ResolveSampCfg() {
    if (g_sampCfg[0]) return;
    HMODULE sh = LoadLibraryA("shell32.dll");
    if (sh) {
        typedef HRESULT (WINAPI* SHGFP)(HWND, int, HANDLE, DWORD, LPSTR);
        SHGFP fn = (SHGFP)GetProcAddress(sh, "SHGetFolderPathA");
        char docs[MAX_PATH];
        if (fn && SUCCEEDED(fn(NULL, 0x0005, NULL, 0, docs)))
            snprintf(g_sampCfg, sizeof(g_sampCfg), "%s\\GTA San Andreas User Files\\SAMP\\sa-mp.cfg", docs);
        FreeLibrary(sh);
    }
}
static void ReadSampCfg() {
    ResolveSampCfg();
    if (!g_sampCfg[0] || !FileExists(g_sampCfg)) return;
    HANDLE h = CreateFileA(g_sampCfg, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    char buf[4096]; DWORD rd = 0;
    if (!ReadFile(h, buf, sizeof(buf) - 1, &rd, NULL)) { CloseHandle(h); return; }
    CloseHandle(h); buf[rd] = 0;
    int fs = 0;
    for (char* p = buf; p && *p; ) {
        while (*p == '\r' || *p == '\n' || *p == ' ') p++;
        if (_strnicmp(p, "fontsize=", 9) == 0) { fs = atoi(p + 9); break; }
        p = strchr(p, '\n'); if (p) p++;
    }
    if (fs < -3) fs = -3; if (fs > 5) fs = 5;
    float base = (float)GetIniInt("Chat", "FontPixel", 18);
    float px = base + fs * 1.5f;
    if (px < 14) px = 14; if (px > 28) px = 28;
    if ((int)g_fontPx != (int)px) {
        g_fontPx = px; g_lineH = g_fontPx + 1.0f;
        if (g_lastFontCfg != fs) { g_lastFontCfg = fs; g_fontNeedReload = true; }
    }
}
static bool Executable(const void* p);

static bool Readable(const void* p, size_t n) {
    if (!p || !n) return false;
    MEMORY_BASIC_INFORMATION mbi; const BYTE* c = (const BYTE*)p; size_t left = n;
    while (left) {
        if (!VirtualQuery(c, &mbi, sizeof(mbi))) return false;
        if (mbi.State != MEM_COMMIT) return false;
        if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;
        size_t chunk = (size_t)(((BYTE*)mbi.BaseAddress + mbi.RegionSize) - c);
        if (chunk > left) chunk = left; c += chunk; left -= chunk;
    }
    return true;
}

static bool IsKeyboardPollNopped(const BYTE* poll) {
    if (!poll) return false;
    for (int i = 0; i < 5; ++i) if (poll[i] != 0x90) return false;
    return true;
}

static bool EnsureGtaVersionOk() {
    if (g_gtaVersionOk) return true;
    BYTE* poll = (BYTE*)kGtaKeyboardPollCall;
    if (!Readable(poll, 5)) {
        Log("GTA version check: keyboard poll unreadable at %p", poll);
        return false;
    }
    const bool stockCall = memcmp(poll, kOrigKeyStateCall, 5) == 0;
    const bool alreadyNopped = IsKeyboardPollNopped(poll);
    if (!stockCall && !alreadyNopped) {
        Log("GTA version check: keyboard poll signature mismatch at %p bytes=%02X %02X %02X %02X %02X",
            poll, poll[0], poll[1], poll[2], poll[3], poll[4]);
        return false;
    }
    if (alreadyNopped && !g_savedGetKeyStateOk) {
        memcpy(g_savedGetKeyState, kOrigKeyStateCall, 5);
        g_savedGetKeyStateOk = true;
    }
    if (!Readable((void*)kCPadPlayer, 0x20)) {
        Log("GTA version check: CPad not readable at %p", (void*)kCPadPlayer);
        return false;
    }
    g_gtaVersionOk = true;
    Log("GTA version check: OK (1.0-US layout, keyboard poll=%s)",
        stockCall ? "stock" : "already-NOP");
    return true;
}

static void ZeroGtaKeyboardHistory(bool callNativeClear = true) {
    if (callNativeClear) {
        BYTE* clearFn = (BYTE*)kCPadClearKeyHist;
        if (Readable(clearFn, 5) && Executable(clearFn)) {
            typedef void (__cdecl* ClearKeyboardHistory_t)();
            ((ClearKeyboardHistory_t)clearFn)();
        }
    }
    if (Readable((void*)kTempKeyState, kKeyboardStateSize))
        memset((void*)kTempKeyState, 0, kKeyboardStateSize);
    if (Readable((void*)kOldKeyState, kKeyboardStateSize))
        memset((void*)kOldKeyState, 0, kKeyboardStateSize);
    if (Readable((void*)kNewKeyState, kKeyboardStateSize))
        memset((void*)kNewKeyState, 0, kKeyboardStateSize);
}

static void ZeroGtaControllerState() {
    if (!EnsureGtaVersionOk()) return;

    if (Readable((void*)kCPadPlayer, kControllerStateSize * 2)) {
        memset((void*)kCPadPlayer, 0, kControllerStateSize);
        memset((void*)(kCPadPlayer + kControllerStateSize), 0, kControllerStateSize);
        if (Readable((void*)(kCPadPlayer + 0x78), kControllerStateSize * 3)) {
            memset((void*)(kCPadPlayer + 0x78), 0, kControllerStateSize);
            memset((void*)(kCPadPlayer + 0xA8), 0, kControllerStateSize);
            memset((void*)(kCPadPlayer + 0xD8), 0, kControllerStateSize);
        }

        Log("input flush: CPad new/old states zeroed");
    }

    auto zeroMouse = [](DWORD addr, const char* tag) {
        if (Readable((void*)addr, kMouseControllerSize)) {
            memset((void*)addr, 0, kMouseControllerSize);
            Log("input flush: %s zeroed", tag);
        }
    };
    zeroMouse(kNewMouseCtrlState, "NewMouse");
    zeroMouse(kOldMouseCtrlState, "OldMouse");
    zeroMouse(kPCTempMouseCtrlState, "PCTempMouse");

    ZeroGtaKeyboardHistory();

    BYTE* clearFn = (BYTE*)kCPadClearMouseHist;
    if (Readable(clearFn, 5) && Executable(clearFn)) {
        typedef void (__cdecl* ClearMouseHist_t)();
        ((ClearMouseHist_t)clearFn)();
        Log("input flush: CPad::ClearMouseHistory called");
    }
}

static int CapturePhysicalKeysForReleaseGate() {
    int heldCount = 0;
    for (int vk = 1; vk < 256; ++vk) {
        if (GetAsyncKeyState(vk) & 0x8000) {
            if (!g_gateUntilRelease[vk]) ++heldCount;
            g_gateUntilRelease[vk] = true;
        }
    }
    return heldCount;
}

static void RefreshKeysForReleaseGate() {
    if (!g_cmdOpen) return;

    if (CapturePhysicalKeysForReleaseGate() > 0) {
        g_gateActive = true;
        g_gateQuietFrames = 0;
    }
}

static void MarkKeysForReleaseGate() {
    memset(g_gateUntilRelease, 0, sizeof(g_gateUntilRelease));
    g_gateQuietFrames = 0;
    const int heldCount = CapturePhysicalKeysForReleaseGate();
    g_gateActive = heldCount > 0;
    Log("input gate: armed for %d physical keys/buttons", heldCount);
}

static void DisableGameKeys();
static void RestoreGameKeys();

static void EnsureInputPatchesActive();
static void ApplyMouseProcessDisable();
static bool PatchBytes(void* addr, const void* data, size_t n);
static void SetSampCursorMode(int mode, BOOL hideImmediately);
static bool CallNativeSampCursorMode(int mode, BOOL hideImmediately);
static void* GetSampGame();
static void SampProcessInputEnabling();

static bool DisableKeyboardPollCall() {
    BYTE* poll = (BYTE*)kGtaKeyboardPollCall;
    if (!Readable(poll, 5)) return false;
    if (memcmp(poll, kOrigKeyStateCall, 5) == 0) {
        if (!g_savedGetKeyStateOk) {
            memcpy(g_savedGetKeyState, poll, 5);
            g_savedGetKeyStateOk = true;
        }
        const BYTE nops[5] = {0x90, 0x90, 0x90, 0x90, 0x90};
        return PatchBytes(poll, nops, sizeof(nops));
    }
    if (IsKeyboardPollNopped(poll)) {
        if (!g_savedGetKeyStateOk) {
            memcpy(g_savedGetKeyState, kOrigKeyStateCall, 5);
            g_savedGetKeyStateOk = true;
        }
        return true;
    }
    Log("keyboard poll patch refused: unexpected bytes=%02X %02X %02X %02X %02X",
        poll[0], poll[1], poll[2], poll[3], poll[4]);
    return false;
}

static void TickReleaseGate() {
    if (g_cmdOpen || !g_gateActive) return;

    bool anyHeld = false;
    for (int vk = 1; vk < 256; ++vk) {
        if (!g_gateUntilRelease[vk]) continue;
        if (GetAsyncKeyState(vk) & 0x8000) {
            anyHeld = true;
        } else {
            g_gateUntilRelease[vk] = false;
        }
    }

    if (anyHeld) {
        g_gateQuietFrames = 0;
        ZeroGtaControllerState();
        if (DisableKeyboardPollCall()) g_keysDisabled = true;
        return;
    }

    if (++g_gateQuietFrames < kGateQuietFrames) {
        ZeroGtaControllerState();
        return;
    }

    memset(g_gateUntilRelease, 0, sizeof(g_gateUntilRelease));
    g_gateActive = false;
    g_gateQuietFrames = 0;
    ZeroGtaControllerState();
    RestoreGameKeys();

    ZeroGtaControllerState();
    Log("input gate: all physical inputs up for %d frames -> RestoreGameKeys",
        kGateQuietFrames);
}

static void FlushHeldKeyboardKeys() {

    ZeroGtaControllerState();
    Log("input flush: GTA pad/mouse zeroed (no SendInput)");
}

static void SuppressGameMouseWhileChatOpen() {
    if (!g_cmdOpen) return;
    if (!EnsureGtaVersionOk()) return;
    auto zeroMouse = [](DWORD addr) {
        if (Readable((void*)addr, kMouseControllerSize))
            memset((void*)addr, 0, kMouseControllerSize);
    };

    zeroMouse(kNewMouseCtrlState);
    zeroMouse(kOldMouseCtrlState);

    if (Readable((void*)kGtaMouseHistX, 8)) {
        *(DWORD*)kGtaMouseHistX = 0;
        *(DWORD*)kGtaMouseHistY = 0;
    }

    if (Readable((void*)kCPadPlayer, kControllerStateSize * 2)) {
        memset((void*)kCPadPlayer, 0, kControllerStateSize);
        memset((void*)(kCPadPlayer + kControllerStateSize), 0, kControllerStateSize);
    }

    if (Readable((void*)(kCPadPlayer + 0x78), kControllerStateSize * 3)) {
        memset((void*)(kCPadPlayer + 0x78), 0, kControllerStateSize);
        memset((void*)(kCPadPlayer + 0xA8), 0, kControllerStateSize);
        memset((void*)(kCPadPlayer + 0xD8), 0, kControllerStateSize);
    }

}

static bool OtherImGuiWantsKeyboard() {
    ImGuiContext* current = ImGui::GetCurrentContext();
    if (!current || current == g_ctx) return false;

    ImGuiIO& io = ImGui::GetIO();
    return io.WantCaptureKeyboard || io.WantTextInput;
}

static bool OtherImGuiWantsMouse() {
    ImGuiContext* current = ImGui::GetCurrentContext();
    if (!current || current == g_ctx) return false;

    ImGuiIO& io = ImGui::GetIO();
    return io.WantCaptureMouse;
}

static bool PatchBytes(void* addr, const void* data, size_t n) {
    if (!addr || !data || !n) return false;
    DWORD old = 0, tmp = 0;
    if (!VirtualProtect(addr, (DWORD)n, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(addr, data, n);
    VirtualProtect(addr, (DWORD)n, old, &tmp);
    FlushInstructionCache(GetCurrentProcess(), addr, (SIZE_T)n);
    return true;
}

static void SetSystemCursorHidden(bool hidden) {
    if (g_systemCursorStateKnown && g_systemCursorHidden == hidden) return;

    if (hidden) {
        int count = ShowCursor(FALSE);
        if (count >= 0) {
            do { count = ShowCursor(FALSE); } while (count >= 0);
        } else if (count < -1) {
            ShowCursor(TRUE);
        }

    } else {
        int count = ShowCursor(TRUE);
        if (count < 0) {
            do { count = ShowCursor(TRUE); } while (count < 0);
        } else if (count > 0) {
            ShowCursor(FALSE);
        }

    }
    g_systemCursorHidden = hidden;
    g_systemCursorStateKnown = true;
}

static IDirect3DDevice9* GetChatCursorDevice() {
    SAMPInputR1* in = GetInputBoxR1();
    if (in && in->m_pDevice && Readable(in->m_pDevice, sizeof(void*)))
        return (IDirect3DDevice9*)in->m_pDevice;
    return g_dev;
}

static void SetD3DCursorVisible(bool visible) {
    IDirect3DDevice9* dev = GetChatCursorDevice();
    if (!dev) return;

    const bool deviceChanged = (g_cursorDevice != dev);

    if (deviceChanged) {
        g_cursorDevice = dev;
        g_nativeCursorPosValid = false;
    }

    if (!deviceChanged && g_d3dCursorVisible == visible)
        return;

    dev->ShowCursor(visible ? TRUE : FALSE);
    g_d3dCursorVisible = visible;
}

static void ForceD3DCursorVisible(bool visible) {
    IDirect3DDevice9* dev = GetChatCursorDevice();
    if (!dev) return;

    if (g_cursorDevice != dev) {
        g_cursorDevice = dev;
        g_nativeCursorPosValid = false;
    }

    dev->ShowCursor(visible ? TRUE : FALSE);
    g_d3dCursorVisible = visible;
}

static void UpdateNativeD3DCursorFromScreen(POINT screenPos) {
    if (g_nativeCursorPosValid && g_nativeCursorScreenPos.x == screenPos.x &&
        g_nativeCursorScreenPos.y == screenPos.y) return;
    g_nativeCursorScreenPos = screenPos;
    g_nativeCursorPosValid = true;
    IDirect3DDevice9* dev = GetChatCursorDevice();
    if (dev && g_cmdOpen)
        dev->SetCursorPosition(screenPos.x, screenPos.y, D3DCURSOR_IMMEDIATE_UPDATE);
}

static void UpdateNativeD3DCursorFromMessage(HWND hwnd, UINT msg, LPARAM lp) {
    POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
    if (msg != WM_MOUSEWHEEL && msg != WM_MOUSEHWHEEL) {
        if (!ClientToScreen(hwnd, &pt)) return;
    }
    UpdateNativeD3DCursorFromScreen(pt);
}

static void ApplyMouseProcessDisable() {
    BYTE* mouseCall = (BYTE*)kGtaMouseStateCall;
    if (Readable(mouseCall, 5)) {
        if (mouseCall[0] == 0xE8) {
            if (!g_savedMouseStateOk) {
                memcpy(g_savedMouseStateCall, mouseCall, 5);
                g_savedMouseStateOk = true;
            }
            const BYTE nops[5] = {0x90, 0x90, 0x90, 0x90, 0x90};
            PatchBytes(mouseCall, nops, sizeof(nops));
        } else if (mouseCall[0] != 0x90) {
            Log("mouse process patch refused: unexpected call opcode=%02X", mouseCall[0]);
        }
    }
    BYTE* branch = (BYTE*)kGtaMouseBranch;
    if (!Readable(branch, 4)) return;
    const BYTE stock[4] = {0x85, 0xC0, 0x0F, 0x8C};
    const BYTE disabled[4] = {0x33, 0xC0, 0x0F, 0x84};
    if (!g_savedMouseBranchOk && memcmp(branch, stock, sizeof(stock)) == 0) {
        memcpy(g_savedMouseBranch, branch, sizeof(stock));
        g_savedMouseBranchOk = true;
    }
    if (memcmp(branch, stock, sizeof(stock)) == 0) {
        PatchBytes(branch, disabled, sizeof(disabled));
    } else if (memcmp(branch, disabled, sizeof(disabled)) != 0) {
        Log("mouse branch patch refused: unexpected bytes=%02X %02X %02X %02X",
            branch[0], branch[1], branch[2], branch[3]);
    }
}

static void EnsureInputPatchesActive() {
    if (!g_cmdOpen && !g_gateActive) return;

    if (DisableKeyboardPollCall()) g_keysDisabled = true;
    if (g_cmdOpen && EnsureGtaVersionOk()) ZeroGtaKeyboardHistory(false);
    ApplyMouseProcessDisable();

    BYTE* cursorSite = (BYTE*)kGtaCursorRetSite;
    if (Readable(cursorSite, 1) && *cursorSite != 0xC3) {
        if (!g_savedCursorRetOk) {
            g_savedCursorRet = *cursorSite;
            g_savedCursorRetOk = true;
        }
        const BYTE ret = 0xC3;
        PatchBytes(cursorSite, &ret, 1);
    }

}

static void DisableGameKeys() {
    if (g_keysDisabled) return;
    EnsureGtaVersionOk();
    ZeroGtaControllerState();

    const bool keyboardPollDisabled = DisableKeyboardPollCall();

    ApplyMouseProcessDisable();

    if (Readable((void*)kGtaMouseHistX, 8)) {
        *(DWORD*)kGtaMouseHistX = 0;
        *(DWORD*)kGtaMouseHistY = 0;
    }
    if (Executable((void*)kCPadClearMouseHist)) {
        typedef void (__cdecl* Fn)();
        ((Fn)kCPadClearMouseHist)();
    }
    if (Executable((void*)kCPadUpdatePads)) {
        typedef void (__cdecl* Fn)();
        ((Fn)kCPadUpdatePads)();
    }
    if (Readable((void*)kGtaMouseHistX, 8)) {
        *(DWORD*)kGtaMouseHistX = 0;
        *(DWORD*)kGtaMouseHistY = 0;
    }

    BYTE* cursorSite = (BYTE*)kGtaCursorRetSite;
    if (Readable(cursorSite, 1)) {
        if (!g_savedCursorRetOk) { g_savedCursorRet = *cursorSite; g_savedCursorRetOk = true; }
        BYTE ret = 0xC3;
        PatchBytes(cursorSite, &ret, 1);
    }

    ClipCursor(NULL);
    ReleaseCapture();
    const bool nativeCursorMode = CallNativeSampCursorMode(3, FALSE);
    if (!nativeCursorMode)
        SetSampCursorMode(3, FALSE);
    ForceD3DCursorVisible(true);

    SetSystemCursorHidden(false);
    Log("cursor ownership: SA-MP CURSOR_LOCKCAM mode=3 + D3D9 cursor visible");

    g_keysDisabled = true;
    Log("input lock: keyboard/CPad gated; nativeCursorMode3=%d keyboardPoll=%d",
        nativeCursorMode ? 1 : 0, keyboardPollDisabled ? 1 : 0);
}

static void RestoreGameKeys() {

    if (Readable((void*)kCPadPlayer, kControllerStateSize * 2)) {
        memset((void*)kCPadPlayer, 0, kControllerStateSize);
        memset((void*)(kCPadPlayer + kControllerStateSize), 0, kControllerStateSize);
    }

    SetD3DCursorVisible(false);

    if (g_savedGetKeyStateOk) {
        BYTE* addr = (BYTE*)kGtaKeyboardPollCall;
        if (Readable(addr, 5)) PatchBytes(addr, g_savedGetKeyState, 5);
    }
    if (g_savedMouseStateOk) {
        BYTE* addr = (BYTE*)kGtaMouseStateCall;
        if (Readable(addr, 5)) PatchBytes(addr, g_savedMouseStateCall, 5);
    }
    if (g_savedMouseBranchOk) {
        BYTE* addr = (BYTE*)kGtaMouseBranch;
        if (Readable(addr, 4)) PatchBytes(addr, g_savedMouseBranch, 4);
    }
    if (g_savedCursorRetOk) {
        BYTE* addr = (BYTE*)kGtaCursorRetSite;
        if (Readable(addr, 1)) PatchBytes(addr, &g_savedCursorRet, 1);
    }

    SetD3DCursorVisible(false);
    SetSystemCursorHidden(true);

    const bool nativeMode0 = CallNativeSampCursorMode(0, TRUE);
    if (!nativeMode0)
        SetSampCursorMode(0, TRUE);
    ForceD3DCursorVisible(false);
    g_keysDisabled = false;
    Log("input lock: input-gate OFF (%s SA-MP state, patches restored, pad neutral)",
        nativeMode0 ? "native" : "fallback");
}

static bool Executable(const void* p) {
    MEMORY_BASIC_INFORMATION mbi; if (!VirtualQuery(p, &mbi, sizeof(mbi))) return false;
    DWORD prot = mbi.Protect & 0xFF;
    return prot == PAGE_EXECUTE || prot == PAGE_EXECUTE_READ || prot == PAGE_EXECUTE_READWRITE || prot == PAGE_EXECUTE_WRITECOPY;
}
static bool ProtectRWX(void* a, size_t n, DWORD* o) {
    DWORD op = 0; if (VirtualProtect(a, n, PAGE_EXECUTE_READWRITE, &op)) { *o = op; return true; }
    if (!g_NtProtect) {
        HMODULE ntdll = GetModuleHandleA("ntdll.dll");
        if (ntdll) g_NtProtect = (NtProtectVirtualMemory_t)GetProcAddress(ntdll, "NtProtectVirtualMemory");
    }
    if (g_NtProtect) {
        PVOID b = a; SIZE_T s = n; ULONG old = 0;
        if (g_NtProtect(GetCurrentProcess(), &b, &s, PAGE_EXECUTE_READWRITE, &old) >= 0) { *o = old; return true; }
    }
    return false;
}
static void SyncFromCChat() {
    if (!g_pChat || !Readable(g_pChat, 16)) return;
    unsigned int ps = *(unsigned int*)g_pChat;
    if (ps >= 10 && ps <= 20) g_pageSize = (int)ps;

    g_showStamp = *((unsigned char*)g_pChat + 12) ? 1 : 0;
}
static ImU32 FromSampARGB(DWORD color) {
    unsigned u = (unsigned)color;
    unsigned r = (u >> 16) & 0xFF, g = (u >> 8) & 0xFF, b = u & 0xFF;
    if (!r && !g && !b) return COL_TEXT;
    return IM_COL32(r, g, b, 255);
}
static std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int u8 = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), NULL, 0, NULL, NULL);
    if (u8 <= 0) return {};
    std::string o(u8, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &o[0], u8, NULL, NULL);
    return o;
}

static bool DecodeUtf8At(const unsigned char* p, size_t remaining,
                         unsigned int& cp, size_t& byteCount) {
    cp = 0;
    byteCount = 0;
    if (!p || remaining == 0) return false;
    const unsigned char a = p[0];
    if (a <= 0x7F) { cp = a; byteCount = 1; return true; }
    if (a >= 0xC2 && a <= 0xDF) {
        if (remaining < 2 || (p[1] & 0xC0) != 0x80) return false;
        cp = ((unsigned int)(a & 0x1F) << 6) | (unsigned int)(p[1] & 0x3F);
        byteCount = 2;
        return true;
    }
    if (a >= 0xE0 && a <= 0xEF) {
        if (remaining < 3 || (p[1] & 0xC0) != 0x80 || (p[2] & 0xC0) != 0x80) return false;
        if (a == 0xE0 && p[1] < 0xA0) return false;
        if (a == 0xED && p[1] >= 0xA0) return false;
        cp = ((unsigned int)(a & 0x0F) << 12) |
             ((unsigned int)(p[1] & 0x3F) << 6) | (unsigned int)(p[2] & 0x3F);
        byteCount = 3;
        return true;
    }
    if (a >= 0xF0 && a <= 0xF4) {
        if (remaining < 4 || (p[1] & 0xC0) != 0x80 ||
            (p[2] & 0xC0) != 0x80 || (p[3] & 0xC0) != 0x80) return false;
        if (a == 0xF0 && p[1] < 0x90) return false;
        if (a == 0xF4 && p[1] > 0x8F) return false;
        cp = ((unsigned int)(a & 0x07) << 18) |
             ((unsigned int)(p[1] & 0x3F) << 12) |
             ((unsigned int)(p[2] & 0x3F) << 6) | (unsigned int)(p[3] & 0x3F);
        byteCount = 4;
        return true;
    }
    return false;
}

static bool IsStrictUtf8(const char* src) {
    if (!src) return false;
    const unsigned char* p = (const unsigned char*)src;
    size_t remaining = strlen(src);
    size_t offset = 0;
    while (offset < remaining) {
        unsigned int cp = 0;
        size_t count = 0;
        if (!DecodeUtf8At(p + offset, remaining - offset, cp, count)) return false;
        offset += count;
    }
    return true;
}

static bool PreserveUtf8CodepointInMixedText(unsigned int cp) {
    if (cp >= 0x0080 && cp <= 0x024F) return true;
    if (cp >= 0x0300 && cp <= 0x036F) return true;
    if ((cp >= 0x0590 && cp <= 0x08FF) ||
        (cp >= 0xFB50 && cp <= 0xFDFF) ||
        (cp >= 0xFE70 && cp <= 0xFEFF)) return true;
    if ((cp >= 0x2000 && cp <= 0x206F) || cp == 0x20E3) return true;
    if ((cp >= 0x2600 && cp <= 0x27BF) ||
        (cp >= 0x1F000 && cp <= 0x1FAFF) ||
        (cp >= 0x1FC00 && cp <= 0x1FFFF)) return true;
    if ((cp >= 0xFE00 && cp <= 0xFE0F) ||
        (cp >= 0xE0020 && cp <= 0xE007F) || cp == 0x200D) return true;
    if (cp == 0x00A9 || cp == 0x00AE) return true;
    return false;
}

static std::string GameTextToUtf8(const char* s);

static std::string ToUtf8(const char* src) {
    if (!src || !src[0]) return {};
    if (IsStrictUtf8(src)) return std::string(src);
    return GameTextToUtf8(src);
}

static bool IsRtlChar(unsigned int cp) {
    return (cp >= 0x0590 && cp <= 0x08FF) || (cp >= 0xFB50 && cp <= 0xFDFF) || (cp >= 0xFE70 && cp <= 0xFEFF);
}
static bool IsArabicLetter(unsigned int cp) {
    if (cp >= 0x0621 && cp <= 0x064A) return true;
    if (cp >= 0x0671 && cp <= 0x06D3) return true;
    return false;
}

static bool ConnectsToNext(unsigned int cp) {

    switch (cp) {
    case 0x0622: case 0x0623: case 0x0624: case 0x0625: case 0x0627:
    case 0x0629: case 0x062F: case 0x0630: case 0x0631: case 0x0632:
    case 0x0648: case 0x0621: case 0x0671: case 0x0672: case 0x0673:
    case 0x0675: case 0x0676: case 0x0677: case 0x0678: case 0x0688:
    case 0x0691: case 0x0692: case 0x0693: case 0x0694: case 0x0695:
    case 0x0696: case 0x0697: case 0x0698: case 0x0699: case 0x06C0:
    case 0x06C3: case 0x06C4: case 0x06C5: case 0x06C6: case 0x06C7:
    case 0x06C8: case 0x06C9: case 0x06CA: case 0x06CB: case 0x06CF:
        return false;
    default:
        return IsArabicLetter(cp);
    }
}

struct ArabForm { unsigned int iso, fin, ini, med; };
static ArabForm LookupForm(unsigned int cp) {

    switch (cp) {
    case 0x0621: return {0xFE80,0xFE80,0xFE80,0xFE80};
    case 0x0622: return {0xFE81,0xFE82,0xFE81,0xFE82};
    case 0x0623: return {0xFE83,0xFE84,0xFE83,0xFE84};
    case 0x0624: return {0xFE85,0xFE86,0xFE85,0xFE86};
    case 0x0625: return {0xFE87,0xFE88,0xFE87,0xFE88};
    case 0x0626: return {0xFE89,0xFE8A,0xFE8B,0xFE8C};
    case 0x0627: return {0xFE8D,0xFE8E,0xFE8D,0xFE8E};
    case 0x0628: return {0xFE8F,0xFE90,0xFE91,0xFE92};
    case 0x0629: return {0xFE93,0xFE94,0xFE93,0xFE94};
    case 0x062A: return {0xFE95,0xFE96,0xFE97,0xFE98};
    case 0x062B: return {0xFE99,0xFE9A,0xFE9B,0xFE9C};
    case 0x062C: return {0xFE9D,0xFE9E,0xFE9F,0xFEA0};
    case 0x062D: return {0xFEA1,0xFEA2,0xFEA3,0xFEA4};
    case 0x062E: return {0xFEA5,0xFEA6,0xFEA7,0xFEA8};
    case 0x062F: return {0xFEA9,0xFEAA,0xFEA9,0xFEAA};
    case 0x0630: return {0xFEAB,0xFEAC,0xFEAB,0xFEAC};
    case 0x0631: return {0xFEAD,0xFEAE,0xFEAD,0xFEAE};
    case 0x0632: return {0xFEAF,0xFEB0,0xFEAF,0xFEB0};
    case 0x0633: return {0xFEB1,0xFEB2,0xFEB3,0xFEB4};
    case 0x0634: return {0xFEB5,0xFEB6,0xFEB7,0xFEB8};
    case 0x0635: return {0xFEB9,0xFEBA,0xFEBB,0xFEBC};
    case 0x0636: return {0xFEBD,0xFEBE,0xFEBF,0xFEC0};
    case 0x0637: return {0xFEC1,0xFEC2,0xFEC3,0xFEC4};
    case 0x0638: return {0xFEC5,0xFEC6,0xFEC7,0xFEC8};
    case 0x0639: return {0xFEC9,0xFECA,0xFECB,0xFECC};
    case 0x063A: return {0xFECD,0xFECE,0xFECF,0xFED0};
    case 0x0641: return {0xFED1,0xFED2,0xFED3,0xFED4};
    case 0x0642: return {0xFED5,0xFED6,0xFED7,0xFED8};
    case 0x0643: return {0xFED9,0xFEDA,0xFEDB,0xFEDC};
    case 0x0644: return {0xFEDD,0xFEDE,0xFEDF,0xFEE0};
    case 0x0645: return {0xFEE1,0xFEE2,0xFEE3,0xFEE4};
    case 0x0646: return {0xFEE5,0xFEE6,0xFEE7,0xFEE8};
    case 0x0647: return {0xFEE9,0xFEEA,0xFEEB,0xFEEC};
    case 0x0648: return {0xFEED,0xFEEE,0xFEED,0xFEEE};
    case 0x0649: return {0xFEEF,0xFEF0,0xFEEF,0xFEF0};
    case 0x064A: return {0xFEF1,0xFEF2,0xFEF3,0xFEF4};

    case 0x06A9: return {0xFB8E,0xFB8F,0xFB90,0xFB91};
    case 0x06AF: return {0xFB92,0xFB93,0xFB94,0xFB95};
    case 0x06CC: return {0xFBFC,0xFBFD,0xFBFE,0xFBFF};
    case 0x067E: return {0xFB56,0xFB57,0xFB58,0xFB59};
    case 0x0686: return {0xFB7A,0xFB7B,0xFB7C,0xFB7D};
    case 0x0698: return {0xFB8A,0xFB8B,0xFB8A,0xFB8B};
    default: return {0,0,0,0};
    }
}
static std::string EncodeUtf8Cp(unsigned int cp) {
    std::string out;
    if (cp < 0x80) out.push_back((char)cp);
    else if (cp < 0x800) {
        out.push_back((char)(0xC0 | (cp >> 6)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        if (cp >= 0xD800 && cp <= 0xDFFF) return out;
        out.push_back((char)(0xE0 | (cp >> 12)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    } else if (cp <= 0x10FFFF) {
        out.push_back((char)(0xF0 | (cp >> 18)));
        out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    }
    return out;
}
static std::vector<unsigned int> Utf8ToCps(const std::string& in) {
    std::vector<unsigned int> cps;
    const unsigned char* data = (const unsigned char*)in.data();
    size_t offset = 0;
    while (offset < in.size()) {
        unsigned int cp = 0;
        size_t count = 0;
        if (!DecodeUtf8At(data + offset, in.size() - offset, cp, count)) {

            cps.push_back(0xFFFD);
            ++offset;
            continue;
        }
        if (cp == 0x064A) cp = 0x06CC;
        if (cp == 0x0643) cp = 0x06A9;
        cps.push_back(cp);
        offset += count;
    }
    return cps;
}
static bool FontHasGlyph(unsigned int cp) {
    if (!ImGui::GetCurrentContext()) return false;
    ImFont* font = ImGui::GetFont();
    if (!font || cp > 0xFFFF) return false;
    const ImFontGlyph* g = font->FindGlyphNoFallback((ImWchar)cp);
    return g != nullptr && g != font->FallbackGlyph;
}
static std::string ShapeAndRtlVisual(const std::string& in) {
    std::vector<unsigned int> cps = Utf8ToCps(in);
    if (cps.empty()) return in;

    std::vector<unsigned int> shaped = cps;
    for (size_t i = 0; i < cps.size(); i++) {
        if (!IsArabicLetter(cps[i])) continue;
        bool linkPrev = (i > 0 && IsArabicLetter(cps[i-1]) && ConnectsToNext(cps[i-1]));
        bool linkNext = (i + 1 < cps.size() && IsArabicLetter(cps[i+1]) && ConnectsToNext(cps[i]));
        ArabForm f = LookupForm(cps[i]);
        if (!f.iso) continue;
        unsigned int use = f.iso;
        if (linkPrev && linkNext) use = f.med;
        else if (linkPrev) use = f.fin;
        else if (linkNext) use = f.ini;
        if (FontHasGlyph(use)) shaped[i] = use;
    }

    std::vector<std::vector<unsigned int>> clusters;
    for (size_t i=0; i<shaped.size(); ++i) {
        unsigned int cp=shaped[i];
        const bool isRI = cp >= 0x1F1E6 && cp <= 0x1F1FF;
        const bool previousIsSingleRI = !clusters.empty() && clusters.back().size() == 1 &&
            clusters.back()[0] >= 0x1F1E6 && clusters.back()[0] <= 0x1F1FF;
        bool extend = cp==0x200D || cp==0xFE0F || cp==0xFE0E ||
                      (cp>=0x1F3FB && cp<=0x1F3FF) ||
                      (cp>=0x0300 && cp<=0x036F) ||
                      (cp>=0x1AB0 && cp<=0x1AFF) ||
                      (cp>=0x1DC0 && cp<=0x1DFF) ||
                      (cp>=0x20D0 && cp<=0x20FF) ||
                      (cp>=0xFE20 && cp<=0xFE2F) ||
                      (cp>=0xE0020 && cp<=0xE007F) ||
                      (isRI && previousIsSingleRI) ||
                      (!clusters.empty() && !clusters.back().empty() && clusters.back().back()==0x200D);
        if (extend && !clusters.empty()) clusters.back().push_back(cp);
        else clusters.push_back(std::vector<unsigned int>(1,cp));
    }
    auto strongDir = [](const std::vector<unsigned int>& cl)->int {
        if (cl.empty()) return 0;
        unsigned int cp=cl[0];
        if (IsRtlChar(cp) || (cp>=0xFB50 && cp<=0xFDFF) || (cp>=0xFE70 && cp<=0xFEFF)) return -1;
        if ((cp>='A'&&cp<='Z')||(cp>='a'&&cp<='z')||(cp>='0'&&cp<='9')) return 1;
        return 0;
    };

    int lastStrong=0;
    for(size_t i=0;i<clusters.size();++i) {
        int d=strongDir(clusters[i]);
        if(d) lastStrong=d;
        else if(lastStrong) {
            size_t j=i+1;
            int next=0;
            for(;j<clusters.size();++j) { next=strongDir(clusters[j]); if(next) break; }
            if(next==lastStrong) d=lastStrong;
            else d=lastStrong;
        }
        if(d==-1) {
            size_t j=i+1;
            while(j<clusters.size()) {
                int nd=strongDir(clusters[j]);
                if(nd==1) break;
                ++j;
            }
            std::reverse(clusters.begin()+i,clusters.begin()+j);
            i=j-1;
            lastStrong=-1;
        } else if(d==1) lastStrong=1;
    }
    std::string out;
    for(const auto& cl:clusters) for(unsigned int cp:cl) out+=EncodeUtf8Cp(cp);
    return out;
}

static std::string ReverseRtlRunsUtf8(const std::string& in) {
    return ShapeAndRtlVisual(in);
}

static void ParseToSegs(const char* src, ImU32 base, std::vector<Seg>& out) {
    if (!src) return;
    ImU32 cur = base;
    std::string acc;
    auto flush = [&]() { if (!acc.empty()) { Seg __sg; __sg.col = cur; __sg.text = ReverseRtlRunsUtf8(acc); out.push_back(__sg); acc.clear(); } };
    for (const char* p = src; *p; ) {
        if (p[0] == '{' && strlen(p) >= 8 && p[7] == '}') {
            bool hex = true;
            for (int i = 1; i <= 6; i++) {
                char c = p[i];
                if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) { hex = false; break; }
            }
            if (hex) {
                flush();
                unsigned r = 0, g = 0, b = 0;
                sscanf(p + 1, "%02x%02x%02x", &r, &g, &b);
                cur = IM_COL32(r, g, b, 255);
                p += 8; continue;
            }
        }
        acc.push_back(*p++);
    }
    flush();
}
static int MaxScroll(int total) { int m = total - g_pageSize; return m < 0 ? 0 : m; }
static void ClampScroll() {
    int total; { std::lock_guard<std::mutex> lk(g_mtx); total = (int)g_lines.size(); }
    int mx = MaxScroll(total);
    if (g_scroll > mx) g_scroll = mx;
    if (g_scroll < 0) g_scroll = 0;
}

static const int kMaxLineLen = 72;

static void PushLineRaw(int type, const std::string& txt, const std::string& pre, DWORD textColor, DWORD prefixColor, bool hasStamp, bool fromLocal) {
    Line L;
    L.type = type;
    L.hasStamp = hasStamp;
    L.fromLocal = fromLocal;
    SYSTEMTIME st; GetLocalTime(&st);
    snprintf(L.stamp, sizeof(L.stamp), "[%02d:%02d:%02d]", st.wHour, st.wMinute, st.wSecond);
    if (type & CHAT_TYPE_INFO) L.baseCol = COL_INFO;
    else if (type & CHAT_TYPE_DEBUG) L.baseCol = COL_DEBUG;
    else L.baseCol = COL_TEXT;
    if (textColor) L.baseCol = FromSampARGB(textColor);
    L.nickCol = prefixColor ? FromSampARGB(prefixColor) : L.baseCol;
    if (!pre.empty()) L.nick = pre;
    ParseToSegs(txt.c_str(), L.baseCol, L.segs);
    std::lock_guard<std::mutex> lk(g_mtx);
    g_lines.push_back(L);
    while ((int)g_lines.size() > kMaxLines) g_lines.pop_front();
    if (g_wantForceBottom || L.fromLocal) { g_scroll = 0; g_wantForceBottom = false; }
    else if (g_scroll != 0) {
        g_scroll++;
        int mx = MaxScroll((int)g_lines.size());
        if (g_scroll > mx) g_scroll = mx;
    }
}

static void PushLineUtf8(int type, const std::string& txt, const std::string& pre,
                         DWORD textColor, DWORD prefixColor) {
    if (txt.empty()) return;
    const bool fromLocal = !pre.empty();

    if ((type & CHAT_TYPE_CHAT) && txt.size() > (size_t)kMaxLineLen) {
        size_t hardCut = Utf8SafePrefixLength(txt.c_str(), (size_t)kMaxLineLen);
        if (hardCut == 0) hardCut = (size_t)kMaxLineLen;
        size_t best = hardCut;
        while (best > 0 && best < txt.size() && txt[best] != ' ') --best;

        if (((hardCut - best) > 12) || best == 0) {

            std::string a = txt.substr(0, hardCut);
            std::string b = txt.substr(hardCut);
            PushLineRaw(type, a, pre, textColor, prefixColor, true, fromLocal);
            PushLineRaw(type, b, std::string(), textColor, prefixColor, false, false);
        } else {
            std::string a = txt.substr(0, best);
            std::string b = txt.substr(best + 1);
            PushLineRaw(type, a, pre, textColor, prefixColor, true, fromLocal);
            PushLineRaw(type, b, std::string(), textColor, prefixColor, false, false);
        }
        return;
    }
    PushLineRaw(type, txt, pre, textColor, prefixColor, true, fromLocal);
}

static void PushLine(int type, const char* text, const char* prefix, DWORD textColor, DWORD prefixColor) {
    if (!text || !text[0]) return;
    const std::string pre = ToUtf8(prefix ? prefix : "");
    const std::string txt = ToUtf8(text);
    PushLineUtf8(type, txt, pre, textColor, prefixColor);
}

static std::string GameTextToUtf8(const char* s) {
    if (!s || !s[0]) return std::string();
    if (IsStrictUtf8(s)) return std::string(s);

    const unsigned char* bytes = (const unsigned char*)s;
    const size_t length = strlen(s);
    std::string out;
    out.reserve(length * 2);

    for (size_t i = 0; i < length;) {
        const unsigned char c = bytes[i];
        if (c < 0x80) {

            out.push_back((char)c);
            ++i;
            continue;
        }

        unsigned int cp = 0;
        size_t count = 0;
        if (DecodeUtf8At(bytes + i, length - i, cp, count) &&
            PreserveUtf8CodepointInMixedText(cp)) {
            out.append((const char*)bytes + i, count);
            i += count;
            continue;
        }

        char one = (char)c;
        wchar_t wc = 0;
        int wn = MultiByteToWideChar(1256, 0, &one, 1, &wc, 1);
        if (wn <= 0) wn = MultiByteToWideChar(CP_ACP, 0, &one, 1, &wc, 1);
        if (wn > 0) {
            std::wstring oneWide(1, wc);
            out += WideToUtf8(oneWide);
        } else {
            out += "\xEF\xBF\xBD";
        }
        ++i;
    }
    return out;
}

static void __fastcall Hook_AddEntry(
    void* th,
    void*,
    int type,
    const char* text,
    const char* prefix,
    DWORD textColor,
    DWORD prefixColor
) {
    std::string tu = GameTextToUtf8(text);
    std::string pu = GameTextToUtf8(prefix);

    if (!tu.empty()) {

        PushLineUtf8(type, tu, pu, textColor, prefixColor);
    }

    if (g_origAddEntry) {
        g_origAddEntry(
            th,
            type,
            text,
            prefix,
            textColor,
            prefixColor
        );
    }
}

static bool InstallAddEntry() {
    if (g_aeOk || !g_samp) return g_aeOk;
    BYTE* src = (BYTE*)(g_samp + kOffAddEntry);
    if (!Readable(src, 16) || !Executable(src)) return false;
    if (!(src[0] == 0x55 && (src[1] == 0x56 || src[1] == 0x8B))) return false;
    BYTE* tramp = (BYTE*)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tramp) return false;
    memcpy(tramp, src, 5);
    tramp[5] = 0xE9;
    *(DWORD*)(tramp + 6) = (DWORD)(src + 5) - (DWORD)(tramp + 5) - 5;
    DWORD old = 0;
    if (!ProtectRWX(src, 5, &old)) { VirtualFree(tramp, 0, MEM_RELEASE); return false; }
    src[0] = 0xE9;
    *(DWORD*)(src + 1) = (DWORD)&Hook_AddEntry - (DWORD)src - 5;
    DWORD tmp; VirtualProtect(src, 5, old, &tmp);
    FlushInstructionCache(GetCurrentProcess(), src, 5);
    g_origAddEntry = (AddEntry_t)tramp;
    g_aeOk = true;
    Log("AddEntry OK");
    return true;
}

static SAMPInputR1* GetInputBoxR1();
static void CInput_Close();
static void OpenChatInput();
static void CloseChatInput();

static void DumpCInput(const char* tag, SAMPInputR1* in) {
    if (!in) { Log("%s CInput null", tag); return; }
    Log("%s CInput=%p count=%d enabled=%d def=%p edit=%p",
        tag, in, in->m_nCommandCount, in->m_bEnabled, in->m_pDefaultCommand, in->m_pEditbox);
    int n = in->m_nCommandCount;
    if (n < 0 || n > 144) n = 0;
    for (int i = 0; i < n && i < 12; i++) {
        Log("  cmd[%d]=/%s proc=%p", i, in->m_szCommandName[i], in->m_pCommandProc[i]);
    }
}

static void __fastcall Hook_CInputOpen(void* th, void*) {

    Log("Hook_CInputOpen enter this=%p", th);
    if (!th || !Readable(th, 0x20)) {

        Log("Hook_CInputOpen: invalid this=%p -> safely ignored", th);
        return;
    }
    SAMPInputR1* in = (SAMPInputR1*)th;
    if (Readable(&in->m_bEnabled, 4)) in->m_bEnabled = 0;
    if (Readable(in->m_szInput, 1)) in->m_szInput[0] = 0;
    if (g_ignoreOpenUntil && (LONG)(GetTickCount() - g_ignoreOpenUntil) < 0) {
        Log("Hook_CInputOpen blocked: post-F6 debounce");
        return;
    }
    if ((GetAsyncKeyState(VK_TAB) & 0x8000) || g_hideForTab) {
        Log("Hook_CInputOpen blocked: TAB scoreboard");
        return;
    }
    if (OtherImGuiWantsKeyboard()) {
        Log("Hook_CInputOpen blocked: other ImGui WantCaptureKeyboard");
        return;
    }
    if (!g_cmdOpen) {

        if (GetAsyncKeyState('T') & 0x8000)
            g_suppressOpenTCharUntil = GetTickCount() + 250;
        OpenChatInput();
    }
    Log("Hook_CInputOpen exit chatOpen=%d", g_cmdOpen ? 1 : 0);
}

static bool InstallOpenHook() {
    if (!g_samp || g_openHooked || g_openHookBlocked) return g_openHooked;
    BYTE* src = (BYTE*)(g_samp + kOffCInputOpen);
    if (!Readable(src, 8) || !Executable(src)) {
        Log("Open hook: not ready");
        return false;
    }
    Log("Open@%X bytes %02X %02X %02X %02X %02X", kOffCInputOpen, src[0], src[1], src[2], src[3], src[4]);
    if (src[0] == 0xE9) {
        DWORD rel = *(DWORD*)(src + 1);
        DWORD target = (DWORD)src + 5 + rel;
        if (target == (DWORD)&Hook_CInputOpen) { g_openHooked = true; return true; }
        g_openHookBlocked = true;
        Log("Open hook blocked: foreign JMP at CInput::Open; not safe to chain");
        return false;
    }

    DWORD old = 0;
    if (!ProtectRWX(src, 5, &old)) return false;
    BYTE jmp[5]; jmp[0] = 0xE9;
    DWORD rel = (DWORD)&Hook_CInputOpen - ((DWORD)src + 5);
    memcpy(jmp + 1, &rel, 4);
    memcpy(src, jmp, sizeof(jmp));
    DWORD tmp; VirtualProtect(src, 5, old, &tmp);
    FlushInstructionCache(GetCurrentProcess(), src, 5);
    g_openHooked = true;
    Log("Open hook installed (guarded redirect; original body is never called)");

    {
        BYTE* ec = (BYTE*)(g_samp + kOffCInputEnableCursor);
        if (Readable(ec, 1) && Executable(ec) && ec[0] != 0xC3) {
            DWORD oldp = 0, tmp = 0;
            if (VirtualProtect(ec, 1, PAGE_EXECUTE_READWRITE, &oldp)) {
                *ec = 0xC3;
                VirtualProtect(ec, 1, oldp, &tmp);
                FlushInstructionCache(GetCurrentProcess(), ec, 1);
                Log("CInput::EnableCursor patched to RET at %p", ec);
            }
        }
    }
    SAMPInputR1* in = GetInputBoxR1();
    if (in) {
        DumpCInput("init", in);
        in->m_bEnabled = 0;
        in->m_szInput[0] = 0;
    }
    return true;
}

static void __fastcall Hook_CChatDraw(void* , void*) {

}

static bool g_drawHooked = false;
static void PatchStockChatDraw() {
    if (!g_samp || g_drawHooked) return;

    BYTE* src = (BYTE*)(g_samp + kOffCChatDraw);
    if (Readable(src, 8) && Executable(src)) {
        BYTE* tramp = (BYTE*)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (tramp) {
            memcpy(tramp, src, 5);
            tramp[5] = 0xE9;
            *(DWORD*)(tramp + 6) = (DWORD)(src + 5) - (DWORD)(tramp + 5) - 5;
            DWORD old = 0;
            if (ProtectRWX(src, 5, &old)) {
                src[0] = 0xE9;
                *(DWORD*)(src + 1) = (DWORD)&Hook_CChatDraw - (DWORD)src - 5;
                DWORD tmp; VirtualProtect(src, 5, old, &tmp);
                FlushInstructionCache(GetCurrentProcess(), src, 5);
                g_drawHooked = true;
                Log("CChat::Draw hooked -> empty (stock chat hidden)");
            }
        }
    }

    BYTE* p = (BYTE*)(g_samp + kOffSkipChatDraw);
    DWORD old = 0;
    if (Readable(p, 1) && VirtualProtect(p, 1, PAGE_EXECUTE_READWRITE, &old)) {
        if (*p == 0x74 || *p == 0x75) { *p = 0xEB; Log("skip-draw JE patched"); }
        VirtualProtect(p, 1, old, &old);
    }
}

static void ResolveChat() {
    if (!g_samp || g_pChat) return;
    if (!Readable((void*)(g_samp + kOffChatInfo), 4)) return;
    void* p = *(void**)(g_samp + kOffChatInfo);
    if (p && Readable(p, 0x10)) { g_pChat = p; SyncFromCChat(); }
}

static void InitGameDir() {
    g_gameDir[0] = 0;
    if (!g_self) return;
    if (!GetModuleFileNameA(g_self, g_gameDir, MAX_PATH)) {
        g_gameDir[0] = 0;
        return;
    }
    char* slash = strrchr(g_gameDir, '\\');
    if (slash) *(slash + 1) = 0;
}

static bool FontInChat(const char* name, char* out, size_t outSize) {
    if (!name || !name[0] || !out || outSize == 0 || !g_gameDir[0]) return false;
    const int written = snprintf(out, outSize, "%sfonts\\chat\\%s", g_gameDir, name);
    return written > 0 && (size_t)written < outSize && FileExists(out);
}
static bool AddEmbeddedFont(ImFontAtlas* atlas, const char* name, float px,
                            const ImFontConfig& sourceConfig, const ImWchar* ranges) {
    if (!atlas || !g_self || !name || !name[0]) return false;
    HRSRC resource = FindResourceA(g_self, name, RT_RCDATA);
    if (!resource) return false;
    const DWORD dataSize = SizeofResource(g_self, resource);
    HGLOBAL loaded = LoadResource(g_self, resource);
    const BYTE* data = loaded ? (const BYTE*)LockResource(loaded) : nullptr;
    if (!data || dataSize == 0 || dataSize > (DWORD)INT_MAX) return false;
    ImFontConfig config = sourceConfig;
    config.SizePixels = px;
    config.FontDataOwnedByAtlas = false;
    return atlas->AddFontFromMemoryTTF((void*)data, (int)dataSize, px, &config, ranges) != nullptr;
}
static void LoadFonts() {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.MouseDrawCursor = false;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    const float px = g_fontPx;

    static const ImWchar ranges_latin[] = { 0x0020, 0x00FF, 0x0400, 0x04FF, 0 };
    static const ImWchar ranges_fa[] = {
        0x0600, 0x06FF, 0x0750, 0x077F, 0x08A0, 0x08FF,
        0xFB50, 0xFDFF, 0xFE70, 0xFEFF, 0
    };
    static const ImWchar ranges_pres[] = { 0xFB50, 0xFDFF, 0xFE70, 0xFEFF, 0 };

    char path[MAX_PATH];
    ImFontConfig cfg;
    cfg.OversampleH = 2;
    cfg.OversampleV = 1;
    cfg.PixelSnapH = true;
    cfg.SizePixels = px;

    // Preserve the original font selection order: Arial first, then the
    // configured chat font. Embedded fonts remain the self-contained fallback.
    bool base = false;
    if (FontInChat("Arial.ttf", path, sizeof(path)))
        base = io.Fonts->AddFontFromFileTTF(path, px, &cfg, ranges_latin) != nullptr;
    if (!base && FontInChat(g_baseFont, path, sizeof(path)))
        base = io.Fonts->AddFontFromFileTTF(path, px, &cfg, ranges_latin) != nullptr;
    if (!base)
        base = AddEmbeddedFont(io.Fonts, g_baseFont, px, cfg, ranges_latin);
    if (!base && _stricmp(g_baseFont, "Inter-Medium.ttf") != 0)
        base = AddEmbeddedFont(io.Fonts, "Inter-Medium.ttf", px, cfg, ranges_latin);
    if (!base)
        io.Fonts->AddFontDefault(&cfg);

    // Match the original Persian merge order (IRANSansX, configured font,
    // then FA.ttf), before trying the font bundled inside the ASI.
    bool faOk = false;
    const char* tryExternalPersian[] = { "IRANSansX.ttf", g_persianFont, "FA.ttf", nullptr };
    for (int i = 0; tryExternalPersian[i]; ++i) {
        if (i > 0 && _stricmp(tryExternalPersian[i], tryExternalPersian[i - 1]) == 0)
            continue;
        if (!FontInChat(tryExternalPersian[i], path, sizeof(path))) continue;

        ImFontConfig merge = cfg;
        merge.MergeMode = true;
        merge.SizePixels = px;
        merge.GlyphOffset.y = 0.0f;
        if (io.Fonts->AddFontFromFileTTF(path, px, &merge, ranges_fa)) {
            faOk = true;
            break;
        }
    }

    if (!faOk) {
        const char* tryEmbeddedPersian[] = { g_persianFont, "Vazirmatn-Medium.ttf", nullptr };
        for (int i = 0; tryEmbeddedPersian[i]; ++i) {
            if (i > 0 && _stricmp(tryEmbeddedPersian[i], tryEmbeddedPersian[i - 1]) == 0)
                continue;
            ImFontConfig merge = cfg;
            merge.MergeMode = true;
            merge.GlyphOffset.y = 0.0f;
            if (AddEmbeddedFont(io.Fonts, tryEmbeddedPersian[i], px, merge, ranges_fa)) {
                faOk = true;
                break;
            }
        }
    }

    // Keep the original extra presentation-form merge when FA.ttf is installed.
    if (FontInChat("FA.ttf", path, sizeof(path))) {
        ImFontConfig presentation = cfg;
        presentation.MergeMode = true;
        io.Fonts->AddFontFromFileTTF(path, px, &presentation, ranges_pres);
    } else if (_stricmp(g_persianFont, "Vazirmatn-Medium.ttf") != 0) {
        ImFontConfig presentation = cfg;
        presentation.MergeMode = true;
        AddEmbeddedFont(io.Fonts, "Vazirmatn-Medium.ttf", px, presentation, ranges_pres);
    }

    io.Fonts->Build();
    ImFont* font = io.Fonts->Fonts.empty() ? nullptr : io.Fonts->Fonts[0];
    if (font) {
        const float glyphHeight = font->CalcTextSizeA(px, FLT_MAX, 0.0f, "Y").y;
        if (glyphHeight > 1.0f) font->Scale = px / glyphHeight;
        g_lineH = px + 1.0f;
        g_timeW = font->CalcTextSizeA(px, FLT_MAX, 0.0f, "[19:58:34]").x;
    }
}
static void ApplyChatFontByIndex(int idx) {
    if (idx < 0 || idx >= (int)g_chatFonts.size()) return;
    strncpy(g_baseFont, g_chatFonts[idx].c_str(), sizeof(g_baseFont) - 1);
    g_fontNeedReload = true;
    char msg[128]; snprintf(msg, sizeof(msg), "font: %s", g_baseFont);
    PushLine(CHAT_TYPE_INFO, msg, nullptr, 0, 0);
}
static void ListFontsToChat() {
    PushLine(CHAT_TYPE_INFO, "Embedded fonts:", nullptr, 0, 0);
    for (size_t i = 0; i < g_chatFonts.size(); i++) {
        char line[128];
        snprintf(line, sizeof(line), "  %d) %s%s", (int)i + 1, g_chatFonts[i].c_str(),
                 _stricmp(g_chatFonts[i].c_str(), g_baseFont) == 0 ? " [active]" : "");
        PushLine(CHAT_TYPE_DEBUG, line, nullptr, 0, 0);
    }
}
static void HandleChatFontCmd(const char* args) {
    if (!args || !args[0]) { ListFontsToChat(); return; }
    if (args[0] >= '0' && args[0] <= '9') {
        int n = atoi(args);
        if (n >= 1 && n <= (int)g_chatFonts.size()) { ApplyChatFontByIndex(n - 1); return; }
    }
    for (size_t i = 0; i < g_chatFonts.size(); i++)
        if (_stricmp(g_chatFonts[i].c_str(), args) == 0 || strstr(g_chatFonts[i].c_str(), args)) {
            ApplyChatFontByIndex((int)i); return;
        }
    PushLine(CHAT_TYPE_INFO, "font not found", nullptr, 0, 0);
}
static bool TryConsumeChatFont(const char* text) {
    if (!text) return false;
    while (*text == ' ') text++;
    if (_strnicmp(text, "/chatfont", 9) != 0) return false;
    const char* a = text + 9; while (*a == ' ') a++;
    HandleChatFontCmd(a);
    g_wantForceBottom = true; g_scroll = 0;
    return true;
}
extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
static void ClearInput() {
    g_inputLen = 0; g_inputBuf[0] = 0;
}

static SAMPInputR1* GetInputBoxR1() {
    if (!g_samp) return nullptr;
    void** pp = (void**)(g_samp + kOffInputBox);
    if (!Readable(pp, 4) || !*pp) return nullptr;
    if (!Readable(*pp, sizeof(SAMPInputR1))) return nullptr;
    return (SAMPInputR1*)*pp;
}

static void CInput_Close() {
    SAMPInputR1* in = GetInputBoxR1();
    if (!in) { Log("CInput_Close skipped: input object unavailable"); return; }

    if (!in->m_bEnabled) {
        in->m_szInput[0] = 0;
        Log("CInput_Close skipped: already disabled");
        return;
    }
    typedef void (__thiscall* Fn)(void*);
    Fn fn = (Fn)(g_samp + kOffCInputClose);
    if (Executable((void*)fn)) { Log("CInput_Close call in=%p fn=%p", in, fn); fn(in); }
    else Log("CInput_Close skipped: invalid function=%p", fn);
    in->m_bEnabled = 0;
    in->m_szInput[0] = 0;
}

static void CInput_EnableCursor() {

    Log("CInput_EnableCursor suppressed (ImChat owns input UI)");
}

static const DWORD kOffCGamePtr = 0x21A10C;
static const DWORD kOffCGameCursorMode = 0x55;
static const DWORD kOffSetCursorMode = 0x9BD30;
static const DWORD kOffProcessInputEnabling = 0x9BC10;

static void* GetSampGame() {
    if (!g_samp) return nullptr;
    void** pp = (void**)(g_samp + kOffCGamePtr);
    if (!Readable(pp, 4) || !*pp) return nullptr;

    if (!Readable(*pp, kOffCGameCursorMode + sizeof(int))) return nullptr;
    return *pp;
}

static void SetSampCursorMode(int mode, BOOL hideImmediately) {

    (void)hideImmediately;
    if (mode != 0 && mode != 3) return;
    void* game = GetSampGame();
    if (!game) {
        Log("CGame cursor fallback skipped: pointer/layout unavailable");
        return;
    }
    BYTE* cursorMode = (BYTE*)game + kOffCGameCursorMode;
    if (!Readable(cursorMode, sizeof(int))) {
        Log("CGame cursor fallback skipped: m_nCursorMode unreadable");
        return;
    }
    const int previous = *(int*)cursorMode;
    if (previous != mode) {
        *(int*)cursorMode = mode;
        Log("CGame cursor fallback: m_nCursorMode %d -> %d", previous, mode);
    }
}

typedef void (__thiscall* SampSetCursorMode_t)(void* game, int mode, BOOL hideImmediately);
static bool CallNativeSampCursorMode(int mode, BOOL hideImmediately) {
    if (mode != 0 && mode != 3) return false;
    void* game = GetSampGame();
    void* fn = g_samp ? (void*)(g_samp + kOffSetCursorMode) : nullptr;
    if (!game || !fn || !Executable(fn)) {
        Log("native SA-MP CGame::SetCursorMode unavailable mode=%d game=%p fn=%p",
            mode, game, fn);
        return false;
    }

    BYTE* cursorMode = (BYTE*)game + kOffCGameCursorMode;
    if (!Readable(cursorMode, sizeof(int))) {
        Log("native SA-MP cursor mode refused: m_nCursorMode unreadable game=%p", game);
        return false;
    }
    const int currentMode = *(int*)cursorMode;
    if (currentMode < 0 || currentMode > 4) {
        Log("native SA-MP cursor mode refused: invalid m_nCursorMode=%d game=%p",
            currentMode, game);
        return false;
    }

    Log("native SA-MP CGame::SetCursorMode begin mode=%d current=%d game=%p fn=%p",
        mode, currentMode, game, fn);
    ((SampSetCursorMode_t)fn)(game, mode, hideImmediately);

    const int resultMode = *(int*)cursorMode;
    Log("native SA-MP CGame::SetCursorMode end requested=%d m_nCursorMode=%d",
        mode, resultMode);
    return resultMode == mode;
}

static void SampProcessInputEnabling() {
    void* game = GetSampGame();
    if (!game) return;
    typedef void (__thiscall* Fn)(void*);
    Fn fn = (Fn)(g_samp + kOffProcessInputEnabling);
    if (Executable((void*)fn)) fn(game);
}

static void CInput_Send(const char* ansi) {
    SAMPInputR1* in = GetInputBoxR1();
    if (!in || !ansi) return;
    typedef void (__thiscall* Fn)(void*, const char*);
    Fn fn = (Fn)(g_samp + kOffCInputSend);
    if (Executable((void*)fn)) fn(in, ansi);
}

static void CInput_ProcessInput() {
    SAMPInputR1* in = GetInputBoxR1();
    if (!in) return;
    typedef void (__thiscall* Fn)(void*);
    Fn fn = (Fn)(g_samp + kOffCInputProcess);
    if (Executable((void*)fn)) fn(in);
}

static void RecallAdd(const char* s) {
    if (!s || !s[0]) return;
    for (int i = 9; i > 0; i--) memcpy(g_recall[i], g_recall[i - 1], 129);
    strncpy(g_recall[0], s, 128);
    g_recall[0][128] = 0;
    if (g_recallTotal < 10) g_recallTotal++;
    g_recallAt = -1;
}

static void RecallUp() {
    if (g_recallTotal <= 0) return;
    if (g_recallAt == -1) {
        strncpy(g_recallSaved, g_inputBuf, 128);
        g_recallSaved[128] = 0;
    }
    if (g_recallAt < g_recallTotal - 1) g_recallAt++;
    strncpy(g_inputBuf, g_recall[g_recallAt], sizeof(g_inputBuf) - 1);
    g_inputBuf[sizeof(g_inputBuf) - 1] = 0;
    g_inputLen = (int)strlen(g_inputBuf);
}

static void RecallDown() {
    if (g_recallAt < 0) return;
    g_recallAt--;
    if (g_recallAt >= 0) {
        strncpy(g_inputBuf, g_recall[g_recallAt], sizeof(g_inputBuf) - 1);
    } else {
        strncpy(g_inputBuf, g_recallSaved, sizeof(g_inputBuf) - 1);
    }
    g_inputBuf[sizeof(g_inputBuf) - 1] = 0;
    g_inputLen = (int)strlen(g_inputBuf);
}

static void ApplyHudForChatMode() {
    BYTE* hud = (BYTE*)0xBA6769;
    if (!Readable(hud, 1)) return;
    if (g_chatMode == MODE_OFF) {
        if (!g_hudForcedOff) {
            g_hudPrev = *hud;
            g_hudForcedOff = true;
        }
        *hud = 0;
    } else {
        if (g_hudForcedOff) {
            *hud = g_hudPrev ? g_hudPrev : 1;
            g_hudForcedOff = false;
        }
    }
}

static void HandleF7Cycle() {

    if ((GetAsyncKeyState(VK_TAB) & 0x8000) || g_hideForTab) {
        Log("F7 ignored: TAB scoreboard active");
        return;
    }
    g_chatMode = g_chatMode - 1;
    if (g_chatMode < MODE_OFF) g_chatMode = MODE_FULL;
    ApplyHudForChatMode();
    if (g_chatMode == MODE_FULL) Log("F7 -> FULL (shadow + HUD)");
    else if (g_chatMode == MODE_LIGHT) Log("F7 -> LIGHT (no shadow + HUD)");
    else Log("F7 -> OFF (chat + HUD hidden)");
}

static void OpenChatInput() {
    SetCrashStage("OpenChatInput:begin");
    if (g_cmdOpen) { Log("OpenChatInput ignored: already open (idempotent)"); return; }
    if ((GetAsyncKeyState(VK_TAB) & 0x8000) || g_hideForTab) {
        Log("OpenChatInput blocked: TAB scoreboard");
        return;
    }
    if (OtherImGuiWantsKeyboard()) {
        Log("OpenChatInput blocked: other ImGui capture");
        return;
    }
    Log("OpenChatInput begin thread=%lu (fresh empty input)", GetCurrentThreadId());

    g_inputTextActive = false;
    g_inputCursorBytePos = (int)strlen(g_inputBuf);
    g_focusInput = true;
    g_cmdOpen = true;

    MarkKeysForReleaseGate();

    FlushHeldKeyboardKeys();

    g_focusInput = true;
    g_recallAt = -1;
    ClipCursor(NULL);
    ReleaseCapture();
    SetCrashStage("OpenChatInput:DisableGameKeys");

    if (g_samp && g_openHooked) {
        BYTE* src = (BYTE*)(g_samp + kOffCInputOpen);
        if (Readable(src, 5)) {
            bool ours = false;
            if (src[0] == 0xE9) {
                const DWORD target = (DWORD)src + 5 + *(DWORD*)(src + 1);
                ours = target == (DWORD)&Hook_CInputOpen;
                if (!ours) {
                    g_openHooked = false;
                    g_openHookBlocked = true;
                    Log("OpenChatInput: foreign CInput::Open JMP detected; refusing unsafe chain");
                }
            } else {
                Log("OpenChatInput: CInput::Open entry changed — restoring guarded hook");
                g_openHooked = false;
                InstallOpenHook();
            }
        }
    }
    DisableGameKeys();
    POINT cursorStart;
    if (GetCursorPos(&cursorStart))
        UpdateNativeD3DCursorFromScreen(cursorStart);
    ForceD3DCursorVisible(true);
    SetSystemCursorHidden(false);
    Log("OpenChatInput game-key lock applied; D3D cursor mode 3 active");
    SAMPInputR1* in = GetInputBoxR1();
    if (in && in->m_pDevice) {
        Log("cursor device check: render D3D=%p SA-MP CInput D3D=%p selected=%p match=%d",
            g_dev, in->m_pDevice, GetChatCursorDevice(), in->m_pDevice == g_dev ? 1 : 0);
    }
    if (in && Readable(in, 0x20)) {
        if (Readable(&in->m_bEnabled, 4)) in->m_bEnabled = 0;
        if (Readable(in->m_szInput, 1)) in->m_szInput[0] = 0;
        Log("OpenChatInput complete CInput=%p cmds=%d ourBuf=[%s]",
            in, in->m_nCommandCount, g_inputBuf);
    } else Log("OpenChatInput complete without CInput object");
    SetCrashStage("idle");
}

static void CloseChatInput() {
    SetCrashStage("CloseChatInput:begin");
    if (!g_cmdOpen) { Log("CloseChatInput ignored: already closed (idempotent)"); return; }
    Log("CloseChatInput begin bufLen=%d", g_inputLen);
    RefreshKeysForReleaseGate();
    g_cmdOpen = false;
    g_cursorRestorePending = false;
    g_cursorRestorePosValid = false;

    g_focusInput = false;

    g_emojiPickerOpen = false;
    g_emojiButtonPressed = false;
    if (!g_lastSelectedEmojiName.empty()) {
        RememberTwemoji(g_lastSelectedEmojiName);
        g_lastSelectedEmojiName.clear();
    }
    CInput_Close();
    SAMPInputR1* in = GetInputBoxR1();
    if (in) { in->m_bEnabled = 0; in->m_szInput[0] = 0; }
    ZeroGtaControllerState();

    CapturePhysicalKeysForReleaseGate();
    g_gateActive = true;
    g_gateQuietFrames = 0;
    if (DisableKeyboardPollCall()) g_keysDisabled = true;
    const bool nativeGateMode = CallNativeSampCursorMode(3, TRUE);
    if (!nativeGateMode) SetSampCursorMode(3, TRUE);
    ApplyMouseProcessDisable();
    ZeroGtaControllerState();

    ClipCursor(NULL);
    SetSystemCursorHidden(true);
    ForceD3DCursorVisible(false);
    Log("CloseChatInput: release gate armed (quiet frames=%d)", kGateQuietFrames);
    Log("CloseChatInput complete (text preserved len=%d) gate=%d keysDisabled=%d",
        g_inputLen, g_gateActive ? 1 : 0, g_keysDisabled ? 1 : 0);
    SetCrashStage("idle");
}

static void SubmitChatInput() {
    SetCrashStage("SubmitChatInput:begin");
    Log("SubmitChatInput begin bytes=%u", (unsigned)strlen(g_inputBuf));
    if (!g_inputBuf[0]) {

        CloseChatInput();
        return;
    }
    char tryBuf[256];
    strncpy(tryBuf, g_inputBuf, sizeof(tryBuf) - 1);
    tryBuf[sizeof(tryBuf) - 1] = 0;
    if (TryConsumeChatFont(tryBuf)) {
        ClearInput();
        CloseChatInput();
        return;
    }

    char wire[kSampChatMaxBytes + 1];
    memset(wire, 0, sizeof(wire));
    const size_t wireLen = Utf8SafePrefixLength(g_inputBuf, kSampChatMaxBytes);
    memcpy(wire, g_inputBuf, wireLen);
    wire[wireLen] = 0;
    Log("send wire=UTF8 len=%d", (int)strlen(wire));
    RecallAdd(g_inputBuf);

    SAMPInputR1* in = GetInputBoxR1();
    if (!in) {
        Log("no CInput");
        CloseChatInput();
        return;
    }
    memset(in->m_szInput, 0, sizeof(in->m_szInput));
    strncpy(in->m_szInput, wire, kSampChatMaxBytes);
    in->m_bEnabled = 0;

    typedef void (__cdecl* CmdProc)(char*);

    auto findLocalCmd = [&](const char* name) -> CmdProc {
        int n = in->m_nCommandCount;
        if (n < 0 || n > 144) n = 0;
        for (int i = 0; i < n; i++) {
            if (_stricmp(in->m_szCommandName[i], name) == 0)
                return (CmdProc)in->m_pCommandProc[i];
        }
        return nullptr;
    };

    auto findDefaultCmd = [&]() -> CmdProc {
        if (in->m_pDefaultCommand && Readable(in->m_pDefaultCommand, 1))
            return (CmdProc)in->m_pDefaultCommand;
        BYTE* base = (BYTE*)in;
        DWORD s0 = g_samp + 0x1000;
        DWORD s1 = g_samp + 0x300000;
        for (int off : {0x1AF8, 0x1AF4, 0x1AF0, 0x1AEC, 0x1AFC, 0x1B00}) {
            if (!Readable(base + off, 4)) continue;
            DWORD v = *(DWORD*)(base + off);
            if (v >= s0 && v < s1 && Readable((void*)v, 4)) {
                Log("defaultCmd slot off=0x%X ptr=%08X", off, v);
                return (CmdProc)v;
            }
        }
        for (int off = 0x14C0; off < 0x1C00; off += 4) {
            if (!Readable(base + off, 4)) break;
            DWORD v = *(DWORD*)(base + off);
            if (v < s0 || v >= s1) continue;
            BYTE* f = (BYTE*)v;
            if (!Readable(f, 3)) continue;
            if (f[0] == 0x55 || f[0] == 0x56 || f[0] == 0x53 || f[0] == 0x6A) {
                Log("defaultCmd scan off=0x%X ptr=%08X", off, v);
                return (CmdProc)v;
            }
        }
        return nullptr;
    };

    memset(in->m_szInput, 0, sizeof(in->m_szInput));
    strncpy(in->m_szInput, wire, 128);
    in->m_szInput[kSampChatMaxBytes] = 0;

    if (wire[0] != '/') {
        CmdProc def = findDefaultCmd();
        if (def) {
            def(wire);
            Log("chat defaultCmd ok");
        } else {
            in->m_bEnabled = 1;
            CInput_ProcessInput();
            in->m_bEnabled = 0;
            Log("chat ProcessInput fallback");
        }
    } else {

        char name[64]; int ni = 0;
        const char* args = wire + 1;
        bool nameAscii = true;
        while (*args && *args != ' ' && ni < 63) {
            unsigned char ch = (unsigned char)*args++;
            if (ch >= 0x80) nameAscii = false;
            name[ni++] = (char)tolower(ch);
        }
        name[ni] = 0;
        while (*args == ' ') args++;

        CmdProc handler = nullptr;
        if (nameAscii && name[0]) {
            handler = findLocalCmd(name);
            if (!handler) {
                typedef CmdProc (__thiscall* GetHandler_t)(void*, const char*);
                GetHandler_t getH = (GetHandler_t)(g_samp + 0x65A70);
                if (Readable((void*)getH, 4))
                    handler = getH(in, name);
            }
        }
        if (handler) {
            handler((char*)args);
            Log("local cmd /%s [%s]", name, args);
        } else if (nameAscii) {

            CInput_Send(wire);
            Log("server cmd Send [%s]", wire);
        } else {

            CmdProc def = findDefaultCmd();
            if (def) {
                def(wire);
                Log("non-ascii / treated as chat");
            } else {
                Log("non-ascii / ignored (no defaultCmd)");
            }
        }
    }

    in->m_bEnabled = 0;
    in->m_szInput[0] = 0;
    g_wantForceBottom = true;
    g_scroll = 0;

    ClearInput();
    CloseChatInput();
    SetCrashStage("idle");
}

static LRESULT CALLBACK WndHook(HWND h, UINT m, WPARAM w, LPARAM l) {

    if ((m == WM_KEYDOWN || m == WM_SYSKEYDOWN) && w > 0 && w < 256 &&
        (g_cmdOpen || g_gateActive)) {
        g_gateUntilRelease[(int)w] = true;
        g_gateActive = true;
        g_gateQuietFrames = 0;
    }
    if (g_cmdOpen || g_gateActive) {
        int mouseVk = 0;
        if (m == WM_LBUTTONDOWN) mouseVk = VK_LBUTTON;
        else if (m == WM_RBUTTONDOWN) mouseVk = VK_RBUTTON;
        else if (m == WM_MBUTTONDOWN) mouseVk = VK_MBUTTON;
        else if (m == WM_XBUTTONDOWN)
            mouseVk = (HIWORD(w) == XBUTTON1) ? VK_XBUTTON1 : VK_XBUTTON2;
        if (mouseVk) {
            g_gateUntilRelease[mouseVk] = true;
            g_gateActive = true;
            g_gateQuietFrames = 0;
        }
    }

    if (m == WM_INPUTLANGCHANGE) {
        g_pendingSurrogate = 0;
        g_suppressLayoutYDiaeresisUntil = GetTickCount() + 500;
    }

    if ((m == WM_CHAR || m == WM_SYSCHAR || m == WM_IME_CHAR) &&
        g_suppressOpenTCharUntil &&
        (LONG)(GetTickCount() - g_suppressOpenTCharUntil) <= 0) {
        const UINT scan = (UINT)((l >> 16) & 0xFF);
        if (scan == 0x14) {
            g_suppressOpenTCharUntil = 0;
            return 0;
        }
    }

    const bool isCharacterMessage = (m == WM_CHAR || m == WM_IME_CHAR ||
        m == WM_UNICHAR || m == WM_DEADCHAR);
    if (isCharacterMessage && w == 0x00DD &&
        g_suppressLayoutYDiaeresisUntil &&
        (LONG)(GetTickCount() - g_suppressLayoutYDiaeresisUntil) <= 0) {
        g_suppressLayoutYDiaeresisUntil = 0;
        return 0;
    }
    if (isCharacterMessage && g_suppressLayoutYDiaeresisUntil &&
        (LONG)(GetTickCount() - g_suppressLayoutYDiaeresisUntil) > 0)
        g_suppressLayoutYDiaeresisUntil = 0;
    if (m == WM_KEYDOWN && w == VK_F5) g_hideForF5 = true;
    if (m == WM_KEYUP && w == VK_F5) g_hideForF5 = false;
    if (m == WM_KEYUP && w == VK_F6) {
        if ((GetAsyncKeyState(VK_F6) & 0x8000) == 0) g_f6Down = false;
    }
    if (m == WM_KEYUP && w == 'T') {
        if ((GetAsyncKeyState('T') & 0x8000) == 0) g_tDown = false;
    }

    if (m == WM_KEYDOWN && (w == VK_LWIN || w == VK_RWIN || w == VK_APPS))
        g_emojiPickerGraceUntil = GetTickCount() + 5000;
    if (m == WM_KEYDOWN && w == VK_OEM_PERIOD &&
        ((GetAsyncKeyState(VK_LWIN) & 0x8000) || (GetAsyncKeyState(VK_RWIN) & 0x8000)))
        g_emojiPickerGraceUntil = GetTickCount() + 8000;
    if (m == WM_ACTIVATE || m == WM_ACTIVATEAPP ||
        m == WM_SETFOCUS || m == WM_KILLFOCUS) {
        const bool active = (m == WM_ACTIVATE)
            ? (LOWORD(w) != WA_INACTIVE)
            : (m == WM_ACTIVATEAPP)
                ? (w != FALSE)
                : (m == WM_KILLFOCUS ? false : true);
        ClipCursor(NULL);
        if (!active) {
            if (g_cmdOpen) {
                POINT saved;
                bool haveSaved = g_nativeCursorPosValid;
                if (haveSaved) saved = g_nativeCursorScreenPos;
                else haveSaved = GetCursorPos(&saved) != FALSE;
                if (haveSaved) { g_cursorRestorePos = saved; g_cursorRestorePosValid = true; }
                g_cursorRestorePending = true;
            }
            g_nativeCursorPosValid = false;
            SetSystemCursorHidden(false);
            ForceD3DCursorVisible(false);
            ReleaseCapture();
            TwemojiLog("FOCUS LOST: chatOpen=%d saved=%d", g_cmdOpen ? 1 : 0, g_cursorRestorePosValid ? 1 : 0);
        } else if (g_cmdOpen) {
            g_cursorRestorePending = true;
            SetSystemCursorHidden(false);
            ReleaseCapture();
            TwemojiLog("FOCUS RESTORE PENDING");
        } else {
            SetSystemCursorHidden(true);
            ForceD3DCursorVisible(false);
        }
    }

    const bool tabScoreboard = (GetAsyncKeyState(VK_TAB) & 0x8000) != 0;
    if (tabScoreboard) g_hideForTab = true;

    const bool otherOverlayCapturesKeyboard = OtherImGuiWantsKeyboard();
    const bool otherOverlayCapturesMouse = OtherImGuiWantsMouse();
    const bool imchatOwnsUi = g_cmdOpen;

    if (m == WM_KEYDOWN && w == VK_F6) {
        if (g_f6Down) return 0;
        g_f6Down = true;
        if (tabScoreboard || g_hideForTab) {
            Log("WndHook F6 ignored: scoreboard active");
            return 0;
        }
    }

    if (m == WM_KEYDOWN && !g_cmdOpen && !otherOverlayCapturesKeyboard) {
        const UINT scan = (UINT)((l >> 16) & 0xFF);
        const bool physicalT = ((scan == 0x14) || (w == 0x54 && scan == 0)) && !g_tDown;
        if (physicalT || w == VK_F6) {
            if (physicalT) g_tDown = true;
            if (tabScoreboard || g_hideForTab || g_hideForF5) {
                Log("WndHook chat opener ignored: scoreboard/hidden");
                return 0;
            }
            if (physicalT) {
                Log("WndHook physical T -> open chat (scan=%02X)", scan);
                g_suppressOpenTCharUntil = GetTickCount() + 250;
            } else {
                if (g_ignoreOpenUntil && (LONG)(GetTickCount() - g_ignoreOpenUntil) < 0) return 0;
                Log("WndHook F6 -> open chat");
            }
            CInput_Close();
            SAMPInputR1* in = GetInputBoxR1();
            if (in) { in->m_bEnabled = 0; in->m_szInput[0] = 0; }
            OpenChatInput();
            return 0;
        }
    }

    if (g_cmdOpen && (m == WM_LBUTTONDOWN || m == WM_LBUTTONUP)) {
        const float mx=(float)(short)LOWORD(l), my=(float)(short)HIWORD(l);
        const bool inButton=mx>=g_emojiButtonLeft&&mx<=g_emojiButtonRight&&my>=g_emojiButtonTop&&my<=g_emojiButtonBottom;
        if(m==WM_LBUTTONDOWN&&inButton){g_emojiButtonPressed=true;return 0;}
        if(m==WM_LBUTTONUP&&g_emojiButtonPressed){
            g_emojiButtonPressed=false;
            if(inButton){
                if (!g_emojiPickerOpen) {
                    g_emojiPickerCursorBytePos = g_inputCursorBytePos;
                    g_emojiPickerSelectionStart = g_inputSelectionStart;
                    g_emojiPickerSelectionEnd = g_inputSelectionEnd;
                    g_emojiPickerCursorSnapshotValid = true;
                    g_inputCursorOverrideBytePos = g_emojiPickerCursorBytePos;
                    g_inputSelectionRestoreStart = g_emojiPickerSelectionStart;
                    g_inputSelectionRestoreEnd = g_emojiPickerSelectionEnd;
                    g_inputSelectionRestorePending = true;
                    g_inputCursorOverridePending = true;
                } else {
                    g_emojiPickerCursorSnapshotValid = false;
                    g_inputSelectionRestorePending = false;
                }
                g_emojiPickerOpen=!g_emojiPickerOpen;
                g_focusInput=true;
            }
            return 0;
        }
    }

    if(g_cmdOpen&&m==WM_MOUSEWHEEL){
        POINT pt;pt.x=(short)LOWORD(l);pt.y=(short)HIWORD(l);ScreenToClient(h,&pt);
        const bool overPicker=g_emojiPickerOpen&&pt.x>=g_emojiPickerLeft&&pt.x<=g_emojiPickerRight&&
            pt.y>=g_emojiPickerTop&&pt.y<=g_emojiPickerBottom;
        if(overPicker&&g_imgui&&g_ctx){
            ImGuiContext* prev=ImGui::GetCurrentContext();ImGui::SetCurrentContext(g_ctx);
            ImGui_ImplWin32_WndProcHandler(h,m,w,l);
            if(prev)ImGui::SetCurrentContext(prev);else ImGui::SetCurrentContext(nullptr);
            return 0;
        }
        int d=GET_WHEEL_DELTA_WPARAM(w);if(d>0)g_scroll+=3;else g_scroll-=3;ClampScroll();return 0;
    }

    if (g_cmdOpen && m >= WM_MOUSEFIRST && m <= WM_MOUSELAST) {
        UpdateNativeD3DCursorFromMessage(h, m, l);
    }

    bool routeMouseToImGui = true;
    if (g_cmdOpen && m >= WM_MOUSEFIRST && m <= WM_MOUSELAST) {
        const float mx = (float)(short)LOWORD(l);
        const float my = (float)(short)HIWORD(l);
        const bool inInput = mx >= g_inputRectLeft && mx <= g_inputRectRight &&
            my >= g_inputRectTop && my <= g_inputRectBottom;
        const bool inButton = mx >= g_emojiButtonLeft && mx <= g_emojiButtonRight &&
            my >= g_emojiButtonTop && my <= g_emojiButtonBottom;
        const bool inPicker = g_emojiPickerOpen && mx >= g_emojiPickerLeft &&
            mx <= g_emojiPickerRight && my >= g_emojiPickerTop && my <= g_emojiPickerBottom;
        const bool wasSelectingText = g_inputMouseSelecting;
        if (m == WM_LBUTTONDOWN) g_inputMouseSelecting = inInput;
        routeMouseToImGui = inInput || inButton || inPicker || wasSelectingText;
        if (m == WM_LBUTTONUP) g_inputMouseSelecting = false;
    }

    if (g_imgui && g_ctx && routeMouseToImGui) {
        ImGuiContext* prev = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(g_ctx);
        ImGui::GetIO().MouseDrawCursor = false;
        ImGui_ImplWin32_WndProcHandler(h, m, w, l);
        if (prev) ImGui::SetCurrentContext(prev);
        else ImGui::SetCurrentContext(nullptr);
    }

    if (m == WM_SETCURSOR && imchatOwnsUi) {

        SetSystemCursorHidden(false);
        SetCursor(NULL);
        ForceD3DCursorVisible(true);
        return TRUE;
    }

    if (m == WM_MOUSEWHEEL && !g_cmdOpen && g_chatMode != MODE_OFF && !g_hideForF5 && !otherOverlayCapturesKeyboard && !tabScoreboard) {
        int d = GET_WHEEL_DELTA_WPARAM(w);
        if (d > 0) g_scroll += 3; else g_scroll -= 3;
        ClampScroll();
        return 0;
    }

    if (m == WM_KEYDOWN && !g_cmdOpen && !otherOverlayCapturesKeyboard) {

        if (w == VK_F7) {
            if (tabScoreboard || g_hideForTab) {
                Log("WndProc F7 ignored: TAB scoreboard");
                return 0;
            }
            HandleF7Cycle();
            return 0;
        }
        if (tabScoreboard || g_hideForTab) {
            if (w == 0x54 || w == VK_F6) {
                Log("WndProc T/F6 ignored: TAB scoreboard open");
                return 0;
            }
        }
        if (w == VK_PRIOR) { g_scroll += g_pageSize; ClampScroll(); return 0; }
        if (w == VK_NEXT) { g_scroll -= g_pageSize; ClampScroll(); return 0; }
    }

    if (g_cmdOpen) {

        if ((m == WM_KEYDOWN || m == WM_KEYUP) && w == VK_F8)
            return CallWindowProcW(g_oldWnd, h, m, w, l);

        if (m == WM_KEYDOWN) {
            if (w == VK_ESCAPE) { CloseChatInput(); return 0; }
            if (w == VK_RETURN) { SubmitChatInput(); return 0; }
            if (w == VK_PRIOR) { g_scroll += g_pageSize; ClampScroll(); return 0; }
            if (w == VK_NEXT) { g_scroll -= g_pageSize; ClampScroll(); return 0; }
            if (w == VK_F6) {
                Log("WndProc F6 while open -> close chat (suppress delayed stock open)");
                g_ignoreOpenUntil = GetTickCount() + 900;
                CloseChatInput();
                return 0;
            }
            if (w == VK_BACK) {
                if (g_inputTextActive) return 0;
                size_t n = strlen(g_inputBuf);
                if (n > 0) {

                    while (n > 0 && (g_inputBuf[n-1] & 0xC0) == 0x80) g_inputBuf[--n] = 0;
                    if (n > 0) g_inputBuf[--n] = 0;
                    g_inputLen = (int)n;
                }
                return 0;
            }
            if (w == 0x54) return 0;
        }

        if (m == WM_CHAR) return 0;

        if (m == WM_IME_CHAR || m == WM_UNICHAR) {
            unsigned int ch = (unsigned int)w;
            if (m == WM_UNICHAR && ch == 0xFFFFUL) return 0;

            if (ch >= 0xD800 && ch <= 0xDBFF) {
                g_pendingSurrogate = (WCHAR)ch;
                return 0;
            }
            unsigned int cp = ch;
            if (g_pendingSurrogate && ch >= 0xDC00 && ch <= 0xDFFF) {
                cp = 0x10000 + (((unsigned int)g_pendingSurrogate - 0xD800) << 10) + (ch - 0xDC00);
                g_pendingSurrogate = 0;
            } else {
                g_pendingSurrogate = 0;
            }

            if (cp >= 32 && cp != 127) {
                char utf8[8];
                int ulen = 0;
                if (cp < 0x80) { utf8[0] = (char)cp; ulen = 1; }
                else if (cp < 0x800) {
                    utf8[0] = (char)(0xC0 | (cp >> 6));
                    utf8[1] = (char)(0x80 | (cp & 0x3F));
                    ulen = 2;
                } else if (cp < 0x10000) {
                    utf8[0] = (char)(0xE0 | (cp >> 12));
                    utf8[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
                    utf8[2] = (char)(0x80 | (cp & 0x3F));
                    ulen = 3;
                } else {
                    utf8[0] = (char)(0xF0 | (cp >> 18));
                    utf8[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
                    utf8[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
                    utf8[3] = (char)(0x80 | (cp & 0x3F));
                    ulen = 4;
                }
                size_t cur = strlen(g_inputBuf);
                if (ulen > 0 && cur + (size_t)ulen <= kSampChatMaxBytes && cur + (size_t)ulen + 1 < sizeof(g_inputBuf)) {

                    if (!(g_inputTextActive && ulen <= 3 && cur >= (size_t)ulen &&
                          memcmp(g_inputBuf + cur - ulen, utf8, (size_t)ulen) == 0)) {
                        memcpy(g_inputBuf + cur, utf8, (size_t)ulen);
                        g_inputBuf[cur + ulen] = 0;
                        g_inputLen = (int)(cur + ulen);
                    }
                }
            }
            return 0;
        }
        if (m == WM_INPUT) {
            DefWindowProcW(h, m, w, l);
            return 0;
        }

        if ((m >= WM_MOUSEFIRST && m <= WM_MOUSELAST) || m == WM_NCMOUSEMOVE)
            return 0;
        if (m == WM_KEYDOWN || m == WM_KEYUP || m == WM_CHAR || m == WM_DEADCHAR ||
            m == WM_SYSKEYDOWN || m == WM_SYSKEYUP || m == WM_SYSCHAR || m == WM_IME_CHAR || m == WM_IME_COMPOSITION)
            return 0;
    }
    return CallWindowProcW(g_oldWnd, h, m, w, l);
}

static bool InitImGui(IDirect3DDevice9* dev) {
    SetCrashStage("InitImGui:begin");
    if (g_imgui) return true;
    if (!dev) { Log("InitImGui: null D3D device"); return false; }
    if (!g_hwnd) {
        D3DDEVICE_CREATION_PARAMETERS cp;
        if (SUCCEEDED(dev->GetCreationParameters(&cp))) g_hwnd = cp.hFocusWindow;
    }
    if (!g_hwnd) g_hwnd = FindWindowA("Grand theft auto San Andreas", NULL);
    if (!g_hwnd) { Log("InitImGui: game HWND unavailable"); return false; }

    Log("InitImGui begin dev=%p hwnd=%p", dev, g_hwnd);
    ImGuiContext* ctx = ImGui::CreateContext();
    if (!ctx) { Log("InitImGui: CreateContext failed"); return false; }
    ImGuiContext* prev = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(ctx);
    ImGui::StyleColorsDark();
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = 0; st.WindowBorderSize = 0; st.WindowPadding = ImVec2(0, 0); st.ItemSpacing = ImVec2(0, 0);
    st.Colors[ImGuiCol_WindowBg] = ImVec4(0, 0, 0, 0);
    SetCrashStage("InitImGui:LoadFonts");
    LoadFonts();
    SetCrashStage("InitImGui:Win32Backend");
    if (!ImGui_ImplWin32_Init(g_hwnd)) {
        Log("InitImGui: Win32 backend init failed");
        ImGui::DestroyContext(ctx); if (prev) ImGui::SetCurrentContext(prev); return false;
    }
    SetCrashStage("InitImGui:DX9Backend");
    if (!ImGui_ImplDX9_Init(dev)) {
        Log("InitImGui: DX9 backend init failed");
        ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext(ctx);
        if (prev) ImGui::SetCurrentContext(prev); return false;
    }
    g_ctx = ctx;
    if (!g_oldWnd) {
        SetLastError(0);
        LONG_PTR oldProc = SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, (LONG_PTR)WndHook);
        if (!oldProc) {
            Log("InitImGui: SetWindowLongPtr failed err=%lu", GetLastError());
            ImGui_ImplDX9_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext(ctx);
            g_ctx = nullptr; if (prev) ImGui::SetCurrentContext(prev); return false;
        }
        g_oldWnd = (WNDPROC)oldProc;
    }
    g_dev = dev; g_imgui = true;
    if (prev && prev != ctx) ImGui::SetCurrentContext(prev);
    Log("ImGui ready v39 ctx=%p", ctx);
    SetCrashStage("idle");
    return true;
}

static void ReloadFontsIfNeeded(IDirect3DDevice9*) {
    if (!g_fontNeedReload || !g_imgui || !g_ctx) return;
    g_fontNeedReload = false;
    ImGuiContext* prev = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(g_ctx);
    ImGui_ImplDX9_InvalidateDeviceObjects();
    LoadFonts();
    ImGui_ImplDX9_CreateDeviceObjects();
    if (prev) ImGui::SetCurrentContext(prev);
}
static void StockDrawText(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const char* begin, const char* end, bool fullOutline) {
    if (!end) end = begin + strlen(begin);
    if (fullOutline) {
        const float o = 1.0f;
        dl->AddText(font, size, ImVec2(pos.x - o, pos.y - o), COL_SHADOW, begin, end);
        dl->AddText(font, size, ImVec2(pos.x + o, pos.y - o), COL_SHADOW, begin, end);
        dl->AddText(font, size, ImVec2(pos.x - o, pos.y + o), COL_SHADOW, begin, end);
        dl->AddText(font, size, ImVec2(pos.x + o, pos.y + o), COL_SHADOW, begin, end);
        dl->AddText(font, size, ImVec2(pos.x - o, pos.y), COL_SHADOW, begin, end);
        dl->AddText(font, size, ImVec2(pos.x + o, pos.y), COL_SHADOW, begin, end);
        dl->AddText(font, size, ImVec2(pos.x, pos.y - o), COL_SHADOW, begin, end);
        dl->AddText(font, size, ImVec2(pos.x, pos.y + o), COL_SHADOW, begin, end);
    }
    dl->AddText(font, size, pos, col, begin, end);
}

static std::map<std::string, IDirect3DTexture9*> g_twemojiTextures;
static std::map<std::string, bool> g_twemojiResourceExists;
static IWICImagingFactory* g_wicFactory = nullptr;
static bool g_wicFactoryAttempted = false;
static int g_twemojiLoadsThisFrame = 0;
static const int kTwemojiLoadsPerFrame = 8;

static HRSRC FindTwemojiResource(const std::string& name) {
    if (name.empty() || !g_self) return NULL;
    HRSRC exact = FindResourceA(g_self, name.c_str(), RT_RCDATA);
    if (exact) return exact;

    std::vector<std::string> parts;
    size_t pos = 0;
    while (pos <= name.size()) {
        size_t dash = name.find('-', pos);
        parts.push_back(name.substr(pos, dash == std::string::npos ? std::string::npos : dash - pos));
        if (dash == std::string::npos) break;
        pos = dash + 1;
    }

    std::vector<size_t> insertAfter;
    for (size_t i = 0; i < parts.size(); ++i) {
        char* endPtr = NULL;
        unsigned long cp = strtoul(parts[i].c_str(), &endPtr, 16);
        if (!endPtr || *endPtr) continue;
        const bool control = cp == 0x200D || cp == 0xFE0F || cp == 0xFE0E ||
            cp == 0x20E3 || (cp >= 0x1F3FB && cp <= 0x1F3FF) ||
            (cp >= 0xE0020 && cp <= 0xE007F);
        const bool nearJoiner = (i > 0 && parts[i-1] == "200d") ||
            (i+1 < parts.size() && parts[i+1] == "200d");
        const bool hasSelector = i+1 < parts.size() && parts[i+1] == "fe0f";
        if (!control && nearJoiner && !hasSelector) insertAfter.push_back(i);
    }
    if (insertAfter.empty() || insertAfter.size() > 8) return NULL;

    const unsigned int limit = 1u << insertAfter.size();
    for (size_t wanted = 1; wanted <= insertAfter.size(); ++wanted) {
        for (unsigned int mask = 1; mask < limit; ++mask) {
            unsigned int bits = mask, count = 0;
            while (bits) { count += bits & 1u; bits >>= 1; }
            if (count != wanted) continue;
            std::string candidate;
            for (size_t i = 0; i < parts.size(); ++i) {
                if (!candidate.empty()) candidate += '-';
                candidate += parts[i];
                for (size_t j = 0; j < insertAfter.size(); ++j)
                    if (insertAfter[j] == i && (mask & (1u << j))) {
                        candidate += "-fe0f"; break;
                    }
            }
            HRSRC found = FindResourceA(g_self, candidate.c_str(), RT_RCDATA);
            if (found) {
                TwemojiLog("RESOURCE ALIAS: %s -> %s", name.c_str(), candidate.c_str());
                return found;
            }
        }
    }
    return NULL;
}

static bool TwemojiPngFileExists(const std::string& name) {
    if (name.empty() || !g_gameDir[0]) return false;

    std::vector<std::string> candidates;
    candidates.push_back(name);
    std::string compact;
    size_t pos = 0;
    while (pos < name.size()) {
        const size_t dash = name.find('-', pos);
        const std::string part = name.substr(pos, dash == std::string::npos ? std::string::npos : dash - pos);
        if (part != "fe0f" && part != "fe0e") {
            if (!compact.empty()) compact.push_back('-');
            compact += part;
        }
        if (dash == std::string::npos) break;
        pos = dash + 1;
    }
    if (!compact.empty() && compact != name) candidates.push_back(compact);

    const char* folders[] = { "assets\\twemoji\\72x72\\", "fonts\\emoji\\", nullptr };
    char path[MAX_PATH];
    for (const std::string& candidate : candidates) {
        for (int i = 0; folders[i]; ++i) {
            const int written = snprintf(path, sizeof(path), "%s%s%s.png", g_gameDir, folders[i], candidate.c_str());
            if (written > 0 && (size_t)written < sizeof(path) && FileExists(path))
                return true;
        }
    }
    return false;
}

static bool ReadTwemojiPngFile(const std::string& name, std::vector<BYTE>& data) {
    if (name.empty() || !g_gameDir[0]) return false;

    std::vector<std::string> candidates;
    candidates.push_back(name);
    std::string compact;
    size_t pos = 0;
    while (pos < name.size()) {
        const size_t dash = name.find('-', pos);
        const std::string part = name.substr(pos, dash == std::string::npos ? std::string::npos : dash - pos);
        if (part != "fe0f" && part != "fe0e") {
            if (!compact.empty()) compact.push_back('-');
            compact += part;
        }
        if (dash == std::string::npos) break;
        pos = dash + 1;
    }
    if (!compact.empty() && compact != name) candidates.push_back(compact);

    const char* folders[] = { "assets\\twemoji\\72x72\\", "fonts\\emoji\\", nullptr };
    char path[MAX_PATH];
    for (const std::string& candidate : candidates) {
        for (int i = 0; folders[i]; ++i) {
            const int written = snprintf(path, sizeof(path), "%s%s%s.png", g_gameDir, folders[i], candidate.c_str());
            if (written <= 0 || (size_t)written >= sizeof(path)) continue;

            HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE) continue;

            LARGE_INTEGER fileSize;
            const bool sizeOk = GetFileSizeEx(file, &fileSize) &&
                fileSize.QuadPart > 0 && fileSize.QuadPart <= 4 * 1024 * 1024;
            if (!sizeOk) {
                CloseHandle(file);
                continue;
            }

            data.resize((size_t)fileSize.QuadPart);
            DWORD read = 0;
            const BOOL readOk = ReadFile(file, data.data(), (DWORD)data.size(), &read, nullptr);
            CloseHandle(file);
            if (readOk && read == data.size()) return true;
            data.clear();
        }
    }
    return false;
}

static bool TwemojiAssetExists(const std::string& name) {
    if (name.empty() || !g_self) return false;
    std::map<std::string, bool>::const_iterator it = g_twemojiResourceExists.find(name);
    if (it != g_twemojiResourceExists.end()) return it->second;
    const bool exists = FindTwemojiResource(name) != NULL || TwemojiPngFileExists(name);
    g_twemojiResourceExists[name] = exists;
    return exists;
}

static IWICImagingFactory* GetTwemojiWicFactory() {
    if (g_wicFactory || g_wicFactoryAttempted)
        return g_wicFactory;

    g_wicFactoryAttempted = true;

    HRESULT coHr = CoInitializeEx(NULL, COINIT_MULTITHREADED);

    HRESULT hr = CoCreateInstance(
        CLSID_WICImagingFactory,
        NULL,
        CLSCTX_INPROC_SERVER,
        IID_IWICImagingFactory,
        (void**)&g_wicFactory
    );

    char logMessage[512];

    snprintf(
        logMessage,
        sizeof(logMessage),
        "[ImChat Twemoji] WIC INIT | CoInitializeEx=0x%08lX | CoCreateInstance=0x%08lX\n",
        (unsigned long)coHr,
        (unsigned long)hr
    );

        TwemojiLog("%s", logMessage);

    return g_wicFactory;
}

static bool TwemojiIsModifier(unsigned int cp) {
    return cp >= 0x1F3FB && cp <= 0x1F3FF;
}
static bool TwemojiIsRegional(unsigned int cp) {
    return cp >= 0x1F1E6 && cp <= 0x1F1FF;
}
static bool TwemojiIsStart(const std::vector<unsigned int>& cps, size_t i) {
    if (i >= cps.size()) return false;
    unsigned int cp = cps[i];
    if ((cp >= 0x1F000 && cp <= 0x1FAFF) ||
        (cp >= 0x2600 && cp <= 0x27BF) ||
        (cp >= 0x2300 && cp <= 0x23FF) ||
        (cp >= 0x2B00 && cp <= 0x2BFF) ||
        (cp >= 0x2190 && cp <= 0x21FF) ||
        TwemojiIsRegional(cp) ||
        cp == 0x00A9 || cp == 0x00AE || cp == 0x203C || cp == 0x2049 ||
        cp == 0x2122 || cp == 0x2139 || cp == 0x3030 || cp == 0x303D ||
        cp == 0x3297 || cp == 0x3299) return true;
    if ((cp == '#' || cp == '*' || (cp >= '0' && cp <= '9')) && i + 1 < cps.size())
        return cps[i + 1] == 0x20E3 || (cps[i + 1] == 0xFE0F && i + 2 < cps.size() && cps[i + 2] == 0x20E3);
    return false;
}
static size_t TwemojiSequenceEnd(const std::vector<unsigned int>& cps, size_t start) {
    size_t j = start + 1;
    if (TwemojiIsRegional(cps[start]) && j < cps.size() && TwemojiIsRegional(cps[j])) ++j;
    while (j < cps.size()) {
        unsigned int cp = cps[j];
        if (cp == 0xFE0F || TwemojiIsModifier(cp) ||
            (cp >= 0xE0020 && cp <= 0xE007F) || cp == 0x20E3) {
            ++j;
            continue;
        }
        if (cp == 0x200D && j + 1 < cps.size()) {
            j += 2;
            continue;
        }
        break;
    }
    return j;
}
static std::string TwemojiName(const std::vector<unsigned int>& cps, size_t first, size_t last) {
    std::string name;
    char part[16];
    for (size_t i = first; i < last; ++i) {
        unsigned int cp = cps[i];

        if (cp == 0xFE0E) continue;
        if (!name.empty()) name.push_back('-');
        snprintf(part, sizeof(part), "%x", cp);
        name += part;
    }
    return name;
}

static IDirect3DTexture9* TwemojiGetTexture(const std::string& name) {
    const char* failedStage = "WIC factory";

    std::map<std::string, IDirect3DTexture9*>::iterator found =
        g_twemojiTextures.find(name);

    if (found != g_twemojiTextures.end())
        return found->second;

    if (!g_dev || !g_self || name.empty())
        return nullptr;

    if (g_twemojiLoadsThisFrame >= kTwemojiLoadsPerFrame)
        return nullptr;

    std::string resourceName = name;
    HRSRC resource = FindTwemojiResource(resourceName);

    if (!resource) {
        const size_t zwj = resourceName.find("-200d-");
        if (zwj != std::string::npos) {
            resourceName.resize(zwj);
            resource = FindTwemojiResource(resourceName);
            if (resource)
                TwemojiLog("RESOURCE FALLBACK: %s -> %s",
                    name.c_str(), resourceName.c_str());
        }
    }

    if (!resource) {
        std::string compactName;
        size_t pos = 0;
        while (pos < name.size()) {
            size_t dash = name.find('-', pos);
            std::string part = name.substr(
                pos, dash == std::string::npos ? std::string::npos : dash - pos);
            if (part != "fe0f" && part != "fe0e") {
                if (!compactName.empty()) compactName.push_back('-');
                compactName += part;
            }
            if (dash == std::string::npos) break;
            pos = dash + 1;
        }
        if (compactName != name) {
            resourceName = compactName;
            resource = FindTwemojiResource(resourceName);
            if (resource)
                TwemojiLog("RESOURCE FALLBACK: %s -> %s",
                    name.c_str(), resourceName.c_str());
        }
    }

    std::vector<BYTE> externalPng;
    const BYTE* bytes = nullptr;
    DWORD byteCount = 0;

    if (resource) {
        HGLOBAL loaded = LoadResource(g_self, resource);
        bytes = loaded ? (const BYTE*)LockResource(loaded) : nullptr;
        byteCount = SizeofResource(g_self, resource);
    } else if (ReadTwemojiPngFile(resourceName, externalPng) ||
               (resourceName != name && ReadTwemojiPngFile(name, externalPng))) {
        bytes = externalPng.data();
        byteCount = (DWORD)externalPng.size();
    }

    if (!bytes || byteCount == 0) {
        char logMessage[256];
        snprintf(logMessage, sizeof(logMessage),
            "[ImChat Twemoji] RESOURCE/FILE NOT FOUND: %s", name.c_str());
        TwemojiLog("%s", logMessage);
        g_twemojiResourceExists[name] = false;
        return nullptr;
    }

    if (!bytes || byteCount == 0) {
        char logMessage[256];

        snprintf(
            logMessage,
            sizeof(logMessage),
            "[ImChat Twemoji] INVALID RESOURCE DATA: %s | Size=%lu\n",
            name.c_str(),
            (unsigned long)byteCount
        );

        TwemojiLog("%s", logMessage);
        g_twemojiTextures[name] = nullptr;
        return nullptr;
    }

    ++g_twemojiLoadsThisFrame;

    IWICImagingFactory* factory = GetTwemojiWicFactory();

    IWICStream* stream = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* converter = nullptr;

    IDirect3DTexture9* texture = nullptr;

    UINT width = 0;
    UINT height = 0;

    std::vector<BYTE> pixels;

    HRESULT hr = factory
        ? factory->CreateStream(&stream)
        : E_FAIL;

    if (SUCCEEDED(hr)) {
        failedStage = "InitializeFromMemory";

        hr = stream->InitializeFromMemory(
            const_cast<BYTE*>(bytes),
            byteCount
        );
    }

    if (SUCCEEDED(hr)) {
        failedStage = "CreateDecoderFromStream";

        hr = factory->CreateDecoderFromStream(
            stream,
            NULL,
            WICDecodeMetadataCacheOnLoad,
            &decoder
        );
    }

    if (SUCCEEDED(hr)) {
        failedStage = "GetFrame";
        hr = decoder->GetFrame(0, &frame);
    }

    if (SUCCEEDED(hr)) {
        failedStage = "GetSize";
        hr = frame->GetSize(&width, &height);
    }

    if (SUCCEEDED(hr)) {
        if (width > 0 && height > 0 &&
            width <= 256 && height <= 256) {

            failedStage = "CreateFormatConverter";
            hr = factory->CreateFormatConverter(&converter);

        } else {
            failedStage = "Invalid image dimensions";
            hr = E_FAIL;
        }
    }

    if (SUCCEEDED(hr)) {
        failedStage = "Converter Initialize";

        hr = converter->Initialize(
            frame,
            GUID_WICPixelFormat32bppBGRA,
            WICBitmapDitherTypeNone,
            NULL,
            0.0,
            WICBitmapPaletteTypeCustom
        );
    }

    if (SUCCEEDED(hr)) {
        failedStage = "CopyPixels";

        pixels.resize(
            (size_t)width * (size_t)height * 4
        );

        hr = converter->CopyPixels(
            NULL,
            width * 4,
            (UINT)pixels.size(),
            pixels.data()
        );
    }

    if (SUCCEEDED(hr)) {
        failedStage = "CreateTexture";

        hr = g_dev->CreateTexture(
            width,
            height,
            1,
            0,
            D3DFMT_A8R8G8B8,
            D3DPOOL_MANAGED,
            &texture,
            NULL
        );
    }

    if (SUCCEEDED(hr) && texture) {
        D3DLOCKED_RECT locked;

        failedStage = "LockRect";

        hr = texture->LockRect(
            0,
            &locked,
            NULL,
            0
        );

        if (SUCCEEDED(hr)) {
            for (UINT row = 0; row < height; ++row) {
                memcpy(
                    (BYTE*)locked.pBits + row * locked.Pitch,
                    pixels.data() + (size_t)row * width * 4,
                    (size_t)width * 4
                );
            }

            texture->UnlockRect(0);
        }
    }

    if (FAILED(hr)) {
        char logMessage[512];

        snprintf(
            logMessage,
            sizeof(logMessage),
            "[ImChat Twemoji] %s failed at %s | HRESULT=0x%08lX | Size=%lu | %lux%lu\n",
            name.c_str(),
            failedStage,
            (unsigned long)hr,
            (unsigned long)byteCount,
            (unsigned long)width,
            (unsigned long)height
        );

        TwemojiLog("%s", logMessage);
    }

    if (converter)
        converter->Release();

    if (frame)
        frame->Release();

    if (decoder)
        decoder->Release();

    if (stream)
        stream->Release();

    if (FAILED(hr) && texture) {
        texture->Release();
        texture = nullptr;
    }

    g_twemojiTextures[name] = texture;

    return texture;
}

static float DrawTwemojiText(ImDrawList* dl, ImFont* font, float size, ImVec2 pos,
                             ImU32 col, const std::string& text, bool outline) {
    if (!font || text.empty()) return 0.0f;
    std::vector<unsigned int> cps = Utf8ToCps(text);
    if (cps.empty()) {
        ImVec2 z = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str());
        if (dl) StockDrawText(dl, font, size, pos, col, text.c_str(), nullptr, outline);
        return z.x;
    }
    float x = pos.x;
    std::string run;
    auto flushRun = [&]() {
        if (run.empty()) return;
        ImVec2 z = font->CalcTextSizeA(size, FLT_MAX, 0.0f, run.c_str());
        if (dl) StockDrawText(dl, font, size, ImVec2(x, pos.y), col, run.c_str(), nullptr, outline);
        x += z.x;
        run.clear();
    };

    for (size_t i = 0; i < cps.size();) {
        if (TwemojiIsStart(cps, i)) {
            size_t end = TwemojiSequenceEnd(cps, i);
            std::string name = TwemojiName(cps, i, end);
            bool hasAsset = TwemojiAssetExists(name);

            if (!hasAsset) {
                std::string compactName;
                for (size_t ni = i; ni < end; ++ni) {
                    if (cps[ni] == 0xFE0F || cps[ni] == 0xFE0E) continue;
                    if (!compactName.empty()) compactName.push_back('-');
                    char part[16]; snprintf(part, sizeof(part), "%x", cps[ni]);
                    compactName += part;
                }
                if (compactName != name && TwemojiAssetExists(compactName)) {
                    name = compactName;
                    hasAsset = true;
                }
            }
            if (hasAsset) {
                IDirect3DTexture9* tex = dl ? TwemojiGetTexture(name) : nullptr;
                if (!dl || tex) {
                    flushRun();
                    if (dl && tex) {
                        ImVec2 a(x, pos.y);
                        ImVec2 b(x + size, pos.y + size);
                        if (outline) {

                            const float o = 1.0f;
                            dl->AddImage((ImTextureID)tex,
                                ImVec2(a.x-o, a.y-o), ImVec2(b.x+o, b.y+o),
                                ImVec2(0,0), ImVec2(1,1), COL_SHADOW);
                        }
                        dl->AddImage((ImTextureID)tex, a, b);
                    }
                    x += size;
                    i = end;
                    continue;
                }
            }
        }

        if (cps[i] == 0x200D || cps[i] == 0xFE0F ||
            (cps[i] >= 0xE0020 && cps[i] <= 0xE007F)) {
            ++i;
            continue;
        }
        run += EncodeUtf8Cp(cps[i]);
        ++i;
    }
    flushRun();
    return x - pos.x;
}

static float DrawStockLine(ImDrawList* dl, ImFont* font, float fontSize, float left, float top, float right,
                           const Line& L, bool outline, bool showStamp) {

    float x = left;
    float y = top;
    auto drawAt = [&](ImU32 col, const char* s) {
        if (!s || !s[0]) return;
        x += DrawTwemojiText(dl, font, fontSize, ImVec2(x, y), col, std::string(s), outline);
    };
    const float rowScale = g_fontPx > 0.0f ? (fontSize / g_fontPx) : 1.0f;
    if (showStamp && L.hasStamp && L.stamp[0]) {
        drawAt(L.baseCol, L.stamp);
        x = left + g_timeW * rowScale + 5.0f * rowScale;
        if (x < left + 50.0f * rowScale) x = left + 50.0f * rowScale;
    }
    if (!L.nick.empty()) {
        drawAt(L.nickCol, L.nick.c_str());
        x += 5.0f * rowScale;
    }
    for (size_t i = 0; i < L.segs.size(); i++)
        drawAt(L.segs[i].col, L.segs[i].text.c_str());
    return g_lineH * rowScale;
}

static bool IsGtaMenuActive() {
    if (Readable((void*)0xBA67A4, 1) && *(BYTE*)0xBA67A4) return true;
    return false;
}

static size_t Utf8SafePrefixLength(const char* text, size_t maxBytes) {
    if (!text) return 0;
    size_t n = strlen(text);
    if (n <= maxBytes) return n;
    size_t cut = maxBytes;
    while (cut > 0 && (((unsigned char)text[cut] & 0xC0) == 0x80)) --cut;
    if (cut == 0) return 0;
    unsigned char lead = (unsigned char)text[cut];
    size_t need = lead < 0x80 ? 1 : (lead < 0xE0 ? 2 : (lead < 0xF0 ? 3 : 4));
    if (cut + need > maxBytes) return cut;
    return maxBytes;
}
static size_t Utf8SafeGraphemePrefixLength(const char* text, size_t maxBytes) {
    if (!text) return 0;
    const size_t len = strlen(text);
    if (len <= maxBytes) return len;
    size_t pos = 0, safe = 0;
    unsigned int prev = 0;
    int riRun = 0;
    bool have = false;
    while (pos < len) {
        const unsigned char c = (unsigned char)text[pos];
        unsigned int cp = c; size_t n = 1;
        if ((c & 0xE0) == 0xC0 && pos + 1 < len) { cp = ((c & 0x1F) << 6) | ((unsigned char)text[pos+1] & 0x3F); n = 2; }
        else if ((c & 0xF0) == 0xE0 && pos + 2 < len) { cp = ((c & 0x0F) << 12) | (((unsigned char)text[pos+1] & 0x3F) << 6) | ((unsigned char)text[pos+2] & 0x3F); n = 3; }
        else if ((c & 0xF8) == 0xF0 && pos + 3 < len) { cp = ((c & 0x07) << 18) | (((unsigned char)text[pos+1] & 0x3F) << 12) | (((unsigned char)text[pos+2] & 0x3F) << 6) | ((unsigned char)text[pos+3] & 0x3F); n = 4; }
        const bool ri = cp >= 0x1F1E6 && cp <= 0x1F1FF;
        const bool extend = cp == 0x200D || cp == 0xFE0E || cp == 0xFE0F ||
            (cp >= 0x0300 && cp <= 0x036F) || (cp >= 0x1AB0 && cp <= 0x1AFF) ||
            (cp >= 0x1DC0 && cp <= 0x1DFF) || (cp >= 0x20D0 && cp <= 0x20FF) ||
            (cp >= 0xFE20 && cp <= 0xFE2F) || (cp >= 0x1F3FB && cp <= 0x1F3FF) ||
            (cp >= 0xE0020 && cp <= 0xE007F) || prev == 0x200D ||
            (ri && prev >= 0x1F1E6 && prev <= 0x1F1FF && (riRun & 1));
        if (!have) have = true;
        else if (!extend && pos <= maxBytes) safe = pos;
        if (pos + n > maxBytes) return safe;
        pos += n;
        if (ri) ++riRun;
        else if (!extend) riRun = 0;
        prev = cp;
    }
    return pos <= maxBytes ? pos : safe;
}
static int Utf8BytesForCodepoint(unsigned int cp) {
    return cp < 0x80 ? 1 : (cp < 0x800 ? 2 : (cp < 0x10000 ? 3 : 4));
}
static std::string EmojiSubgroupLabel(const std::string& subgroup) {
    std::string label = subgroup;
    for (char& c : label) if (c == '-') c = ' ';
    if (!label.empty() && label[0] >= 'a' && label[0] <= 'z')
        label[0] = (char)(label[0] - 'a' + 'A');
    return label;
}

static int InputHistoryCallback(ImGuiInputTextCallbackData* data) {
    if (data->EventFlag == ImGuiInputTextFlags_CallbackCharFilter) {
        const int selected = abs(data->SelectionEnd - data->SelectionStart);
        const int resultingBytes = data->BufTextLen - selected + (int)Utf8BytesForCodepoint((unsigned int)data->EventChar);
        if (resultingBytes > (int)kSampChatMaxBytes) return 1;
        const unsigned int cp = (unsigned int)data->EventChar;
        if (cp >= 0x1F1E6 && cp <= 0x1F1FF && resultingBytes + 4 > (int)kSampChatMaxBytes) return 1;
        return 0;
    }
    if (data->EventFlag == ImGuiInputTextFlags_CallbackAlways) {
        if (g_inputCursorOverridePending) {
            int wanted = g_inputCursorOverrideBytePos;
            if (wanted < 0) wanted = 0;
            if (wanted > data->BufTextLen) wanted = data->BufTextLen;
            while (wanted > 0 && (((unsigned char)data->Buf[wanted] & 0xC0) == 0x80)) --wanted;
            data->CursorPos = wanted;
            if (g_pendingEmojiSelectionValid) {
                data->SelectionStart = g_pendingEmojiSelectionStart;
                data->SelectionEnd = g_pendingEmojiSelectionEnd;
            } else if (g_inputSelectionRestorePending) {
                data->SelectionStart = g_inputSelectionRestoreStart;
                data->SelectionEnd = g_inputSelectionRestoreEnd;
            } else {
                data->SelectionStart = data->SelectionEnd = wanted;
            }
            g_inputCursorOverridePending = false;
            g_inputSelectionRestorePending = false;
        }
        g_inputSelectionStart = data->SelectionStart;
        g_inputSelectionEnd = data->SelectionEnd;

        if (data->BufTextLen > (int)kSampChatMaxBytes) {
            const size_t keep = Utf8SafeGraphemePrefixLength(data->Buf, kSampChatMaxBytes);
            data->DeleteChars((int)keep, data->BufTextLen - (int)keep);
            if (data->CursorPos > (int)keep) data->CursorPos = (int)keep;
        }
        if (!g_pendingEmojiInsert.empty()) {
            int selectedStart = data->SelectionStart < data->SelectionEnd ? data->SelectionStart : data->SelectionEnd;
            int selectedEnd = data->SelectionStart > data->SelectionEnd ? data->SelectionStart : data->SelectionEnd;
            if (g_pendingEmojiSelectionValid) {
                selectedStart = g_pendingEmojiSelectionStart < g_pendingEmojiSelectionEnd
                    ? g_pendingEmojiSelectionStart : g_pendingEmojiSelectionEnd;
                selectedEnd = g_pendingEmojiSelectionStart > g_pendingEmojiSelectionEnd
                    ? g_pendingEmojiSelectionStart : g_pendingEmojiSelectionEnd;
            }
            int selStart = selectedStart;
            int selEnd = selectedEnd;
            if (selStart < 0) selStart = 0;
            if (selStart > data->BufTextLen) selStart = data->BufTextLen;
            if (selEnd < 0) selEnd = 0;
            if (selEnd > data->BufTextLen) selEnd = data->BufTextLen;
            while (selStart > 0 && (((unsigned char)data->Buf[selStart] & 0xC0) == 0x80)) --selStart;
            while (selEnd > 0 && (((unsigned char)data->Buf[selEnd] & 0xC0) == 0x80)) --selEnd;
            const bool hasSelection = selEnd > selStart;
            int insertAt = hasSelection ? selStart : data->CursorPos;
            if (insertAt < 0) insertAt = 0;
            if (insertAt > data->BufTextLen) insertAt = data->BufTextLen;
            while (insertAt > 0 && (((unsigned char)data->Buf[insertAt] & 0xC0) == 0x80)) --insertAt;
            const size_t afterDelete = (size_t)(data->BufTextLen - (hasSelection ? (selEnd - selStart) : 0));
            const size_t available = afterDelete < kSampChatMaxBytes ? kSampChatMaxBytes - afterDelete : 0;
            const size_t needed = g_pendingEmojiInsert.size();
            if (needed > 0 && needed <= available &&
                Utf8SafeGraphemePrefixLength(g_pendingEmojiInsert.c_str(), needed) == needed) {
                if (hasSelection) data->DeleteChars(selStart, selEnd - selStart);
                data->CursorPos = insertAt;
                data->InsertChars(data->CursorPos, g_pendingEmojiInsert.c_str());
                data->CursorPos += (int)needed;
                data->SelectionStart = data->SelectionEnd = data->CursorPos;
                g_lastSelectedEmojiName = g_pendingEmojiName;
                g_inputCursorBytePos = data->CursorPos;
                g_pendingEmojiInsert.clear(); g_pendingEmojiName.clear();
                g_pendingEmojiSelectionValid = false;
                g_emojiPickerCursorSnapshotValid = false;
                return 1;
            }
            Log("emoji insert rejected atomically need=%u available=%u current=%u",
                (unsigned)needed, (unsigned)available, (unsigned)afterDelete);
            g_pendingEmojiInsert.clear(); g_pendingEmojiName.clear();
            g_pendingEmojiSelectionValid = false;
            g_emojiPickerCursorSnapshotValid = false;
            return 0;
        }
        g_inputCursorBytePos = data->CursorPos;
        return 0;
    }
    if (data->EventFlag == ImGuiInputTextFlags_CallbackHistory) {
        if (data->EventKey == ImGuiKey_UpArrow) {
            RecallUp();
            data->DeleteChars(0, data->BufTextLen);
            data->InsertChars(0, g_inputBuf);
            return 1;
        }
        if (data->EventKey == ImGuiKey_DownArrow) {
            RecallDown();
            data->DeleteChars(0, data->BufTextLen);
            data->InsertChars(0, g_inputBuf);
            return 1;
        }
    }
    return 0;
}

static std::string TwemojiFileNameToUtf8(const std::string& name) {
    std::string out;
    size_t at = 0;
    while (at < name.size()) {
        size_t dash = name.find('-', at);
        std::string part = name.substr(at, dash == std::string::npos ? std::string::npos : dash - at);
        if (!part.empty()) {
            unsigned int cp = (unsigned int)strtoul(part.c_str(), nullptr, 16);
            if (cp <= 0x7F) out.push_back((char)cp);
            else if (cp <= 0x7FF) {
                out.push_back((char)(0xC0 | (cp >> 6)));
                out.push_back((char)(0x80 | (cp & 0x3F)));
            } else if (cp <= 0xFFFF) {
                out.push_back((char)(0xE0 | (cp >> 12)));
                out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
                out.push_back((char)(0x80 | (cp & 0x3F)));
            } else if (cp <= 0x10FFFF) {
                out.push_back((char)(0xF0 | (cp >> 18)));
                out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
                out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
                out.push_back((char)(0x80 | (cp & 0x3F)));
            }
        }
        if (dash == std::string::npos) break;
        at = dash + 1;
    }
    return out;
}
static std::string TwemojiBaseWithoutSkinTone(const std::string& name) {
    std::string base;
    size_t pos = 0;
    while (pos < name.size()) {
        const size_t dash = name.find('-', pos);
        const std::string part = name.substr(pos, dash == std::string::npos ? std::string::npos : dash - pos);
        const unsigned long cp = strtoul(part.c_str(), nullptr, 16);
        if (!(cp >= 0x1F3FB && cp <= 0x1F3FF)) {
            if (!base.empty()) base.push_back('-');
            base += part;
        }
        if (dash == std::string::npos) break;
        pos = dash + 1;
    }
    return base;
}

static void ScanTwemojiPickerAssets() {
    if (g_twemojiPickerScanned) return;
    g_twemojiPickerScanned = true;
    g_twemojiPickerEntries.clear();
    g_twemojiPickerEntries.reserve(ImChatEmojiCatalog::kEntryCount);
    for (size_t i = 0; i < ImChatEmojiCatalog::kEntryCount; ++i) {
        const ImChatEmojiCatalog::Entry& meta = ImChatEmojiCatalog::kEntries[i];
        TwemojiPickerEntry entry;
        entry.name = meta.key;
        entry.utf8 = TwemojiFileNameToUtf8(entry.name);
        entry.category = meta.category;
        entry.order = meta.order;
        entry.subgroup = meta.subgroup;
        entry.skinVariants.clear();
        entry.hiddenSkinVariant = false;
        g_twemojiPickerEntries.push_back(entry);
    }
    std::sort(g_twemojiPickerEntries.begin(), g_twemojiPickerEntries.end(),
        [](const TwemojiPickerEntry& a, const TwemojiPickerEntry& b) {
            if (a.category != b.category) return a.category < b.category;
            if (a.order != b.order) return a.order < b.order;
            return a.name < b.name;
        });
    std::map<std::string, int> entryByName;
    for (size_t i = 0; i < g_twemojiPickerEntries.size(); ++i)
        entryByName[g_twemojiPickerEntries[i].name] = (int)i;
    for (size_t i = 0; i < g_twemojiPickerEntries.size(); ++i) {
        TwemojiPickerEntry& entry = g_twemojiPickerEntries[i];
        const std::string baseName = TwemojiBaseWithoutSkinTone(entry.name);
        if (baseName != entry.name) {
            std::map<std::string, int>::const_iterator base = entryByName.find(baseName);
            if (base != entryByName.end()) {
                g_twemojiPickerEntries[(size_t)base->second].skinVariants.push_back((int)i);
                entry.hiddenSkinVariant = true;
            }
        }
    }
    for (size_t i = 0; i < g_twemojiPickerEntries.size(); ++i) {
        const int category = g_twemojiPickerEntries[i].category;
        if (!g_twemojiPickerEntries[i].hiddenSkinVariant && category >= 0 && category < 9)
            g_twemojiPickerByCategory[category].push_back((int)i);
    }

    for (int category = 0; category < 9; ++category) {
        const std::vector<int>& visible = g_twemojiPickerByCategory[category];
        for (int layout = 0; layout < 2; ++layout) {
            const int cols = layout == 0 ? 7 : 11;
            std::vector<EmojiPickerGridRow>& rows = g_twemojiPickerRows[category][layout];
            size_t pos = 0;
            while (pos < visible.size()) {
                const std::string section = g_twemojiPickerEntries[(size_t)visible[pos]].subgroup;
                rows.push_back({true, 0, 0, EmojiSubgroupLabel(section)});
                size_t sectionEnd = pos + 1;
                while (sectionEnd < visible.size() &&
                       g_twemojiPickerEntries[(size_t)visible[sectionEnd]].subgroup == section)
                    ++sectionEnd;
                while (pos < sectionEnd) {
                    const int count = (int)std::min((size_t)cols, sectionEnd - pos);
                    rows.push_back({false, pos, count, std::string()});
                    pos += (size_t)count;
                }
            }
        }
    }

    char recentBuf[2048] = {0};
    GetIniString("Emoji", "Recent", "", recentBuf, sizeof(recentBuf));
    std::string recentText(recentBuf);
    size_t recentAt = 0;
    while (recentAt < recentText.size() && g_recentEmojiNames.size() < 20) {
        size_t comma = recentText.find(',', recentAt);
        std::string recentName = recentText.substr(recentAt,
            comma == std::string::npos ? std::string::npos : comma - recentAt);
        if (!recentName.empty()) {
            for (size_t i = 0; i < g_twemojiPickerEntries.size(); ++i) {
                if (g_twemojiPickerEntries[i].name == recentName) {
                    g_recentEmojiNames.push_back(recentName);
                    break;
                }
            }
        }
        if (comma == std::string::npos) break;
        recentAt = comma + 1;
    }
}

static void RememberTwemoji(const std::string& name) {
    g_recentEmojiNames.erase(std::remove(g_recentEmojiNames.begin(), g_recentEmojiNames.end(), name),
        g_recentEmojiNames.end());
    g_recentEmojiNames.push_front(name);
    while (g_recentEmojiNames.size() > 20) g_recentEmojiNames.pop_back();
}

static void QueueTwemojiInsert(const std::string& utf8, const std::string& name) {
    g_pendingEmojiInsert = utf8;
    g_pendingEmojiName = name;
    if (g_emojiPickerCursorSnapshotValid) {
        g_pendingEmojiSelectionStart = g_emojiPickerSelectionStart;
        g_pendingEmojiSelectionEnd = g_emojiPickerSelectionEnd;
        g_inputCursorOverrideBytePos = g_emojiPickerCursorBytePos;
    } else {
        g_pendingEmojiSelectionStart = g_inputSelectionStart;
        g_pendingEmojiSelectionEnd = g_inputSelectionEnd;
        g_inputCursorOverrideBytePos = g_inputCursorBytePos;
    }
    g_pendingEmojiSelectionValid = true;
    g_inputCursorOverridePending = true;
    g_inputSelectionRestorePending = false;
    g_focusInput = true;
}

static float ImChatResolutionScale(float width, float height);

static void DrawTwemojiPicker(float inputX, float inputY, float inputW, float inputH) {
    if (!g_emojiPickerOpen) return;
    ScanTwemojiPickerAssets();
    const float screenW=ImGui::GetIO().DisplaySize.x, screenH=ImGui::GetIO().DisplaySize.y;
    const float pickerScale = ImChatResolutionScale(screenW, screenH);
    const float pickerW = (screenW < 984.0f * pickerScale ? screenW - 24.0f * pickerScale : 960.0f * pickerScale);
    const float pickerH = (screenH < 456.0f * pickerScale ? screenH - 24.0f * pickerScale : 432.0f * pickerScale);
    const float recentW = 200.0f * pickerScale;

    const float anchorCenterX = (g_emojiButtonLeft + g_emojiButtonRight) * 0.5f;
    float x = anchorCenterX - pickerW * 0.5f;
    float y = g_emojiButtonBottom + 8.0f * pickerScale;
    if (x < 8.0f * pickerScale) x = 8.0f * pickerScale;
    if (x + pickerW > screenW - 8.0f * pickerScale)
        x = screenW - pickerW - 8.0f * pickerScale;
    if (y + pickerH > screenH - 8.0f * pickerScale) {

        y = g_emojiButtonBottom + 4.0f * pickerScale;
    }
    if (y + pickerH > screenH - 8.0f * pickerScale)
        y = screenH - pickerH - 8.0f * pickerScale;
    if (y < 8.0f * pickerScale) y = 8.0f * pickerScale;
    g_emojiPickerLeft=x;g_emojiPickerTop=y;g_emojiPickerRight=x+pickerW;g_emojiPickerBottom=y+pickerH;
    ImGui::SetNextWindowPos(ImVec2(x,y),ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(pickerW,pickerH),ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,9.0f * pickerScale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(8.0f * pickerScale,8.0f * pickerScale));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(4.0f * pickerScale,3.0f * pickerScale));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(8.0f * pickerScale,4.0f * pickerScale));
    ImGui::PushStyleColor(ImGuiCol_WindowBg,ImVec4(0.075f,0.075f,0.075f,0.98f));
    ImGui::PushStyleColor(ImGuiCol_Border,ImVec4(0.30f,0.30f,0.30f,1.0f));
    ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(0.13f,0.13f,0.13f,1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ImVec4(0.24f,0.24f,0.24f,1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,ImVec4(0.32f,0.12f,0.12f,1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg,ImVec4(0.11f,0.11f,0.11f,1.0f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarBg,ImVec4(0.22f,0.22f,0.22f,0.96f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab,ImVec4(220.0f/255.0f,30.0f/255.0f,30.0f/255.0f,0.96f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered,ImVec4(235.0f/255.0f,45.0f/255.0f,45.0f/255.0f,1.0f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive,ImVec4(245.0f/255.0f,55.0f/255.0f,55.0f/255.0f,1.0f));
    ImGui::PushStyleColor(ImGuiCol_PopupBg,ImVec4(0.075f,0.075f,0.075f,0.99f));
    if(ImGui::Begin("##imchat_emoji_picker",nullptr,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoCollapse)){
        ImGui::SetWindowFontScale(pickerScale);
        ImGui::TextUnformatted("Recently used");ImGui::SameLine(recentW+10.0f);ImGui::TextUnformatted("All emoji");
        ImGui::SameLine(pickerW-34.0f);if(ImGui::SmallButton("X"))g_emojiPickerOpen=false;
        ImGui::Separator();
        ImGui::BeginChild("##emoji_recent_panel",ImVec2(recentW,0.0f),true);
        if(g_recentEmojiNames.empty())ImGui::TextWrapped("Your recently used emoji will appear here.");
        else for(size_t ri=0;ri<g_recentEmojiNames.size()&&ri<20;++ri){
            const std::string& recentName=g_recentEmojiNames[ri];
            if((ri%4)!=0)ImGui::SameLine(0.0f,2.0f * pickerScale);ImGui::PushID((int)(100000+ri));
            IDirect3DTexture9*tex=TwemojiGetTexture(recentName);
            bool clicked=tex?ImGui::ImageButton("##recent_emoji",(ImTextureID)tex,ImVec2(26.0f * pickerScale,26.0f * pickerScale),ImVec2(0,0),ImVec2(1,1),ImVec4(0,0,0,0),ImVec4(1,1,1,1)):ImGui::Button("?",ImVec2(26.0f * pickerScale,26.0f * pickerScale));
            if(clicked){QueueTwemojiInsert(TwemojiFileNameToUtf8(recentName),recentName);}
            ImGui::PopID();
        }
        ImGui::EndChild();ImGui::SameLine(0.0f,7.0f * pickerScale);
        ImGui::BeginChild("##emoji_all_panel", ImVec2(0.0f, 0.0f), true);
        const char*cats[9]={"Smileys","People","Animals/Nature","Food","Travel","Activities","Objects","Symbols","Flags"};
        const float panelW = ImGui::GetContentRegionAvail().x;
        const ImGuiStyle& tabStyle = ImGui::GetStyle();
        float labelsWidth = 0.0f;
        for (int ci = 0; ci < 9; ++ci)
            labelsWidth += ImGui::CalcTextSize(cats[ci]).x;
        const float fixedWidth = 9.0f * tabStyle.FramePadding.x * 2.0f + 8.0f * 2.0f;
        float tabScale = labelsWidth > 0.0f ? (panelW - fixedWidth) / labelsWidth : 1.0f;
        if (tabScale > 1.0f) tabScale = 1.0f;
        if (tabScale < 0.42f) tabScale = 0.42f;
        ImGui::SetWindowFontScale(tabScale);
        for (int ci = 0; ci < 9; ++ci) {
            if (ci > 0) ImGui::SameLine(0.0f, 2.0f);
            ImGui::PushID(ci);
            if (ImGui::SmallButton(cats[ci])) g_emojiCategory = ci;
            ImGui::PopID();
        }
        ImGui::SetWindowFontScale(pickerScale);
        ImGui::Separator();

        const std::vector<int>& visible = g_twemojiPickerByCategory[g_emojiCategory];

        if(visible.empty()) ImGui::TextUnformatted("No emoji available in this category.");
        else {
            const int cols = 11;
			const float cell = 28.0f * pickerScale;
            const float rowHeight=cell+2.0f*ImGui::GetStyle().FramePadding.y+ImGui::GetStyle().ItemSpacing.y;
            const int layoutIndex = (cols == 7) ? 0 : 1;
            const std::vector<EmojiPickerGridRow>& rows = g_twemojiPickerRows[g_emojiCategory][layoutIndex];

            ImGuiListClipper clip;
            clip.Begin((int)rows.size(),rowHeight);
            while(clip.Step()) {
                for(int ri=clip.DisplayStart;ri<clip.DisplayEnd;++ri) {
                    const EmojiPickerGridRow& row=rows[(size_t)ri];
                    if(row.header) {
                        const float startY=ImGui::GetCursorPosY();
                        ImGui::TextDisabled("%s",row.label.c_str());
                        const float textHeight=ImGui::GetCursorPosY()-startY;
                        const float headerFill=rowHeight-textHeight-ImGui::GetStyle().ItemSpacing.y;
                        if(headerFill>0.0f) ImGui::Dummy(ImVec2(1.0f,headerFill));
                        continue;
                    }
                    const float rowStartY=ImGui::GetCursorPosY();
                    for(int col=0;col<row.count;++col) {
                        const int entryIndex=visible[row.start+(size_t)col];
                        const TwemojiPickerEntry& entry=g_twemojiPickerEntries[(size_t)entryIndex];
                        if(col) ImGui::SameLine(0.0f,2.0f * pickerScale);
                        ImGui::PushID(entryIndex);
                        IDirect3DTexture9*tex=TwemojiGetTexture(entry.name);
                        bool clicked=tex?ImGui::ImageButton("##twemoji_item",(ImTextureID)tex,ImVec2(cell,cell),ImVec2(0,0),ImVec2(1,1),ImVec4(0,0,0,0),ImVec4(1,1,1,1)):ImGui::Button("?",ImVec2(cell,cell));
                        if (!entry.skinVariants.empty()) {
                            const ImVec2 itemMin = ImGui::GetItemRectMin();
                            const ImVec2 itemMax = ImGui::GetItemRectMax();
                            const float marker = 7.0f * pickerScale;
                            ImGui::GetWindowDrawList()->AddTriangleFilled(
                                ImVec2(itemMax.x - marker, itemMin.y),
                                ImVec2(itemMax.x, itemMin.y),
                                ImVec2(itemMax.x, itemMin.y + marker),
                                IM_COL32(150,150,150,235));
                            if (clicked) {
                                const float toneCell = 26.0f * pickerScale;
                                const float toneSpacing = 2.0f * pickerScale;
                                const int toneColumns = 6;
                                const float popupEstimateW = 8.0f * pickerScale +
                                    toneColumns * (toneCell + toneSpacing);
                                const int toneCount = (int)entry.skinVariants.size() + 1;
                                const int toneRows = (toneCount + toneColumns - 1) / toneColumns;
                                const float popupEstimateH = 16.0f * pickerScale +
                                    toneRows * (toneCell + 6.0f * pickerScale);
                                float popupX = itemMax.x + 4.0f * pickerScale;
                                if (popupX + popupEstimateW > screenW - 8.0f * pickerScale)
                                    popupX = itemMin.x - popupEstimateW - 4.0f * pickerScale;
                                if (popupX < 8.0f * pickerScale) popupX = 8.0f * pickerScale;
                                float popupY = itemMin.y;
                                if (popupY + popupEstimateH > screenH - 8.0f * pickerScale)
                                    popupY = screenH - popupEstimateH - 8.0f * pickerScale;
                                if (popupY < 8.0f * pickerScale) popupY = 8.0f * pickerScale;
                                ImGui::SetNextWindowPos(ImVec2(popupX, popupY), ImGuiCond_Appearing);
                                ImGui::OpenPopup("##skin_tone_popup");
                            }
                            if (ImGui::BeginPopup("##skin_tone_popup")) {
                                const float toneCell = 26.0f * pickerScale;
                                const int toneColumns = 6;
                                const float toneSpacing = 2.0f * pickerScale;
                                int toneColumn = 0;
                                auto drawToneChoice = [&](const TwemojiPickerEntry& toneEntry, int toneId) {
                                    if ((toneColumn % toneColumns) != 0)
                                        ImGui::SameLine(0.0f, toneSpacing);
                                    ++toneColumn;
                                    ImGui::PushID(toneId);
                                    IDirect3DTexture9* toneTexture = TwemojiGetTexture(toneEntry.name);
                                    bool toneClicked = toneTexture
                                        ? ImGui::ImageButton("##tone_choice",(ImTextureID)toneTexture,ImVec2(toneCell,toneCell),ImVec2(0,0),ImVec2(1,1),ImVec4(0,0,0,0),ImVec4(1,1,1,1))
                                        : ImGui::Button("?",ImVec2(toneCell,toneCell));
                                    if (toneClicked) {
                                        QueueTwemojiInsert(toneEntry.utf8, toneEntry.name);
                                        ImGui::CloseCurrentPopup();
                                    }
                                    ImGui::PopID();
                                };
                                drawToneChoice(entry, 0);
                                for (size_t toneIndex = 0; toneIndex < entry.skinVariants.size(); ++toneIndex) {
                                    const int variantIndex = entry.skinVariants[toneIndex];
                                    drawToneChoice(g_twemojiPickerEntries[(size_t)variantIndex], variantIndex + 1);
                                }
                                ImGui::EndPopup();
                            }
                        } else if(clicked) {
                            QueueTwemojiInsert(entry.utf8, entry.name);
                        }
                        ImGui::PopID();
                    }
                    const float used=ImGui::GetCursorPosY()-rowStartY;
                    const float rowFill=rowHeight-used-ImGui::GetStyle().ItemSpacing.y;
                    if(rowFill>0.0f) ImGui::Dummy(ImVec2(1.0f,rowFill));
                }
            }
        }
        ImGui::EndChild();
    }
    ImGui::End();ImGui::PopStyleColor(11);ImGui::PopStyleVar(4);
}
static float ImChatResolutionScale(float width, float height) {

    if (width < 1.0f || height < 1.0f) return 1.0f;
    float scale = std::min(width / 1920.0f, height / 1080.0f);
    if (scale < 0.75f) scale = 0.75f;
    if (scale > 1.10f) scale = 1.10f;
    return scale;
}

static std::vector<int> Utf8GraphemeBoundaries(const std::string& value) {
    std::vector<int> boundaries;
    boundaries.push_back(0);
    const std::vector<unsigned int> cps = Utf8ToCps(value);
    size_t bytePos = 0;
    unsigned int previous = 0;
    int regionalRun = 0;
    for (size_t i = 0; i < cps.size(); ++i) {
        const unsigned int cp = cps[i];
        const bool regional = cp >= 0x1F1E6 && cp <= 0x1F1FF;
        const bool extend = cp == 0x200D || cp == 0xFE0E || cp == 0xFE0F ||
            (cp >= 0x0300 && cp <= 0x036F) || (cp >= 0x1AB0 && cp <= 0x1AFF) ||
            (cp >= 0x1DC0 && cp <= 0x1DFF) || (cp >= 0x20D0 && cp <= 0x20FF) ||
            (cp >= 0xFE20 && cp <= 0xFE2F) || (cp >= 0x1F3FB && cp <= 0x1F3FF) ||
            (cp >= 0xE0020 && cp <= 0xE007F) || previous == 0x200D ||
            (regional && previous >= 0x1F1E6 && previous <= 0x1F1FF && (regionalRun & 1));
        if (i > 0 && !extend) boundaries.push_back((int)bytePos);
        bytePos += (size_t)Utf8BytesForCodepoint(cp);
        if (regional) ++regionalRun;
        else if (!extend) regionalRun = 0;
        previous = cp;
    }
    const int textBytes = (int)value.size();
    if (boundaries.back() != textBytes) boundaries.push_back(textBytes);
    return boundaries;
}

static int InputVisualCursorFromMouseX(const std::string& value, float mouseX,
                                       ImVec2 inputMin, ImVec2 inputMax,
                                       ImFont* font, float fontSize, float scale) {
    const std::vector<unsigned int> cps = Utf8ToCps(value);
    bool hasRtl = false;
    for (unsigned int cp : cps) {
        if (IsRtlChar(cp)) { hasRtl = true; break; }
        if ((cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') ||
            (cp >= '0' && cp <= '9')) break;
    }
    if (!hasRtl || !font) return (int)value.size();

    const std::vector<int> boundaries = Utf8GraphemeBoundaries(value);
    const float right = inputMax.x - 6.0f * scale;
    int bestByte = 0;
    float bestDistance = FLT_MAX;
    for (size_t i = 0; i < boundaries.size(); ++i) {
        const int bytePos = boundaries[i];
        const std::string prefix = value.substr(0, (size_t)bytePos);
        const std::string visualPrefix = ShapeAndRtlVisual(prefix);
        const float prefixWidth = DrawTwemojiText(nullptr, font, fontSize, ImVec2(0, 0),
            IM_COL32(255,255,255,255), visualPrefix, false);
        float caretX = right - prefixWidth;
        if (caretX < inputMin.x + 3.0f * scale) caretX = inputMin.x + 3.0f * scale;
        if (caretX > inputMax.x - 3.0f * scale) caretX = inputMax.x - 3.0f * scale;
        const float distance = (float)std::fabs((double)(mouseX - caretX));
        if (distance < bestDistance) { bestDistance = distance; bestByte = bytePos; }
    }
    return bestByte;
}

static void DrawChatUI(IDirect3DDevice9* dev) {
    SetCrashStage("DrawChatUI:begin");
    if (!g_imgui || !g_ctx || !dev) return;
    SyncFromCChat();

    if (GetAsyncKeyState(VK_F5) & 0x8000) g_hideForF5 = true;
    else g_hideForF5 = false;

    if (!g_cmdOpen && (GetAsyncKeyState(VK_TAB) & 0x8000)) g_hideForTab = true;
    else if (!(GetAsyncKeyState(VK_TAB) & 0x8000)) g_hideForTab = false;

    TickReleaseGate();

    EnsureInputPatchesActive();

    if (g_cmdOpen && g_cursorRestorePending) {
        ClipCursor(NULL);
        ReleaseCapture();
        EnsureInputPatchesActive();
        const bool nativeMode = CallNativeSampCursorMode(3, FALSE);
        if (!nativeMode) SetSampCursorMode(3, FALSE);
        SetSystemCursorHidden(false);
        ForceD3DCursorVisible(true);
        POINT restore = g_cursorRestorePos;
        bool havePosition = g_cursorRestorePosValid;
        if (!havePosition) havePosition = GetCursorPos(&restore) != FALSE;
        if (havePosition) {
            SetCursorPos(restore.x, restore.y);
            UpdateNativeD3DCursorFromScreen(restore);
        }
        g_cursorRestorePending = false;
        g_cursorRestorePosValid = false;
        TwemojiLog("FOCUS RESTORE APPLIED: nativeMode=%d position=%d", nativeMode ? 1 : 0, havePosition ? 1 : 0);
    }

    if (g_chatMode == MODE_OFF && !g_cmdOpen) return;

    if (IsGtaMenuActive()) return;
    if (g_hideForF5 || g_hideForTab) return;

    bool outline = (g_chatMode == MODE_FULL) || g_cmdOpen;
    ImGuiContext* prev = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(g_ctx);
    ImGuiIO& frameIo = ImGui::GetIO();
    frameIo.MouseDrawCursor = false;
    IDirect3DStateBlock9* sb = nullptr;
    if (FAILED(dev->CreateStateBlock(D3DSBT_ALL, &sb)) || !sb) {
        if (prev) ImGui::SetCurrentContext(prev);
        return;
    }
    g_twemojiLoadsThisFrame = 0;
    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    if (g_cmdOpen && !g_cursorRestorePending) {
        POINT currentScreenPos;
        if (GetCursorPos(&currentScreenPos)) UpdateNativeD3DCursorFromScreen(currentScreenPos);
    }
    if (g_cmdOpen && g_nativeCursorPosValid && g_hwnd) {
        POINT clientPos = g_nativeCursorScreenPos;
        if (ScreenToClient(g_hwnd, &clientPos))
            ImGui::GetIO().MousePos = ImVec2((float)clientPos.x, (float)clientPos.y);
    }
    ImGui::NewFrame();

    std::vector<Line> snap;
    const int visible = g_pageSize;
    int total = 0;
    int scroll = 0;
    int maxS = 0;
    int blankTop = 0;
    snap.reserve((size_t)visible);
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        total = (int)g_lines.size();
        scroll = g_scroll;
        maxS = MaxScroll(total);
        if (scroll > maxS) scroll = maxS;
        if (scroll < 0) scroll = 0;
        int end = total - scroll;
        if (end < 0) end = 0;
        int start = end - visible;
        if (start < 0) start = 0;
        if (total < visible && scroll == 0) {
            blankTop = visible - total;
            start = 0;
            end = total;
        }
        for (int i = start; i < end; ++i)
            snap.push_back(g_lines[(size_t)i]);
        g_scroll = scroll;
    }

    float sw = ImGui::GetIO().DisplaySize.x;
    float sh = ImGui::GetIO().DisplaySize.y;
    if (sw < 100) sw = 1280;
    const float uiScale = ImChatResolutionScale(sw, sh);
    const float lineH = g_lineH * uiScale;

    static bool layoutConfigLoaded = false;
    static int layoutPosX = 45, layoutPosY = 10, layoutRight = 550, layoutScale = 1;
    if (!layoutConfigLoaded) {
        layoutPosX = GetIniInt("Chat", "PosX", 45);
        layoutPosY = GetIniInt("Chat", "PosY", 10);
        layoutRight = GetIniInt("Chat", "Right", 550);
        layoutScale = GetIniInt("Chat", "ScaleWithRes", 1);
        layoutConfigLoaded = true;
    }
    float left = (float)layoutPosX * uiScale;
    float top = (float)layoutPosY * uiScale + lineH * 3.0f;
    float right = (float)layoutRight * uiScale;
    int scaleOn = layoutScale;
    if (scaleOn) {

        right += (1920.0f - 1024.0f) * 0.35f * uiScale;
        if (sw > 1920.0f * uiScale) {
            float extra = (sw - 1920.0f * uiScale) * 0.10f;
            const float maxExtra = 80.0f * uiScale;
            if (extra > maxExtra) extra = maxExtra;
            right += extra;
        }
    }
    if (right - left < 500.0f * uiScale) right = left + 500.0f * uiScale;
    if (right > sw * 0.55f) right = sw * 0.55f;
    if (right > sw - 40.0f * uiScale) right = sw - 40.0f * uiScale;

    float fontSize = g_fontPx * uiScale;
    ImFont* font = ImGui::GetFont();

    ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(sw, sh), ImGuiCond_Always);
    ImGui::Begin("##imchat", nullptr,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs |
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    float pageBottom = top + (float)visible * lineH + 2.0f * uiScale;
    dl->PushClipRect(ImVec2(0.0f, top - 2.0f * uiScale), ImVec2(sw, pageBottom), true);
    float y = top + (float)blankTop * lineH;
    for (size_t i = 0; i < snap.size(); ++i) {
        float used = DrawStockLine(dl, font, fontSize, left, y, right, snap[i], outline, g_showStamp != 0);
        y += used;
    }
    dl->PopClipRect();

    bool atBottom = (scroll == 0);
    bool showBar = (!atBottom) || g_cmdOpen;
    if (showBar && total > visible && !g_hideForF5) {
        float barW = 9.0f * uiScale;
        float barX = 18.0f * uiScale;
        float barTop = top + 2.0f * uiScale;
        float barH = (float)visible * lineH + 8.0f * uiScale;
        if (barH < 40.0f * uiScale) barH = 40.0f * uiScale;
        float radius = barW * 0.5f;
        dl->AddRectFilled(ImVec2(barX, barTop), ImVec2(barX + barW, barTop + barH), IM_COL32(20, 0, 0, 160), radius);
        float thumbRatio = (float)visible / (float)total;
        if (thumbRatio > 1.0f) thumbRatio = 1.0f;
        if (thumbRatio < 0.12f) thumbRatio = 0.12f;
        float thumbH = barH * thumbRatio;
        float travel = barH - thumbH;
        float t = maxS > 0 ? ((float)scroll / (float)maxS) : 0.0f;
        float thumbY = barTop + travel * (1.0f - t);
        dl->AddRectFilled(ImVec2(barX, thumbY), ImVec2(barX + barW, thumbY + thumbH), IM_COL32(220, 30, 30, 240), radius);
    }

    {
        SAMPInputR1* in = GetInputBoxR1();
        if (in) {
            if (in->m_bEnabled) {

                in->m_bEnabled = 0;
                in->m_szInput[0] = 0;
                CInput_Close();
                if (!g_cmdOpen) OpenChatInput();
            } else {
                in->m_bEnabled = 0;
                in->m_szInput[0] = 0;
            }
        }
        if (g_cmdOpen) {
            if (!g_keysDisabled) DisableGameKeys();
            SuppressGameMouseWhileChatOpen();

            SetD3DCursorVisible(true);
            ImGuiIO& io2 = ImGui::GetIO();
            io2.MouseDrawCursor = false;
            io2.WantCaptureKeyboard = true;
            io2.WantCaptureMouse = true;
            io2.WantTextInput = true;
        }
    }

    if (g_cmdOpen) {
        float ibLeft = 40.0f * uiScale;
        float stockY = 175.0f * (sh / 768.0f);
        if (stockY < pageBottom + 6.0f * uiScale) stockY = pageBottom + 6.0f * uiScale;
        float ibTop = stockY;

        float ibW = 794.0f * uiScale;
        if (sw > 1920.0f * uiScale) {
            float extra = (sw - 1920.0f * uiScale) * 0.08f;
            const float maxExtra = 40.0f * uiScale;
            if (extra > maxExtra) extra = maxExtra;
            ibW += extra;
        }
        if (ibW > sw - 124.0f * uiScale) ibW = sw - 124.0f * uiScale;
        float ibH = 40.0f * uiScale;

        ImGui::SetNextWindowPos(ImVec2(ibLeft, ibTop), ImGuiCond_Always);

        ImGui::SetNextWindowSize(ImVec2(ibW, ibH), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f * uiScale, 8.0f * uiScale));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 20.0f * uiScale);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.0f * uiScale);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f * uiScale, 3.0f * uiScale));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.02f, 0.02f, 0.02f, 0.94f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.08f, 0.08f, 0.08f, 0.50f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.25f, 0.25f, 0.25f, 1));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
        ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, ImVec4(0.85f, 0.12f, 0.12f, 0.70f));
        ImGui::Begin("##cmdbox", nullptr,
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
            ImGuiWindowFlags_NoBringToFrontOnFocus);
        ImGui::SetWindowFontScale(uiScale);

        const bool emojiPickerOpen = (GetTickCount() < g_emojiPickerGraceUntil) ||
            (GetAsyncKeyState(VK_LWIN) & 0x8000) || (GetAsyncKeyState(VK_RWIN) & 0x8000);
        if (g_focusInput && !emojiPickerOpen) {
            ImGui::SetWindowFocus();
            ImGui::SetKeyboardFocusHere(0);
            g_focusInput = false;
        }
        ImGui::SetNextItemWidth(ibW - 24.0f * uiScale);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1,1,1,0));
        ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, ImVec4(0,0,0,0));
        bool enter = ImGui::InputText("##in", g_inputBuf, sizeof(g_inputBuf),
            ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory | ImGuiInputTextFlags_CallbackAlways | ImGuiInputTextFlags_CallbackCharFilter,
            InputHistoryCallback);
        ImGui::PopStyleColor(2);

        ImVec2 inputRectMin = ImGui::GetItemRectMin();
        ImVec2 inputRectMax = ImGui::GetItemRectMax();
        g_inputRectLeft = inputRectMin.x; g_inputRectTop = inputRectMin.y;
        g_inputRectRight = inputRectMax.x; g_inputRectBottom = inputRectMax.y;
        g_inputTextActive = ImGui::IsItemActive();
        if (g_inputTextActive && frameIo.MouseClicked[0] && !frameIo.KeyShift &&
            frameIo.MousePos.x >= inputRectMin.x && frameIo.MousePos.x <= inputRectMax.x &&
            frameIo.MousePos.y >= inputRectMin.y && frameIo.MousePos.y <= inputRectMax.y) {
            const std::string currentInput(g_inputBuf);
            const std::vector<unsigned int> directionCps = Utf8ToCps(currentInput);
            bool hasRtlInput = false;
            for (unsigned int cp : directionCps) {
                if (IsRtlChar(cp)) { hasRtlInput = true; break; }
                if ((cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') ||
                    (cp >= '0' && cp <= '9')) break;
            }
            if (hasRtlInput) {
                g_inputCursorOverrideBytePos = InputVisualCursorFromMouseX(currentInput,
                    frameIo.MousePos.x, inputRectMin, inputRectMax, ImGui::GetFont(),
                    ImGui::GetFontSize(), uiScale);
                g_inputCursorOverridePending = true;
            }
        }
        if (!g_inputTextActive && !g_emojiPickerOpen)
            g_focusInput = true;

        g_inputLen = (int)strlen(g_inputBuf);
        {
            ImVec2 rmin = inputRectMin;
            ImVec2 rmax = inputRectMax;
            std::string visual = ShapeAndRtlVisual(std::string(g_inputBuf));
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImFont* font = ImGui::GetFont();
            float fsize = ImGui::GetFontSize();
            ImVec2 tsize = font->CalcTextSizeA(fsize, FLT_MAX, 0.0f, visual.c_str());
            float visualWidth = DrawTwemojiText(nullptr, font, fsize, ImVec2(0, 0), IM_COL32(255,255,255,255), visual, false);
            bool hasRtl = false;
            const std::vector<unsigned int> inputCpsForDirection = Utf8ToCps(std::string(g_inputBuf));
            for (unsigned int cp : inputCpsForDirection) {
                if (IsRtlChar(cp)) { hasRtl = true; break; }
                if ((cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') ||
                    (cp >= '0' && cp <= '9')) break;
            }

            dl->PushClipRect(rmin, rmax, true);
            float tx = hasRtl ? (rmax.x - 6.0f * uiScale - visualWidth) : (rmin.x + 4.0f * uiScale);
            if (tx < rmin.x + 4.0f * uiScale) tx = rmin.x + 4.0f * uiScale;
            float ty = rmin.y + (rmax.y - rmin.y - tsize.y) * 0.5f;

            int selA=g_inputSelectionStart, selB=g_inputSelectionEnd;
            if(selA>selB){int t=selA;selA=selB;selB=t;}
            int nbytes=(int)strlen(g_inputBuf);
            if(selA<0)selA=0;if(selB>nbytes)selB=nbytes;
            while(selA>0 && (((unsigned char)g_inputBuf[selA]&0xC0)==0x80))--selA;
            while(selB>0 && (((unsigned char)g_inputBuf[selB]&0xC0)==0x80))--selB;
            if(selB>selA) {
                std::string pre(g_inputBuf,(size_t)selA);
                std::string mid(g_inputBuf+selA,(size_t)(selB-selA));
                float aW=DrawTwemojiText(nullptr,font,fsize,ImVec2(0,0),IM_COL32(255,255,255,255),ShapeAndRtlVisual(pre),false);
                float mW=DrawTwemojiText(nullptr,font,fsize,ImVec2(0,0),IM_COL32(255,255,255,255),ShapeAndRtlVisual(mid),false);
                float sx=hasRtl ? (rmax.x-6.0f*uiScale-aW-mW) : (rmin.x+4.0f*uiScale+aW);
                dl->AddRectFilled(ImVec2(sx,ty),ImVec2(sx+mW,ty+tsize.y),IM_COL32(217,38,45,150));
            }
            DrawTwemojiText(dl, font, fsize, ImVec2(tx, ty), IM_COL32(255,255,255,255), visual, false);

            int cursorByte = g_inputCursorBytePos;
            const int inputBytes = (int)strlen(g_inputBuf);
            if (cursorByte < 0) cursorByte = 0;
            if (cursorByte > inputBytes) cursorByte = inputBytes;
            while (cursorByte > 0 &&
                   (((unsigned char)g_inputBuf[cursorByte] & 0xC0) == 0x80))
                --cursorByte;
            std::string prefix(g_inputBuf, (size_t)cursorByte);
            std::string visualPrefix = ShapeAndRtlVisual(prefix);
            float prefixW = DrawTwemojiText(nullptr, font, fsize, ImVec2(0, 0), IM_COL32(255,255,255,255), visualPrefix, false);
            float caretX = hasRtl ? (rmax.x - 6.0f * uiScale - prefixW) : (rmin.x + 4.0f * uiScale + prefixW);
            if (caretX < rmin.x + 3.0f * uiScale) caretX = rmin.x + 3.0f * uiScale;
            if (caretX > rmax.x - 3.0f * uiScale) caretX = rmax.x - 3.0f * uiScale;
            if ((GetTickCount() % 1000) < 550) {
                dl->AddLine(ImVec2(caretX, rmin.y + 5.0f * uiScale),
                            ImVec2(caretX, rmax.y - 5.0f * uiScale),
                            IM_COL32(255,255,255,255), 1.5f * uiScale);
            }
            dl->PopClipRect();
}

        g_emojiButtonLeft = ibLeft + ibW + 8.0f * uiScale;
        g_emojiButtonTop = ibTop + 4.0f * uiScale;
        g_emojiButtonRight = g_emojiButtonLeft + 50.0f * uiScale;
        g_emojiButtonBottom = g_emojiButtonTop + 32.0f * uiScale;
        ImDrawList* emojiDraw = ImGui::GetForegroundDrawList();
        const bool emojiHovered = ImGui::GetIO().MousePos.x >= g_emojiButtonLeft &&
            ImGui::GetIO().MousePos.x <= g_emojiButtonRight &&
            ImGui::GetIO().MousePos.y >= g_emojiButtonTop &&
            ImGui::GetIO().MousePos.y <= g_emojiButtonBottom;
        emojiDraw->AddRectFilled(ImVec2(g_emojiButtonLeft, g_emojiButtonTop),
            ImVec2(g_emojiButtonRight, g_emojiButtonBottom),
            emojiHovered ? IM_COL32(26, 26, 26, 255) : IM_COL32(4, 4, 4, 255), 6.0f);
        emojiDraw->AddRect(ImVec2(g_emojiButtonLeft, g_emojiButtonTop),
            ImVec2(g_emojiButtonRight, g_emojiButtonBottom), IM_COL32(64, 64, 64, 255), 6.0f * uiScale);
        const char* emojiLabel = "EMJ";
        ImFont* emojiButtonFont = ImGui::GetFont();
        const float emojiButtonFontSize = ImGui::GetFontSize();
        ImVec2 emojiTextSize = emojiButtonFont->CalcTextSizeA(emojiButtonFontSize, FLT_MAX, 0.0f, emojiLabel);
        emojiDraw->AddText(emojiButtonFont, emojiButtonFontSize,
            ImVec2(g_emojiButtonLeft + (50.0f * uiScale - emojiTextSize.x) * 0.5f,
                   g_emojiButtonTop + (32.0f * uiScale - emojiTextSize.y) * 0.5f),
            IM_COL32(255, 255, 255, 255), emojiLabel);
        if (enter) SubmitChatInput();
        ImGui::End();

        DrawTwemojiPicker(ibLeft, ibTop, ibW, ibH);
        ImGui::PopStyleColor(5);
        ImGui::PopStyleVar(4);
    }

    ImGui::End();
    ImGui::EndFrame();
    ImGui::Render();
    SetCrashStage("DrawChatUI:DX9Render");
    ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
    sb->Apply();
    sb->Release();
    if (prev) ImGui::SetCurrentContext(prev);
    SetCrashStage("idle");
}

static HRESULT WINAPI Hook_EndScene(IDirect3DDevice9* dev) {
    SetCrashStage("Hook_EndScene");
    if (g_ready) {
        if (!g_imgui) InitImGui(dev);
        if (g_imgui) { ReloadFontsIfNeeded(dev); DrawChatUI(dev); }
    }
    SetCrashStage("idle");
    return g_origEndScene ? g_origEndScene(dev) : D3D_OK;
}
static HRESULT WINAPI Hook_Reset(IDirect3DDevice9* dev, D3DPRESENT_PARAMETERS* pp) {
    if (g_imgui && g_ctx) {
        ImGuiContext* prev = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(g_ctx);
        ImGui_ImplDX9_InvalidateDeviceObjects();
        if (prev) ImGui::SetCurrentContext(prev);
    }
    HRESULT hr = g_origReset ? g_origReset(dev, pp) : D3D_OK;
    if (SUCCEEDED(hr)) {

        for (std::map<std::string, IDirect3DTexture9*>::iterator it = g_twemojiTextures.begin();
             it != g_twemojiTextures.end(); ) {
            if (!it->second) {
                std::map<std::string, IDirect3DTexture9*>::iterator failed = it++;
                g_twemojiTextures.erase(failed);
            } else {
                ++it;
            }
        }
    }
    if (SUCCEEDED(hr) && g_imgui && g_ctx) {
        ImGuiContext* prev = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(g_ctx);
        ImGui_ImplDX9_CreateDeviceObjects();
        if (prev) ImGui::SetCurrentContext(prev);
    }
    return hr;
}
static bool TryHookDevice() {
    if (!Readable((void*)kGtaDevicePtr, 4)) return false;
    IDirect3DDevice9* dev = *(IDirect3DDevice9**)kGtaDevicePtr;
    if (!dev || !Readable(dev, 0x20)) return false;
    void** vt = *(void***)dev;
    if (!Readable(vt, 43 * sizeof(void*)) || !Executable(vt[42])) return false;
    DWORD old, tmp;
    if (vt[42] != (void*)&Hook_EndScene) {
        if (ProtectRWX(&vt[42], sizeof(void*), &old)) {
            if (!g_origEndScene || (void*)g_origEndScene != vt[42]) g_origEndScene = (EndScene_t)vt[42];
            vt[42] = (void*)&Hook_EndScene;
            VirtualProtect(&vt[42], sizeof(void*), old, &tmp);
        }
    }
    if (Readable(&vt[16], 4) && Executable(vt[16]) && vt[16] != (void*)&Hook_Reset) {
        if (ProtectRWX(&vt[16], sizeof(void*), &old)) {
            if (!g_origReset || (void*)g_origReset != vt[16]) g_origReset = (Reset_t)vt[16];
            vt[16] = (void*)&Hook_Reset;
            VirtualProtect(&vt[16], sizeof(void*), old, &tmp);
        }
    }
    g_dev = dev;
    return true;
}

static HFONT WINAPI Hook_CreateFontA(int cHeight, int cWidth, int cEsc, int cOri, int cWeight,
    DWORD bIt, DWORD bUn, DWORD bSt, DWORD iCS, DWORD iOP, DWORD iCP, DWORD iQ, DWORD iPF, LPCSTR face)
{

    HFONT f = g_origCreateFontA(cHeight, cWidth, cEsc, cOri, cWeight, bIt, bUn, bSt,
        DEFAULT_CHARSET, iOP, iCP, ANTIALIASED_QUALITY, iPF, face ? face : "Arial");
    if (f) return f;
    return g_origCreateFontA(cHeight, cWidth, cEsc, cOri, cWeight, bIt, bUn, bSt, iCS, iOP, iCP, iQ, iPF, face);
}
static bool HookCreateFontInModule(HMODULE mod) {
    if (!mod) return false;
    BYTE* base = (BYTE*)mod;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)base;
    if (!Readable(dos, sizeof(*dos)) || dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    if (!Readable(nt, sizeof(IMAGE_NT_HEADERS32)) || nt->Signature != IMAGE_NT_SIGNATURE) return false;
    DWORD impRva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!impRva) return false;
    IMAGE_IMPORT_DESCRIPTOR* imp = (IMAGE_IMPORT_DESCRIPTOR*)(base + impRva);
    for (; Readable(imp, sizeof(*imp)) && imp->Name; imp++) {
        char* name = (char*)(base + imp->Name);
        if (!Readable(name, 8) || _stricmp(name, "gdi32.dll") != 0) continue;
        IMAGE_THUNK_DATA* thunk = (IMAGE_THUNK_DATA*)(base + imp->FirstThunk);
        IMAGE_THUNK_DATA* othunk = imp->OriginalFirstThunk ? (IMAGE_THUNK_DATA*)(base + imp->OriginalFirstThunk) : thunk;
        for (; Readable(thunk, 4) && thunk->u1.Function; thunk++, othunk++) {
            if (othunk->u1.Ordinal & IMAGE_ORDINAL_FLAG32) continue;
            IMAGE_IMPORT_BY_NAME* ibn = (IMAGE_IMPORT_BY_NAME*)(base + othunk->u1.AddressOfData);
            if (!Readable(ibn, 12) || strcmp(ibn->Name, "CreateFontA") != 0) continue;
            if ((void*)thunk->u1.Function == (void*)&Hook_CreateFontA) return true;
            DWORD old = 0;
            if (!ProtectRWX(&thunk->u1.Function, 4, &old)) return false;
            if (!g_origCreateFontA) g_origCreateFontA = (CreateFontA_t)thunk->u1.Function;
            thunk->u1.Function = (ULONG_PTR)&Hook_CreateFontA;
            DWORD tmp; VirtualProtect(&thunk->u1.Function, 4, old, &tmp);
            return true;
        }
    }
    return false;
}
static void InstallCreateFontHook() {

    int n = 0;
    if (HookCreateFontInModule((HMODULE)g_samp)) n++;
    if (HookCreateFontInModule(GetModuleHandleA(NULL))) n++;

    const char* dx[] = { "d3dx9_25.dll", "d3dx9_26.dll", "d3dx9_27.dll", "d3dx9_31.dll", "d3dx9_42.dll", "d3dx9_43.dll", nullptr };
    for (int i = 0; dx[i]; i++) {
        HMODULE m = GetModuleHandleA(dx[i]);
        if (m && HookCreateFontInModule(m)) n++;
    }
}
static bool GameLikelyInWorld() {
    if (!Readable((void*)0xB7CD98, 4)) return false;
    DWORD ped = *(DWORD*)0xB7CD98;
    return ped && Readable((void*)ped, 0x20);
}
static DWORD WINAPI Boot(LPVOID) {
    // Hooks and patched call sites point into this module. Pin it for the
    // lifetime of the game process so an external ASI loader cannot unload
    // executable code while those callbacks are still registered.
    HMODULE pinnedModule = nullptr;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
            (LPCSTR)&Boot, &pinnedModule)) {
        Log("Boot aborted: unable to pin module lifetime; no hooks installed");
        return 0;
    }
    g_self = pinnedModule;
    InitGameDir();
    SetCrashStage("Boot:begin");
    LoadIni();
    Log("Boot begin module=%p", g_self);
    ScanChatFonts();
    ResolveSampCfg();
    ReadSampCfg();
    Log("ImChat v63 + embedded Twemoji resources + low-overhead cursor/input");
    for (int i = 0; i < 180; i++) {
        HWND w = FindWindowA("Grand theft auto San Andreas", NULL);
        if (!w) w = FindWindowA(NULL, "GTA:SA:MP");
        if (w) { g_hwnd = w; break; }
        Sleep(500);
    }
    for (int i = 0; i < 90; i++) { if (GameLikelyInWorld()) break; Sleep(1000); }
    Sleep(4000);
    for (int i = 0; i < 60; i++) {
        HMODULE h = GetModuleHandleA("samp.dll");
        if (h) { g_samp = (DWORD)h; break; }
        Sleep(500);
    }
    if (!g_samp) { Log("Boot failed: samp.dll not found"); return 0; }
    Log("Boot found samp.dll base=%08X", g_samp);
    Sleep(1500);

    // Fail closed before touching client code when the expected GTA/SA-MP
    // memory layout is not present. The hooks below are build-specific.
    if (!EnsureGtaVersionOk()) {
        Log("Boot aborted: unsupported GTA executable layout; no hooks installed");
        SetCrashStage("idle");
        return 0;
    }
    SAMPInputR1* bootInput = GetInputBoxR1();
    if (!bootInput || bootInput->m_nCommandCount < 0 || bootInput->m_nCommandCount > 144) {
        Log("Boot aborted: SA-MP R1 input structure validation failed; no hooks installed");
        SetCrashStage("idle");
        return 0;
    }

    ResolveChat(); Log("Boot: ResolveChat done chat=%p", g_pChat);
    InstallAddEntry();
    InstallOpenHook();
    {
        SAMPInputR1* in = GetInputBoxR1();
        if (in) {
            Log("CInput %p sizeof=%d enabled_off=%d def_off=%d enabled=%d def=%p",
                in, (int)sizeof(SAMPInputR1),
                (int)offsetof(SAMPInputR1, m_bEnabled),
                (int)offsetof(SAMPInputR1, m_pDefaultCommand),
                in->m_bEnabled, in->m_pDefaultCommand);
        } else Log("CInput null at init");
    }
    PatchStockChatDraw();
    InstallCreateFontHook();
    ScanTwemojiPickerAssets();
    for (int i = 0; i < 30; i++) { if (TryHookDevice()) break; Sleep(300); }
    InterlockedExchange(&g_ready, 1);
    Log("ready v63 embedded Twemoji + lazy texture cache + crash-only logging");
    SetCrashStage("idle");
    for (;;) {

        ResolveChat(); SyncFromCChat(); ReadSampCfg();
        if (!g_aeOk) InstallAddEntry();
        if (!g_openHooked && !g_openHookBlocked) InstallOpenHook();
        TryHookDevice();
        ClampScroll();
        Sleep(1500);
    }
    return 0;
}
BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = hModule;
        DisableThreadLibraryCalls(hModule);
        if (InterlockedCompareExchange(&g_started, 1, 0) == 0) {
            HANDLE t = CreateThread(nullptr, 0, Boot, nullptr, 0, nullptr);
            if (t) CloseHandle(t);
        }
    }
    return TRUE;
}
