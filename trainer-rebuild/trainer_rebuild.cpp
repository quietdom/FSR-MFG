// trainer-rebuild: clean-room reconstruction of the original trainer's logic (non-ESP/aim slice).
// v5: MENYOO-style external menu (arrows + Enter toggles, Insert open/close),
// signature scan engine, Nova settings reader, feature framework.
#include <windows.h>
#include <psapi.h>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cctype>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include "trainer-patterns.h"

#pragma comment(lib, "psapi.lib")

static HMODULE g_self = nullptr;
static FILE* g_log = nullptr;
static uintptr_t g_siteAddr[kPatternCount] = {};
static unsigned char* g_imageBase = nullptr;
static DWORD g_imageSize = 0;
static int g_sitesResolved = 0;
static bool g_menuShown = false;
static int g_menuKey = VK_INSERT;
static HWND g_overlay = nullptr;
static std::unordered_set<std::string> g_novaEnabled;

// Menu state: columns 0=categories, 1=player options, 2=survival options.
static int g_selCol = 1;
static int g_selRow = 0;
static const char* kCategories[] = {
    "Players", "Player Options", "Vehicle Options", "Teleport Options",
    "Weapon Options", "Weather Options", "Time Options", "Object Spooner",
    "Misc Options", "Settings"
};
static const int kCategoryCount = 10;
// Center options (toggles). Entry 3 is an action (TP) - Enter triggers it.
static const char* kCenterOpts[] = {
    "Invincibility (God Mode)", "Infinite Stamina", "Never Wanted", "TP to Waypoint"
};
static const int kCenterCount = 4;
static const char* kRightOpts[] = {
    "Infinite Focus", "Wipe Crime-ID & Heat", "CCTV Shield", "Clean Blood & Dirt"
};
static const int kRightCount = 4;
static bool g_centerState[4] = {false, false, false, false};
static bool g_rightState[4] = {false, false, false, false};
static volatile LONG g_fps = 0;

enum WriteMode { MODE_NONE = 0, MODE_WRITE8, MODE_WRITE32, MODE_WRITEFLOAT, MODE_CALL1 };
struct FeatureDef {
    const char* novaKey;
    int site;
    int mode;
    uint32_t offset;
    uint32_t valueBits;
};
static const FeatureDef g_featureTable[1] = {{nullptr, -1, MODE_NONE, 0, 0}};
static const int kFeatureCount = 0;

static void Log(const char* fmt, ...) {
    if (!g_log) return;
    fprintf(g_log, "[%lu] ", (unsigned long)GetTickCount());
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
}

static std::string DirOfDll() {
    char path[MAX_PATH] = {};
    GetModuleFileNameA(g_self, path, MAX_PATH);
    std::string s(path);
    size_t p = s.find_last_of("\\/");
    return (p == std::string::npos) ? std::string(".") : s.substr(0, p);
}

static void LoadKeybindConfig() {
    std::string path = DirOfDll() + "\\trainer-rebuild.ini";
    FILE* f = fopen(path.c_str(), "r");
    if (!f) { Log("config: none at %s (default menu=INS)", path.c_str()); return; }
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        char* eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        std::string k(line), v(eq + 1);
        while (!v.empty() && (v.back() == '\n' || v.back() == '\r' || v.back() == ' ')) v.pop_back();
        if (k == "menu_key") {
            int vk = atoi(v.c_str());
            if (vk > 0) g_menuKey = vk;
        }
        // feature states: god=1 etc.
        if (k == "god") g_centerState[0] = (v == "1");
        else if (k == "stamina") g_centerState[1] = (v == "1");
        else if (k == "neverwanted") g_centerState[2] = (v == "1");
    }
    fclose(f);
    Log("config: menu_key=%d god=%d stamina=%d neverwanted=%d",
        g_menuKey, (int)g_centerState[0], (int)g_centerState[1], (int)g_centerState[2]);
}

static void SaveFeatureStates() {
    std::string path = DirOfDll() + "\\trainer-rebuild.ini";
    char buf[16];
    auto w = [&](const char* k, bool v) {
        snprintf(buf, sizeof(buf), "%d", v ? 1 : 0);
        WritePrivateProfileStringA("features", k, buf, path.c_str());
    };
    w("god", g_centerState[0]);
    w("stamina", g_centerState[1]);
    w("neverwanted", g_centerState[2]);
}

static bool KeyExcluded(const std::string& k) {
    return k.rfind("f.aim.", 0) == 0 || k.rfind("f.esp.", 0) == 0 ||
           k.rfind("f.tw.", 0) == 0 || k.rfind("f.wesp.", 0) == 0;
}

static void LoadNovaEnabled() {
    char local[MAX_PATH] = {};
    if (!GetEnvironmentVariableA("LOCALAPPDATA", local, MAX_PATH)) return;
    std::string path = std::string(local) + "\\Nova\\GTA6\\settings.ini";
    FILE* f = fopen(path.c_str(), "r");
    if (!f) { Log("nova settings: not found at %s", path.c_str()); return; }
    char line[1024];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] != 'f' || line[1] != '.') continue;
        char* eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        std::string k(line), v(eq + 1);
        while (!v.empty() && (v.back() == '\n' || v.back() == '\r' || v.back() == ' ')) v.pop_back();
        if (!v.empty() && v[0] == '1') g_novaEnabled.insert(k);
    }
    fclose(f);
    Log("nova settings: %zu enabled keys", g_novaEnabled.size());
}

static bool FindImageModule(HMODULE& outBase, DWORD& outSize) {
    HMODULE mods[1024];
    DWORD needed = 0;
    if (!EnumProcessModulesEx(GetCurrentProcess(), mods, sizeof(mods), &needed, LIST_MODULES_ALL))
        return false;
    DWORD count = needed / sizeof(HMODULE);
    for (DWORD i = 0; i < count; i++) {
        char name[MAX_PATH] = {};
        GetModuleBaseNameA(GetCurrentProcess(), mods[i], name, MAX_PATH);
        std::string n = name;
        for (auto& c : n) c = (char)tolower((unsigned char)c);
        if (n.find("larp-image") != std::string::npos || n.find("larp_image") != std::string::npos) {
            MODULEINFO mi = {};
            if (GetModuleInformation(GetCurrentProcess(), mods[i], &mi, sizeof(mi))) {
                outBase = (HMODULE)mi.lpBaseOfDll;
                outSize = (DWORD)mi.SizeOfImage;
                Log("image module: %s base=%p size=0x%lx", name, mi.lpBaseOfDll, (unsigned long)mi.SizeOfImage);
                return true;
            }
        }
    }
    return false;
}

static const unsigned char* ScanPattern(const unsigned char* base, size_t size, const Pat& pat) {
    if ((size_t)pat.n > size) return nullptr;
    int first = -1;
    for (int i = 0; i < pat.n; i++)
        if (pat.w[i] >= 0) { first = i; break; }
    if (first < 0) return nullptr;
    const unsigned char* begin = base + first;
    const unsigned char* end = base + size - pat.n + first;
    const unsigned char* cur = begin;
    while (cur <= end) {
        cur = (const unsigned char*)memchr(cur, (unsigned char)pat.w[first], (size_t)(end - cur) + 1);
        if (!cur) return nullptr;
        const unsigned char* cand = cur - first;
        bool ok = true;
        for (int i = 0; i < pat.n; i++) {
            if (pat.w[i] >= 0 && cand[i] != (unsigned char)pat.w[i]) { ok = false; break; }
        }
        if (ok) return cand;
        cur++;
    }
    return nullptr;
}

static void ApplyFeatures() {
    int applied = 0, queued = 0, excluded = 0;
    for (const auto& k : g_novaEnabled)
        if (KeyExcluded(k)) excluded++;
    for (int i = 0; i < kFeatureCount; i++) {
        const FeatureDef& fd = g_featureTable[i];
        if (!g_novaEnabled.count(fd.novaKey)) continue;
        if (fd.site < 0 || fd.site >= kPatternCount || !g_siteAddr[fd.site]) { queued++; continue; }
        unsigned char* dst = (unsigned char*)(g_siteAddr[fd.site] + fd.offset);
        DWORD oldProt = 0;
        if (!VirtualProtect(dst, 8, PAGE_EXECUTE_READWRITE, &oldProt)) { queued++; continue; }
        switch (fd.mode) {
            case MODE_WRITE8: *dst = (unsigned char)fd.valueBits; break;
            case MODE_WRITE32: *(uint32_t*)dst = fd.valueBits; break;
            case MODE_WRITEFLOAT: { float fv; memcpy(&fv, &fd.valueBits, 4); *(float*)dst = fv; break; }
            default: break;
        }
        DWORD tmp = 0;
        VirtualProtect(dst, 8, oldProt, &tmp);
        applied++;
    }
    Log("features: applied=%d queued(awaiting mapping)=%d excluded(aim/esp)=%d table=%d",
        applied, queued, excluded, kFeatureCount);
}

// --- MENYOO-style external menu (arrows navigate, Enter toggles, Insert open/close) ---
static void DrawHeader(HDC hdc, int x, int y, int w, const char* title) {
    RECT hdr{x, y, x + w, y + 46};
    HBRUSH hb = CreateSolidBrush(RGB(0, 200, 215));
    FillRect(hdc, &hdr, hb);
    DeleteObject(hb);
    SetTextColor(hdc, RGB(255, 255, 255));
    HFONT hf = CreateFontA(-26, 0, 0, 0, FW_BLACK, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                           DEFAULT_PITCH, "Arial Black");
    HGDIOBJ o = SelectObject(hdc, hf);
    SIZE sz;
    GetTextExtentPoint32A(hdc, title, (int)strlen(title), &sz);
    TextOutA(hdc, x + (w - sz.cx) / 2, y + 9, title, (int)strlen(title));
    SelectObject(hdc, o);
    DeleteObject(hf);
}

static void DrawRowSel(HDC hdc, int x, int y, int w, const char* label, bool selected, bool on, bool isAction) {
    if (selected) {
        HBRUSH b = CreateSolidBrush(RGB(235, 238, 245));
        RECT r{x, y, x + w, y + 28};
        FillRect(hdc, &r, b);
        DeleteObject(b);
        SetTextColor(hdc, RGB(10, 12, 18));
    } else {
        SetTextColor(hdc, RGB(225, 228, 235));
    }
    TextOutA(hdc, x + 10, y + 5, label, (int)strlen(label));
    if (!isAction) {
        // status dot right-aligned
        HBRUSH dot = CreateSolidBrush(on ? RGB(46, 204, 113) : RGB(220, 60, 60));
        RECT d{x + w - 26, y + 7, x + w - 12, y + 21};
        FillRect(hdc, &d, dot);
        DeleteObject(dot);
    } else {
        SetTextColor(hdc, selected ? RGB(10, 12, 18) : RGB(255, 196, 64));
        TextOutA(hdc, x + w - 62, y + 5, "[ENTER]", 7);
    }
}

static LRESULT CALLBACK OverlayProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ oldBmp = SelectObject(mem, bmp);

        HBRUSH bg = CreateSolidBrush(RGB(8, 10, 14));
        FillRect(mem, &rc, bg);
        DeleteObject(bg);

        HFONT font = CreateFontA(-18, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                 DEFAULT_PITCH, "Segoe UI");
        HFONT smallFont = CreateFontA(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                      DEFAULT_PITCH, "Segoe UI");
        HGDIOBJ oldFont = SelectObject(mem, font);
        SetBkMode(mem, TRANSPARENT);

        // Left column: MENYOO + categories
        DrawHeader(mem, 14, 14, 272, "MENYOO");
        int y = 72;
        for (int i = 0; i < kCategoryCount; i++) {
            DrawRowSel(mem, 14, y, 272, kCategories[i], g_selCol == 0 && g_selRow == i, false, true);
            y += 30;
        }
        // page bar
        HBRUSH pb = CreateSolidBrush(RGB(0, 200, 215));
        RECT pr{14, y + 4, 286, y + 28};
        FillRect(mem, &pr, pb);
        DeleteObject(pb);
        SetTextColor(mem, RGB(255, 255, 255));
        TextOutA(mem, 250, y + 8, "1 / 10", 6);

        // telemetry HUD under left column
        int ty = y + 44;
        SelectObject(mem, smallFont);
        SetTextColor(mem, RGB(0, 230, 190));
        TextOutA(mem, 14, ty, "LIVE TELEMETRY HUD", 18);
        ty += 24;
        SetTextColor(mem, RGB(120, 255, 170));
        char buf[256];
        snprintf(buf, sizeof(buf), "%ld FPS", (long)g_fps);
        TextOutA(mem, 14, ty, buf, (int)strlen(buf));
        ty += 22;
        SetTextColor(mem, RGB(200, 205, 215));
        snprintf(buf, sizeof(buf), "X: 0.0  Y: 0.0  Z: 0.0");
        TextOutA(mem, 14, ty, buf, (int)strlen(buf));
        ty += 22;
        snprintf(buf, sizeof(buf), "Sites %d/%d", g_sitesResolved, kPatternCount);
        TextOutA(mem, 14, ty, buf, (int)strlen(buf));
        SelectObject(mem, font);

        // Center column: Player Options
        DrawHeader(mem, 302, 14, 320, "Player Options");
        y = 72;
        for (int i = 0; i < kCenterCount; i++) {
            bool isAction = (i == 3);
            DrawRowSel(mem, 302, y, 320, kCenterOpts[i], g_selCol == 1 && g_selRow == i, g_centerState[i], isAction);
            y += 30;
        }
        SetTextColor(mem, RGB(255, 196, 64));
        TextOutA(mem, 312, y + 8, "God/TP effect: native route pending", 36);

        // Right column: Survival & Cores
        DrawHeader(mem, 638, 14, 320, "Survival & Cores");
        y = 72;
        for (int i = 0; i < kRightCount; i++) {
            DrawRowSel(mem, 638, y, 320, kRightOpts[i], g_selCol == 2 && g_selRow == i, g_rightState[i], false);
            y += 30;
        }
        SetTextColor(mem, RGB(140, 148, 165));
        snprintf(buf, sizeof(buf), "Nova keys: %zu", g_novaEnabled.size());
        TextOutA(mem, 648, y + 8, buf, (int)strlen(buf));

        // footer
        SetTextColor(mem, RGB(140, 148, 165));
        TextOutA(mem, 14, rc.bottom - 28, "Arrows navigate  |  Enter enable/disable  |  Insert close", 57);

        SelectObject(mem, oldFont);
        DeleteObject(font);
        DeleteObject(smallFont);
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, oldBmp);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static void MenuEnterAction() {
    if (g_selCol == 1) {
        if (g_selRow == 3) {
            Log("tp-to-waypoint requested via menu (native route pending)");
            return;
        }
        g_centerState[g_selRow] = !g_centerState[g_selRow];
        const char* names[3] = {"god", "stamina", "neverwanted"};
        Log("menu toggle %s -> %s", kCenterOpts[g_selRow], g_centerState[g_selRow] ? "ON" : "OFF");
        (void)names;
        SaveFeatureStates();
    } else if (g_selCol == 2) {
        g_rightState[g_selRow] = !g_rightState[g_selRow];
        Log("menu toggle %s -> %s", kRightOpts[g_selRow], g_rightState[g_selRow] ? "ON" : "OFF");
    }
    if (g_overlay) InvalidateRect(g_overlay, nullptr, TRUE);
}

static DWORD WINAPI OverlayThread(void*) {
    WNDCLASSEXA wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = OverlayProc;
    wc.hInstance = g_self;
    wc.lpszClassName = "trainer_overlay";
    RegisterClassExA(&wc);
    g_overlay = CreateWindowExA(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
                                wc.lpszClassName, "trainer-rebuild", WS_POPUP,
                                32, 32, 980, 560, nullptr, nullptr, g_self, nullptr);
    if (!g_overlay) { Log("overlay: create failed"); return 1; }
    SetLayeredWindowAttributes(g_overlay, 0, 232, LWA_ALPHA);
    Log("overlay: created (hidden until Insert)");

    auto pressed = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
    bool pMenu = false, pUp = false, pDown = false, pLeft = false, pRight = false, pEnter = false;
    long frames = 0;
    ULONGLONG lastTick = GetTickCount64();
    MSG msg;
    while (true) {
        while (PeekMessageA(&msg, g_overlay, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        frames++;
        ULONGLONG now = GetTickCount64();
        if (now - lastTick >= 1000) {
            g_fps = frames;
            frames = 0;
            lastTick = now;
            if (g_menuShown && g_overlay) InvalidateRect(g_overlay, nullptr, TRUE);
        }
        bool m = pressed(g_menuKey);
        bool up = pressed(VK_UP), down = pressed(VK_DOWN);
        bool left = pressed(VK_LEFT), right = pressed(VK_RIGHT), enter = pressed(VK_RETURN);
        if (m && !pMenu) {
            g_menuShown = !g_menuShown;
            ShowWindow(g_overlay, g_menuShown ? SW_SHOWNOACTIVATE : SW_HIDE);
            Log("menu toggle -> %s", g_menuShown ? "shown" : "hidden");
            if (g_menuShown) InvalidateRect(g_overlay, nullptr, TRUE);
        }
        if (g_menuShown) {
            int maxRow = (g_selCol == 0 ? kCategoryCount : (g_selCol == 1 ? kCenterCount : kRightCount)) - 1;
            if (up && !pUp) { g_selRow = (g_selRow + maxRow) % (maxRow + 1); InvalidateRect(g_overlay, nullptr, TRUE); }
            if (down && !pDown) { g_selRow = (g_selRow + 1) % (maxRow + 1); InvalidateRect(g_overlay, nullptr, TRUE); }
            if (left && !pLeft) { g_selCol = (g_selCol + 2) % 3; g_selRow = 0; InvalidateRect(g_overlay, nullptr, TRUE); }
            if (right && !pRight) { g_selCol = (g_selCol + 1) % 3; g_selRow = 0; InvalidateRect(g_overlay, nullptr, TRUE); }
            if (enter && !pEnter) MenuEnterAction();
        }
        pMenu = m; pUp = up; pDown = down; pLeft = left; pRight = right; pEnter = enter;
        Sleep(8);
    }
    return 0;
}

static DWORD WINAPI InitThread(void*) {
    std::string logPath = DirOfDll() + "\\trainer-rebuild.log";
    g_log = fopen(logPath.c_str(), "a");
    Log("trainer-rebuild v5 loaded, patterns=%d", kPatternCount);
    LoadKeybindConfig();
    LoadNovaEnabled();

    HANDLE ov = CreateThread(nullptr, 0, OverlayThread, nullptr, 0, nullptr);
    if (ov) CloseHandle(ov);

    HMODULE base = nullptr;
    DWORD size = 0;
    for (int i = 0; i < 360 && !FindImageModule(base, size); i++) {
        if (i % 20 == 0) Log("waiting for larp-image module (%d s)", i / 2);
        Sleep(500);
    }
    if (!base) { Log("ERROR: larp-image module not found"); return 1; }
    g_imageBase = (unsigned char*)base;
    g_imageSize = size;

    int found = 0;
    for (int i = 0; i < kPatternCount; i++) {
        const Pat& pat = kPatterns[i];
        const unsigned char* hit = ScanPattern(g_imageBase, size, pat);
        if (hit) {
            found++;
            g_siteAddr[i] = (uintptr_t)hit;
            Log("[%d] disp %s len %d -> RVA 0x%llx", i, pat.disp, pat.n,
                (unsigned long long)(hit - g_imageBase));
        } else {
            Log("[%d] disp %s len %d NOTFOUND", i, pat.disp, pat.n);
        }
    }
    g_sitesResolved = found;
    if (g_overlay) InvalidateRect(g_overlay, nullptr, TRUE);
    Log("scan done: %d/%d sites resolved", found, kPatternCount);
    ApplyFeatures();
    Log("v5 ready: Insert menu, arrows navigate, Enter toggles");
    for (;;) {
        Sleep(1000);
        if (kFeatureCount > 0) ApplyFeatures();
    }
    return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = hModule;
        DisableThreadLibraryCalls(hModule);
        HANDLE th = CreateThread(nullptr, 0, InitThread, nullptr, 0, nullptr);
        if (th) CloseHandle(th);
    }
    return TRUE;
}
