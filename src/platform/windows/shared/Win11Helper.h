#pragma once
#include <windows.h>
#include <shellapi.h>

namespace CayIME {
namespace Win11 {

// ---------------------------------------------------------------------------
// 1. Performance: Disable EcoQoS / Efficiency Mode on Windows 11 (26H2)
//    Ensures low-level keyboard hook stays on performance cores with minimal latency.
// ---------------------------------------------------------------------------
inline void DisableEcoQoS() {
    typedef BOOL(WINAPI* SetProcessInformationFn)(HANDLE, PROCESS_INFORMATION_CLASS, LPVOID, DWORD);
    HMODULE hKernel32 = GetModuleHandleW(L"kernel32.dll");
    if (!hKernel32) return;
    auto pSetProcInfo = reinterpret_cast<SetProcessInformationFn>(
        GetProcAddress(hKernel32, "SetProcessInformation"));
    if (!pSetProcInfo) return;

    PROCESS_POWER_THROTTLING_STATE throttling = {};
    throttling.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    throttling.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
    throttling.StateMask = 0; // 0 = disable power throttling (high QoS)
    pSetProcInfo(GetCurrentProcess(), ProcessPowerThrottling, &throttling, sizeof(throttling));
}

// ---------------------------------------------------------------------------
// 2. Theme Detection: Apps & System Light/Dark Mode
// ---------------------------------------------------------------------------
inline bool IsSystemLightTheme() {
    HKEY hKey = nullptr;
    DWORD value = 1; // default light
    DWORD size = sizeof(value);
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        RegQueryValueExW(hKey, L"SystemUsesLightTheme", nullptr, nullptr,
                         reinterpret_cast<LPBYTE>(&value), &size);
        RegCloseKey(hKey);
    }
    return value != 0;
}

inline bool IsAppsDarkMode() {
    HKEY hKey = nullptr;
    DWORD value = 1; // 1 = light, 0 = dark
    DWORD size = sizeof(value);
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, nullptr,
                         reinterpret_cast<LPBYTE>(&value), &size);
        RegCloseKey(hKey);
    }
    return value == 0;
}

// ---------------------------------------------------------------------------
// 3. DWM Styling: Dark Titlebar, Rounded Corners, Mica Backdrop (Win11 26H2)
//    Loaded dynamically to keep zero hard dependency on dwmapi.dll / uxtheme.dll.
// ---------------------------------------------------------------------------
inline void ApplyWindowTheme(HWND hWnd, bool enableMica = false) {
    if (!hWnd) return;

    HMODULE hDwm = LoadLibraryW(L"dwmapi.dll");
    if (hDwm) {
        typedef HRESULT(WINAPI* DwmSetWindowAttributeFn)(HWND, DWORD, LPCVOID, DWORD);
        auto pDwmSetAttr = reinterpret_cast<DwmSetWindowAttributeFn>(
            GetProcAddress(hDwm, "DwmSetWindowAttribute"));
        if (pDwmSetAttr) {
            BOOL dark = IsAppsDarkMode() ? TRUE : FALSE;
            // DWMWA_USE_IMMERSIVE_DARK_MODE = 20
            pDwmSetAttr(hWnd, 20, &dark, sizeof(dark));

            // DWMWA_WINDOW_CORNER_PREFERENCE = 33, DWMWCP_ROUND = 2
            DWORD cornerPref = 2;
            pDwmSetAttr(hWnd, 33, &cornerPref, sizeof(cornerPref));

            if (enableMica) {
                // DWMWA_SYSTEMBACKDROP_TYPE = 38, DWMSBT_MAINWINDOW (Mica) = 2
                DWORD backdrop = 2;
                pDwmSetAttr(hWnd, 38, &backdrop, sizeof(backdrop));
            }
        }
        FreeLibrary(hDwm);
    }
}

inline void ApplyChildControlsTheme(HWND hParent) {
    if (!hParent) return;
    HMODULE hUxTheme = LoadLibraryW(L"uxtheme.dll");
    if (!hUxTheme) return;

    typedef HRESULT(WINAPI* SetWindowThemeFn)(HWND, LPCWSTR, LPCWSTR);
    auto pSetWindowTheme = reinterpret_cast<SetWindowThemeFn>(
        GetProcAddress(hUxTheme, "SetWindowTheme"));
    if (pSetWindowTheme) {
        const wchar_t* themeName = IsAppsDarkMode() ? L"DarkMode_Explorer" : L"Explorer";
        struct EnumCtx {
            SetWindowThemeFn fn;
            const wchar_t* theme;
        } ctx = { pSetWindowTheme, themeName };

        EnumChildWindows(hParent, [](HWND hChild, LPARAM lParam) -> BOOL {
            auto* c = reinterpret_cast<EnumCtx*>(lParam);
            c->fn(hChild, c->theme, nullptr);
            return TRUE;
        }, reinterpret_cast<LPARAM>(&ctx));
    }
    FreeLibrary(hUxTheme);
}

// ---------------------------------------------------------------------------
// 4. Taskbar 26H2 Repositioning-Aware Context Menu Alignment
//    Supports Bottom, Top, Left, and Right taskbars cleanly.
// ---------------------------------------------------------------------------
inline UINT GetTrayMenuAlignFlags(POINT pt) {
    UINT flags = TPM_RIGHTBUTTON;
    HMONITOR hMon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(hMon, &mi)) {
        int midX = (mi.rcMonitor.left + mi.rcMonitor.right) / 2;
        int midY = (mi.rcMonitor.top + mi.rcMonitor.bottom) / 2;
        flags |= (pt.x > midX) ? TPM_RIGHTALIGN : TPM_LEFTALIGN;
        flags |= (pt.y > midY) ? TPM_BOTTOMALIGN : TPM_TOPALIGN;
    } else {
        flags |= TPM_BOTTOMALIGN | TPM_LEFTALIGN;
    }
    return flags;
}

// ---------------------------------------------------------------------------
// 5. High-DPI Safe Tray Icon (Zero-CRT friendly, no fixed 256-byte mask overflow)
// ---------------------------------------------------------------------------
inline int GetSystemTrayIconSize() {
    typedef UINT(WINAPI* GetDpiForSystemFn)();
    typedef int(WINAPI* GetSystemMetricsForDpiFn)(int, UINT);
    HMODULE hUser32 = GetModuleHandleW(L"user32.dll");
    if (hUser32) {
        auto pGetDpi = reinterpret_cast<GetDpiForSystemFn>(GetProcAddress(hUser32, "GetDpiForSystem"));
        auto pGetMetricsDpi = reinterpret_cast<GetSystemMetricsForDpiFn>(GetProcAddress(hUser32, "GetSystemMetricsForDpi"));
        if (pGetDpi && pGetMetricsDpi) {
            UINT dpi = pGetDpi();
            int sz = pGetMetricsDpi(SM_CXSMICON, dpi);
            if (sz > 0) return sz;
        }
    }
    int sz = GetSystemMetrics(SM_CXSMICON);
    return (sz > 0) ? sz : 16;
}

inline HICON CreateDpiAwareTrayIcon(COLORREF bgColor, const wchar_t* label = L"V") {
    int size = GetSystemTrayIconSize();
    if (size < 16) size = 16;
    if (size > 128) size = 128;

    HDC hdcScreen = GetDC(nullptr);
    HDC hMemDC = CreateCompatibleDC(hdcScreen);

    // 32-bit DIB section (no fixed-size monochrome mask buffer overflow)
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = size;
    bmi.bmiHeader.biHeight = -size; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    DWORD* pixels = nullptr;
    HBITMAP hColorBmp = CreateDIBSection(hdcScreen, &bmi, DIB_RGB_COLORS, reinterpret_cast<void**>(&pixels), nullptr, 0);
    if (!hColorBmp || !pixels) {
        DeleteDC(hMemDC);
        ReleaseDC(nullptr, hdcScreen);
        return nullptr;
    }

    HBITMAP hOldBmp = (HBITMAP)SelectObject(hMemDC, hColorBmp);

    // Fill background with rounded rectangle
    RECT rect = { 0, 0, size, size };
    HBRUSH hClear = CreateSolidBrush(RGB(0, 0, 0));
    FillRect(hMemDC, &rect, hClear);
    DeleteObject(hClear);

    int radius = size / 4;
    if (radius < 3) radius = 3;
    HBRUSH hBgBrush = CreateSolidBrush(bgColor);
    HPEN hNullPen = (HPEN)GetStockObject(NULL_PEN);
    HBRUSH hOldBrush = (HBRUSH)SelectObject(hMemDC, hBgBrush);
    HPEN hOldPen = (HPEN)SelectObject(hMemDC, hNullPen);
    RoundRect(hMemDC, 0, 0, size + 1, size + 1, radius * 2, radius * 2);
    SelectObject(hMemDC, hOldPen);
    SelectObject(hMemDC, hOldBrush);
    DeleteObject(hBgBrush);

    // Draw crisp label using Segoe UI Variable / Segoe UI
    SetTextColor(hMemDC, RGB(255, 255, 255));
    SetBkMode(hMemDC, TRANSPARENT);
    int fontHeight = -(size * 72 / 100);
    HFONT hFont = CreateFontW(fontHeight, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    HFONT hOldFont = (HFONT)SelectObject(hMemDC, hFont);
    DrawTextW(hMemDC, label, -1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hMemDC, hOldFont);
    DeleteObject(hFont);
    SelectObject(hMemDC, hOldBmp);

    // Set alpha channel to opaque for drawn pixels, transparent for corners
    for (int i = 0; i < size * size; ++i) {
        if ((pixels[i] & 0x00FFFFFF) != 0) {
            pixels[i] |= 0xFF000000;
        } else {
            pixels[i] = 0x00000000;
        }
    }

    // Empty mask bitmap (alpha channel in 32-bit hColorBmp controls transparency)
    HBITMAP hMaskBmp = CreateBitmap(size, size, 1, 1, nullptr);

    ICONINFO ii = {};
    ii.fIcon = TRUE;
    ii.hbmMask = hMaskBmp;
    ii.hbmColor = hColorBmp;
    HICON hIcon = CreateIconIndirect(&ii);

    DeleteObject(hMaskBmp);
    DeleteObject(hColorBmp);
    DeleteDC(hMemDC);
    ReleaseDC(nullptr, hdcScreen);

    return hIcon;
}

} // namespace Win11
} // namespace CayIME
