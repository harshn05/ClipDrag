#include <cstring>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include "resource.h"
#include <algorithm>
#include <limits>

namespace {
constexpr int HOTKEY_ID = 1;
constexpr UINT HOTKEY_MODIFIERS = MOD_CONTROL | MOD_SHIFT | MOD_NOREPEAT;
constexpr UINT HOTKEY_KEY = 'X';
constexpr BYTE DIM_ALPHA = 95;
constexpr UINT WM_TRAY = WM_APP + 1;
constexpr UINT TRAY_ID = 1;
constexpr UINT MENU_CAPTURE = 100;
constexpr UINT MENU_EXIT = 101;
constexpr UINT_PTR CAPTURE_TIMER = 1;

HINSTANCE g_instance = nullptr;
HWND g_overlay = nullptr;
HBITMAP g_desktopBitmap = nullptr;
HBITMAP g_dimBitmap = nullptr;
HBITMAP g_backBuffer = nullptr;
UINT g_taskbarCreated = 0;
int g_virtualX = 0;
int g_virtualY = 0;
int g_virtualWidth = 0;
int g_virtualHeight = 0;
bool g_dragging = false;
bool g_hotkeyRegistered = false;
POINT g_start{ 0, 0 };
POINT g_current{ 0, 0 };

RECT SelectionRect()
{
    return RECT{
        (std::min)(g_start.x, g_current.x),
        (std::min)(g_start.y, g_current.y),
        // RECT right/bottom are exclusive: include the pixel under the cursor.
        (std::max)(g_start.x, g_current.x) + 1,
        (std::max)(g_start.y, g_current.y) + 1
    };
}

using SetDpiAwarenessContextFn = BOOL(WINAPI*)(HANDLE);

template <typename Fn>
Fn LoadProc(HMODULE module, const char* name)
{
    FARPROC proc = GetProcAddress(module, name);
    Fn function = nullptr;
    static_assert(sizeof(function) == sizeof(proc));
    std::memcpy(&function, &proc, sizeof(function));
    return function;
}

void SetBestAvailableDpiAwareness()
{
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        const auto setDpiContext =
            LoadProc<SetDpiAwarenessContextFn>(user32, "SetProcessDpiAwarenessContext");
        HANDLE perMonitorV2 = reinterpret_cast<HANDLE>(static_cast<INT_PTR>(-4));
        if (setDpiContext && setDpiContext(perMonitorV2))
            return;
    }
    SetProcessDPIAware();
}

bool IsValidGdiObject(HGDIOBJ object)
{
    return object != nullptr && object != HGDI_ERROR;
}

void FreeBitmap(HBITMAP& bitmap)
{
    if (bitmap) {
        DeleteObject(bitmap);
        bitmap = nullptr;
    }
}

void ReleaseDesktopBitmap()
{
    FreeBitmap(g_desktopBitmap);
    FreeBitmap(g_dimBitmap);
    FreeBitmap(g_backBuffer);
}

// Builds the darkened copy of the snapshot and the back buffer used for painting.
bool CreateOverlayBitmaps(HDC screenDC)
{
    HDC sourceDC = CreateCompatibleDC(screenDC);
    HDC dimDC = CreateCompatibleDC(screenDC);
    HDC blackDC = CreateCompatibleDC(screenDC);
    HBITMAP black = CreateCompatibleBitmap(screenDC, 1, 1);
    g_dimBitmap = CreateCompatibleBitmap(screenDC, g_virtualWidth, g_virtualHeight);
    g_backBuffer = CreateCompatibleBitmap(screenDC, g_virtualWidth, g_virtualHeight);
    bool ok = false;

    if (sourceDC && dimDC && blackDC && black && g_dimBitmap && g_backBuffer) {
        HGDIOBJ oldSource = SelectObject(sourceDC, g_desktopBitmap);
        HGDIOBJ oldDim = SelectObject(dimDC, g_dimBitmap);
        HGDIOBJ oldBlack = SelectObject(blackDC, black);
        const bool sourceSelected = IsValidGdiObject(oldSource);
        const bool dimSelected = IsValidGdiObject(oldDim);
        const bool blackSelected = IsValidGdiObject(oldBlack);

        if (sourceSelected && dimSelected && blackSelected) {
            const BLENDFUNCTION blend{ AC_SRC_OVER, 0, DIM_ALPHA, 0 };
            ok = PatBlt(blackDC, 0, 0, 1, 1, BLACKNESS)
                && BitBlt(dimDC, 0, 0, g_virtualWidth, g_virtualHeight,
                          sourceDC, 0, 0, SRCCOPY)
                && AlphaBlend(dimDC, 0, 0, g_virtualWidth, g_virtualHeight,
                              blackDC, 0, 0, 1, 1, blend);
        }

        if (sourceSelected) SelectObject(sourceDC, oldSource);
        if (dimSelected) SelectObject(dimDC, oldDim);
        if (blackSelected) SelectObject(blackDC, oldBlack);
    }

    FreeBitmap(black);
    if (sourceDC)
        DeleteDC(sourceDC);
    if (dimDC)
        DeleteDC(dimDC);
    if (blackDC)
        DeleteDC(blackDC);
    return ok;
}

bool CaptureDesktop()
{
    g_virtualX = GetSystemMetrics(SM_XVIRTUALSCREEN);
    g_virtualY = GetSystemMetrics(SM_YVIRTUALSCREEN);
    g_virtualWidth = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    g_virtualHeight = GetSystemMetrics(SM_CYVIRTUALSCREEN);

    if (g_virtualWidth <= 0 || g_virtualHeight <= 0)
        return false;

    HDC screenDC = GetDC(nullptr);
    if (!screenDC)
        return false;

    HDC memoryDC = CreateCompatibleDC(screenDC);
    HBITMAP bitmap = CreateCompatibleBitmap(screenDC, g_virtualWidth, g_virtualHeight);
    bool ok = false;

    if (memoryDC && bitmap) {
        HGDIOBJ old = SelectObject(memoryDC, bitmap);
        if (IsValidGdiObject(old)) {
            ok = BitBlt(memoryDC, 0, 0, g_virtualWidth, g_virtualHeight,
                        screenDC, g_virtualX, g_virtualY, SRCCOPY | CAPTUREBLT) != FALSE;
            SelectObject(memoryDC, old);
        }
    }

    if (memoryDC)
        DeleteDC(memoryDC);
    ReleaseDC(nullptr, screenDC);

    if (!ok) {
        FreeBitmap(bitmap);
        return false;
    }

    ReleaseDesktopBitmap();
    g_desktopBitmap = bitmap;

    screenDC = GetDC(nullptr);
    ok = screenDC && CreateOverlayBitmaps(screenDC);
    if (screenDC)
        ReleaseDC(nullptr, screenDC);
    if (!ok)
        ReleaseDesktopBitmap();
    return ok;
}

// Converts the selected device-dependent bitmap to a top-down 32-bit DIB.
// CF_DIB is widely supported by applications that do not consume CF_BITMAP.
HGLOBAL CreateDibClipboardData(HBITMAP bitmap, int width, int height, HDC screenDC)
{
    if (!bitmap || width <= 0 || height <= 0)
        return nullptr;

    const size_t maxPixelBytes = (std::numeric_limits<size_t>::max)() -
                                 sizeof(BITMAPINFOHEADER);
    const size_t rowCount = static_cast<size_t>(height);
    if (static_cast<size_t>(width) > maxPixelBytes / 4u / rowCount)
        return nullptr;

    const size_t pixelBytes = static_cast<size_t>(width) * rowCount * 4u;
    if (pixelBytes > (std::numeric_limits<DWORD>::max)())
        return nullptr;

    const SIZE_T totalBytes = sizeof(BITMAPINFOHEADER) + pixelBytes;
    HGLOBAL dib = GlobalAlloc(GMEM_MOVEABLE, totalBytes);
    if (!dib)
        return nullptr;

    auto* info = static_cast<BITMAPINFO*>(GlobalLock(dib));
    if (!info) {
        GlobalFree(dib);
        return nullptr;
    }

    info->bmiHeader = {};
    info->bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info->bmiHeader.biWidth = width;
    info->bmiHeader.biHeight = -height; // top-down rows
    info->bmiHeader.biPlanes = 1;
    info->bmiHeader.biBitCount = 32;
    info->bmiHeader.biCompression = BI_RGB;
    info->bmiHeader.biSizeImage = static_cast<DWORD>(pixelBytes);

    BYTE* pixels = reinterpret_cast<BYTE*>(info) + sizeof(BITMAPINFOHEADER);
    const int lines = GetDIBits(screenDC, bitmap, 0, static_cast<UINT>(height),
                                pixels, info, DIB_RGB_COLORS);
    GlobalUnlock(dib);

    if (lines != height) {
        GlobalFree(dib);
        return nullptr;
    }
    return dib;
}

bool CopySelectionToClipboard(const RECT& r)
{
    const int width = r.right - r.left;
    const int height = r.bottom - r.top;
    if (!g_desktopBitmap || width < 2 || height < 2)
        return false;

    HDC screenDC = GetDC(nullptr);
    if (!screenDC)
        return false;

    HDC sourceDC = CreateCompatibleDC(screenDC);
    HDC targetDC = CreateCompatibleDC(screenDC);
    HBITMAP cropped = CreateCompatibleBitmap(screenDC, width, height);
    bool copied = false;

    if (sourceDC && targetDC && cropped) {
        HGDIOBJ oldSource = SelectObject(sourceDC, g_desktopBitmap);
        HGDIOBJ oldTarget = SelectObject(targetDC, cropped);
        const bool sourceSelected = IsValidGdiObject(oldSource);
        const bool targetSelected = IsValidGdiObject(oldTarget);

        if (sourceSelected && targetSelected) {
            copied = BitBlt(targetDC, 0, 0, width, height,
                            sourceDC, r.left, r.top, SRCCOPY) != FALSE;
        }

        if (sourceSelected) SelectObject(sourceDC, oldSource);
        if (targetSelected) SelectObject(targetDC, oldTarget);
    }

    if (sourceDC)
        DeleteDC(sourceDC);
    if (targetDC)
        DeleteDC(targetDC);
    ReleaseDC(nullptr, screenDC);

    if (!copied) {
        if (cropped)
            DeleteObject(cropped);
        return false;
    }

    // Prepare both formats before opening the clipboard. Windows takes ownership
    // of each handle only when the corresponding SetClipboardData call succeeds.
    HDC dibDC = GetDC(nullptr);
    HGLOBAL dib = dibDC ? CreateDibClipboardData(cropped, width, height, dibDC) : nullptr;
    if (dibDC)
        ReleaseDC(nullptr, dibDC);
    bool dibTransferred = false;
    bool bitmapTransferred = false;
    for (int attempt = 0; attempt < 10; ++attempt) {
        if (OpenClipboard(g_overlay)) {
            if (EmptyClipboard()) {
                if (dib && SetClipboardData(CF_DIB, dib)) {
                    dibTransferred = true;
                    dib = nullptr;
                }
                if (SetClipboardData(CF_BITMAP, cropped)) {
                    bitmapTransferred = true;
                    cropped = nullptr;
                }
            }
            CloseClipboard();
            break;
        }
        Sleep(20);
    }

    if (dib)
        GlobalFree(dib);
    if (cropped)
        DeleteObject(cropped);

    // Either format is sufficient for a successful copy. Some consumers prefer
    // CF_DIB while others still request the native CF_BITMAP representation.
    return dibTransferred || bitmapTransferred;
}

void CloseOverlay()
{
    if (g_overlay)
        DestroyWindow(g_overlay);
}

UINT MonitorDpi(HMONITOR monitor)
{
    using GetDpiForMonitorFn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
    static HMODULE shcore = LoadLibraryW(L"shcore.dll");
    UINT dpiX = 96, dpiY = 96;
    if (shcore) {
        const auto getDpi = LoadProc<GetDpiForMonitorFn>(shcore, "GetDpiForMonitor");
        if (getDpi && FAILED(getDpi(monitor, 0 /* MDT_EFFECTIVE_DPI */, &dpiX, &dpiY)))
            dpiX = 96;
    }
    return dpiX;
}

// Draws the hint or size label, scaled to the monitor and kept inside it.
void DrawLabel(HDC dc, const wchar_t* text, POINT anchor)
{
    HMONITOR monitor = MonitorFromPoint(
        POINT{ anchor.x + g_virtualX, anchor.y + g_virtualY }, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info))
        return;
    RECT bounds = info.rcMonitor;
    OffsetRect(&bounds, -g_virtualX, -g_virtualY);

    const int dpi = static_cast<int>(MonitorDpi(monitor));
    HFONT font = CreateFontW(-MulDiv(10, dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HGDIOBJ oldFont = SelectObject(dc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
    const bool fontSelected = IsValidGdiObject(oldFont);

    const int length = lstrlenW(text);
    const int pad = MulDiv(6, dpi, 96);
    SIZE size{};
    GetTextExtentPoint32W(dc, text, length, &size);
    const int width = size.cx + 2 * pad;
    const int height = size.cy + 2 * pad;
    const int left = (std::max)(bounds.left,
        (std::min)(anchor.x, bounds.right - width));
    const int top = (std::max)(bounds.top,
        (std::min)(anchor.y, bounds.bottom - height));

    RECT box{ left, top, left + width, top + height };
    FillRect(dc, &box, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    TextOutW(dc, left + pad, top + pad, text, length);

    if (fontSelected)
        SelectObject(dc, oldFont);
    if (font)
        DeleteObject(font);
}

void PaintOverlay(HWND hwnd)
{
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(hwnd, &ps);
    HDC bufferDC = CreateCompatibleDC(dc);
    HDC sourceDC = CreateCompatibleDC(dc);

    if (bufferDC && sourceDC && g_backBuffer && g_dimBitmap) {
        HGDIOBJ oldBuffer = SelectObject(bufferDC, g_backBuffer);
        HGDIOBJ oldSource = SelectObject(sourceDC, g_dimBitmap);
        const bool bufferSelected = IsValidGdiObject(oldBuffer);
        const bool sourceSelected = IsValidGdiObject(oldSource);

        if (bufferSelected && sourceSelected &&
            BitBlt(bufferDC, 0, 0, g_virtualWidth, g_virtualHeight,
                   sourceDC, 0, 0, SRCCOPY)) {
        if (!g_dragging) {
            POINT cursor{};
            GetCursorPos(&cursor);
            HMONITOR monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
            MONITORINFO info{};
            info.cbSize = sizeof(info);
            if (GetMonitorInfoW(monitor, &info)) {
                DrawLabel(bufferDC,
                          L"ClipDrag  |  Drag to select  |  Esc or right-click to cancel",
                          POINT{ info.rcMonitor.left - g_virtualX + 18,
                                 info.rcMonitor.top - g_virtualY + 16 });
            }
        } else {
            const RECT r = SelectionRect();
            SelectObject(sourceDC, g_desktopBitmap);
            BitBlt(bufferDC, r.left, r.top, r.right - r.left, r.bottom - r.top,
                   sourceDC, r.left, r.top, SRCCOPY);

            HPEN pen = CreatePen(PS_SOLID, 1, RGB(255, 255, 255));
            if (pen) {
                HGDIOBJ oldPen = SelectObject(bufferDC, pen);
                HGDIOBJ oldBrush = SelectObject(bufferDC, GetStockObject(HOLLOW_BRUSH));
                const bool penSelected = IsValidGdiObject(oldPen);
                const bool brushSelected = IsValidGdiObject(oldBrush);

                if (penSelected && brushSelected) {
                    // Drawn just outside the selection so it never hides captured pixels.
                    Rectangle(bufferDC, r.left - 1, r.top - 1, r.right + 1, r.bottom + 1);
                }
                if (brushSelected) SelectObject(bufferDC, oldBrush);
                if (penSelected) SelectObject(bufferDC, oldPen);
                DeleteObject(pen);
            }

            wchar_t dimensions[80]{};
            wsprintfW(dimensions, L"%d x %d", r.right - r.left, r.bottom - r.top);
            DrawLabel(bufferDC, dimensions, POINT{ r.left + 8, r.top + 8 });
        }

        BitBlt(dc, 0, 0, g_virtualWidth, g_virtualHeight, bufferDC, 0, 0, SRCCOPY);
        }
        if (sourceSelected) SelectObject(sourceDC, oldSource);
        if (bufferSelected) SelectObject(bufferDC, oldBuffer);
    }

    if (sourceDC)
        DeleteDC(sourceDC);
    if (bufferDC)
        DeleteDC(bufferDC);
    EndPaint(hwnd, &ps);
}

POINT ClampedPoint(LPARAM lParam)
{
    const int x = GET_X_LPARAM(lParam);
    const int y = GET_Y_LPARAM(lParam);
    return POINT{ (std::max)(0, (std::min)(x, g_virtualWidth - 1)),
                  (std::max)(0, (std::min)(y, g_virtualHeight - 1)) };
}

LRESULT CALLBACK OverlayProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message) {
    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
        PaintOverlay(hwnd);
        return 0;

    case WM_LBUTTONDOWN:
        g_start = ClampedPoint(lParam);
        g_current = g_start;
        g_dragging = true;
        SetCapture(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_MOUSEMOVE:
        if (g_dragging) {
            g_current = ClampedPoint(lParam);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;

    case WM_LBUTTONUP:
        if (g_dragging) {
            g_current = ClampedPoint(lParam);
            g_dragging = false;
            if (GetCapture() == hwnd)
                ReleaseCapture();

            const RECT selection = SelectionRect();
            const bool valid = (selection.right - selection.left >= 2) &&
                               (selection.bottom - selection.top >= 2);
            const bool copied = valid && CopySelectionToClipboard(selection);
            CloseOverlay();

            if (!copied && valid) {
                MessageBoxW(nullptr, L"Could not copy the selection to the clipboard.",
                            L"ClipDrag", MB_OK | MB_ICONWARNING | MB_TOPMOST);
            }
        }
        return 0;

    case WM_CAPTURECHANGED:
        if (g_dragging) {
            g_dragging = false;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;

    case WM_RBUTTONUP:
        CloseOverlay();
        return 0;

    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE)
            CloseOverlay();
        return 0;

    case WM_ACTIVATE:
        // Posted, so the window is not destroyed in the middle of activation.
        if (LOWORD(wParam) == WA_INACTIVE)
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
        return 0;

    case WM_DESTROY:
        g_dragging = false;
        if (GetCapture() == hwnd)
            ReleaseCapture();
        g_overlay = nullptr;
        ReleaseDesktopBitmap();
        return 0;
    }

    return DefWindowProcW(hwnd, message, wParam, lParam);
}

bool StartCapture()
{
    if (g_overlay)
        return true;

    if (!CaptureDesktop()) {
        MessageBoxW(nullptr, L"Could not capture the desktop.", L"ClipDrag",
                    MB_OK | MB_ICONERROR | MB_TOPMOST);
        return false;
    }

    g_dragging = false;
    g_start = { 0, 0 };
    g_current = { 0, 0 };

    g_overlay = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        L"ClipDragOverlay", L"ClipDrag", WS_POPUP,
        g_virtualX, g_virtualY, g_virtualWidth, g_virtualHeight,
        nullptr, nullptr, g_instance, nullptr);

    if (!g_overlay) {
        ReleaseDesktopBitmap();
        MessageBoxW(nullptr, L"Could not create the selection overlay.", L"ClipDrag",
                    MB_OK | MB_ICONERROR | MB_TOPMOST);
        return false;
    }

    ShowWindow(g_overlay, SW_SHOW);
    UpdateWindow(g_overlay);
    SetForegroundWindow(g_overlay);
    SetFocus(g_overlay);
    return true;
}

bool AddTrayIcon(HWND hwnd)
{
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = hwnd;
    data.uID = TRAY_ID;
    data.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    data.uCallbackMessage = WM_TRAY;
    data.hIcon = static_cast<HICON>(LoadImageW(
        g_instance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
    if (!data.hIcon)
        return false;
    const wchar_t* tooltip = g_hotkeyRegistered ? L"ClipDrag (Ctrl+Shift+X)" : L"ClipDrag";
    lstrcpynW(data.szTip, tooltip, ARRAYSIZE(data.szTip));
    return Shell_NotifyIconW(NIM_ADD, &data) != FALSE;
}

void RemoveTrayIcon(HWND hwnd)
{
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = hwnd;
    data.uID = TRAY_ID;
    Shell_NotifyIconW(NIM_DELETE, &data);
}

void ShowTrayMenu(HWND hwnd)
{
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    const wchar_t* captureLabel = g_hotkeyRegistered ? L"Capture\tCtrl+Shift+X" : L"Capture";
    AppendMenuW(menu, MF_STRING, MENU_CAPTURE, captureLabel);
    AppendMenuW(menu, MF_STRING, MENU_EXIT, L"Exit");

    POINT cursor{};
    GetCursorPos(&cursor);
    SetForegroundWindow(hwnd); // lets the menu close when clicking elsewhere
    const int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                       cursor.x, cursor.y, 0, hwnd, nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);

    if (command == MENU_CAPTURE)
        SetTimer(hwnd, CAPTURE_TIMER, 200, nullptr); // let the menu fade first
    else if (command == MENU_EXIT)
        DestroyWindow(hwnd);
}

LRESULT CALLBACK ControllerProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (g_taskbarCreated && message == g_taskbarCreated) {
        AddTrayIcon(hwnd); // Explorer restarted
        return 0;
    }

    switch (message) {
    case WM_HOTKEY:
        if (wParam == HOTKEY_ID)
            StartCapture();
        return 0;

    case WM_TRAY:
        if (lParam == WM_RBUTTONUP)
            ShowTrayMenu(hwnd);
        else if (lParam == WM_LBUTTONDBLCLK)
            StartCapture();
        return 0;

    case WM_TIMER:
        if (wParam == CAPTURE_TIMER) {
            KillTimer(hwnd, CAPTURE_TIMER);
            StartCapture();
        }
        return 0;

    case WM_DESTROY:
        CloseOverlay();
        RemoveTrayIcon(hwnd);
        UnregisterHotKey(hwnd, HOTKEY_ID);
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hwnd, message, wParam, lParam);
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    g_instance = instance;

    // The handle is deliberately held until the process exits.
    HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\ClipDrag.SingleInstance");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        MessageBoxW(nullptr, L"ClipDrag is already running. Look for it in the system tray.",
                    L"ClipDrag", MB_OK | MB_ICONINFORMATION);
        CloseHandle(mutex);
        return 0;
    }

    SetBestAvailableDpiAwareness();

    WNDCLASSEXW overlayClass{};
    overlayClass.cbSize = sizeof(overlayClass);
    overlayClass.hInstance = instance;
    overlayClass.lpfnWndProc = OverlayProc;
    overlayClass.lpszClassName = L"ClipDragOverlay";
    overlayClass.hCursor = LoadCursorW(nullptr, IDC_CROSS);

    WNDCLASSEXW controllerClass{};
    controllerClass.cbSize = sizeof(controllerClass);
    controllerClass.hInstance = instance;
    controllerClass.lpfnWndProc = ControllerProc;
    controllerClass.lpszClassName = L"ClipDragController";

    if (!RegisterClassExW(&overlayClass) || !RegisterClassExW(&controllerClass)) {
        MessageBoxW(nullptr, L"Could not register the window classes.",
                    L"ClipDrag", MB_OK | MB_ICONERROR);
        return 1;
    }

    g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

    // Never shown: owns the hotkey and the tray icon.
    HWND controller = CreateWindowExW(0, L"ClipDragController", L"ClipDrag", WS_OVERLAPPED,
                                      0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    if (!controller)
        return 1;

    g_hotkeyRegistered =
        RegisterHotKey(controller, HOTKEY_ID, HOTKEY_MODIFIERS, HOTKEY_KEY) != FALSE;

    // The tray is an alternative entry point when the global hotkey is unavailable.
    const bool trayIconAdded = AddTrayIcon(controller);

    if (!trayIconAdded && !g_hotkeyRegistered) {
        MessageBoxW(nullptr,
            L"ClipDrag could not register its global hotkey or create its system tray icon.\n\n"
            L"The application will now exit.",
            L"ClipDrag", MB_OK | MB_ICONERROR | MB_TOPMOST);
        DestroyWindow(controller);
        if (mutex)
            CloseHandle(mutex);
        return 1;
    }

    if (!g_hotkeyRegistered) {
        MessageBoxW(nullptr,
            L"Could not register Ctrl+Shift+X. Another app may already use this hotkey.\n\n"
            L"Use the ClipDrag system tray icon to start captures.",
            L"ClipDrag", MB_OK | MB_ICONWARNING);
    } else if (!trayIconAdded) {
        MessageBoxW(nullptr,
            L"Could not create the ClipDrag system tray icon.\n\n"
            L"Captures are still available with Ctrl+Shift+X.",
            L"ClipDrag", MB_OK | MB_ICONWARNING);
    }

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (mutex)
        CloseHandle(mutex);
    return static_cast<int>(msg.wParam);
}
