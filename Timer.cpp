
#include <windows.h>
#include <mmsystem.h>

#include <chrono>
#include <cstdint>
#include <cwchar>
#include <string>

#include <thread>
#include <vector>
#include <cstdint>
#include <random>

#include "resources/resource.h"

using namespace std::chrono;
using Clock = steady_clock;


// ============================================================
// Theme
// ============================================================

namespace Theme {
    constexpr COLORREF Background = RGB(4, 163, 168);
    constexpr COLORREF Foreground = RGB(0, 0, 0);
    constexpr COLORREF Button = RGB(255, 255, 255);
    constexpr COLORREF Accent = RGB(255, 255, 85);
    constexpr COLORREF Shadow = RGB(0, 0, 0);
    constexpr COLORREF Disabled = RGB(170, 170, 170);

    constexpr wchar_t Font[] = L"Courier New";

    constexpr int Width = 400;
    constexpr int Height = 330;

    constexpr int ShadowSize = 5;
}


// ============================================================
// Application state
// ============================================================

enum class TimerState {
    Ready,
    Running,
    Paused,
    Expired
};

enum ControlID {
    ID_PERIOD = 101,
    ID_START,
    ID_PAUSE,
    ID_RESET,
    ID_RESET_COUNTER,
    ID_SOUND,
    ID_POPUP,
    ID_CLOSE,
    ID_MINIMIZE,
    ID_DISMISS
};

constexpr UINT_PTR TIMER_ID = 1;
constexpr UINT UPDATE_INTERVAL = 100;

TimerState state = TimerState::Ready;

milliseconds remaining = minutes(25);
Clock::time_point endTime;

std::uint64_t completed = 0;

HINSTANCE hInstance = nullptr;

HWND hMain = nullptr;
HWND hNotification = nullptr;

HWND hPeriod = nullptr;
HWND hDisplay = nullptr;
HWND hStatus = nullptr;
HWND hCounter = nullptr;

HWND hStart = nullptr;
HWND hPause = nullptr;
HWND hSound = nullptr;
HWND hPopup = nullptr;

HFONT hFont = nullptr;
HFONT hTimerFont = nullptr;
HFONT hTitleFont = nullptr;

HBRUSH hBackground = nullptr;

bool soundEnabled = true;
bool popupEnabled = true;

long long lastDisplayedSeconds = -1;


// ============================================================
// GDI helpers
// ============================================================

void FillColor(HDC dc, const RECT& rect, COLORREF color) {
    SetDCBrushColor(dc, color);

    FillRect(
        dc,
        &rect,
        static_cast<HBRUSH>(GetStockObject(DC_BRUSH))
    );
}


HFONT MakeFont(int size) {
    return CreateFontW(
        -size,
        0, 0, 0,
        FW_BOLD,
        FALSE,
        FALSE,
        FALSE,
        DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS,
        DEFAULT_QUALITY,
        FIXED_PITCH | FF_MODERN,
        Theme::Font
    );
}


void DrawFrame(
    HWND hwnd,
    HDC dc,
    const wchar_t* title) {
    RECT client{};
    GetClientRect(hwnd, &client);

    FillColor(dc, client, Theme::Background);

    HPEN oldPen = static_cast<HPEN>(
        SelectObject(dc, GetStockObject(BLACK_PEN))
        );

    HBRUSH oldBrush = static_cast<HBRUSH>(
        SelectObject(dc, GetStockObject(NULL_BRUSH))
        );

    // Double rectangular border
    Rectangle(
        dc,
        4, 5,
        client.right - 4,
        client.bottom - 5
    );

    Rectangle(
        dc,
        9, 10,
        client.right - 9,
        client.bottom - 10
    );

    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);

    // Embedded title
    HFONT oldFont = static_cast<HFONT>(
        SelectObject(dc, hTitleFont)
        );

    SIZE textSize{};

    GetTextExtentPoint32W(
        dc,
        title,
        lstrlenW(title),
        &textSize
    );

    int center = client.right / 2;

    RECT titleRect{
        center - textSize.cx / 2 - 10,
        0,
        center + textSize.cx / 2 + 10,
        21
    };

    FillColor(dc, titleRect, Theme::Foreground);

    SetTextColor(dc, Theme::Button);
    SetBkMode(dc, TRANSPARENT);

    DrawTextW(
        dc,
        title,
        -1,
        &titleRect,
        DT_CENTER | DT_VCENTER | DT_SINGLELINE
    );

    SelectObject(dc, oldFont);
}


// ============================================================
// Native control creation
// ============================================================

HWND AddControl(
    HWND parent,
    const wchar_t* type,
    const wchar_t* text,
    DWORD style,
    int x,
    int y,
    int width,
    int height,
    int id = 0) {
    HWND control = CreateWindowW(
        type,
        text,
        WS_CHILD | WS_VISIBLE | style,
        x, y,
        width, height,
        parent,
        reinterpret_cast<HMENU>(
            static_cast<INT_PTR>(id)
            ),
        hInstance,
        nullptr
    );

    if (control) {
        SendMessageW(
            control,
            WM_SETFONT,
            reinterpret_cast<WPARAM>(hFont),
            TRUE
        );
    }

    return control;
}


HWND AddButton(
    HWND parent,
    const wchar_t* text,
    int x,
    int y,
    int width,
    int height,
    int id) {
    return AddControl(
        parent,
        L"BUTTON",
        text,
        BS_OWNERDRAW | WS_TABSTOP,
        x, y,
        width, height,
        id
    );
}


// ============================================================
// Custom button rendering
// ============================================================

void DrawButton(const DRAWITEMSTRUCT& item) {
    HDC dc = item.hDC;

    int savedDC = SaveDC(dc);

    RECT rect = item.rcItem;

    FillColor(dc, rect, Theme::Background);

    bool pressed =
        (item.itemState & ODS_SELECTED) != 0;

    bool disabled =
        (item.itemState & ODS_DISABLED) != 0;

    bool toggle =
        item.CtlID == ID_SOUND ||
        item.CtlID == ID_POPUP;

    bool windowButton =
        item.CtlID == ID_CLOSE ||
        item.CtlID == ID_MINIMIZE;

    SelectObject(dc, hFont);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, Theme::Foreground);

    wchar_t text[128]{};

    GetWindowTextW(
        item.hwndItem,
        text,
        128
    );

    // Text-style checkboxes
    if (toggle) {
        bool checked =
            item.CtlID == ID_SOUND
            ? soundEnabled
            : popupEnabled;

        std::wstring label =
            checked ? L"[X] " : L"[ ] ";

        label += text;

        DrawTextW(
            dc,
            label.c_str(),
            -1,
            &rect,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE
        );
    }
    // Close and minimize buttons
    else if (windowButton) {
        if (pressed) {
            FillColor(dc, rect, Theme::Foreground);
            SetTextColor(dc, Theme::Button);
        }

        DrawTextW(
            dc,
            text,
            -1,
            &rect,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE
        );
    }
    // Standard retro buttons
    else {
        RECT face = rect;

        face.right -= Theme::ShadowSize;
        face.bottom -= Theme::ShadowSize;

        RECT shadow = face;

        OffsetRect(
            &shadow,
            Theme::ShadowSize,
            Theme::ShadowSize
        );

        FillColor(dc, shadow, Theme::Shadow);

        if (pressed) {
            OffsetRect(
                &face,
                Theme::ShadowSize,
                Theme::ShadowSize
            );
        }

        COLORREF color = Theme::Button;

        if (item.CtlID == ID_START ||
            item.CtlID == ID_DISMISS) {
            color = Theme::Accent;
        }

        if (disabled)
            color = Theme::Disabled;

        FillColor(dc, face, color);

        DrawTextW(
            dc,
            text,
            -1,
            &face,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE
        );

        rect = face;
    }

    if (item.itemState & ODS_FOCUS) {
        InflateRect(&rect, -3, -3);
        DrawFocusRect(dc, &rect);
    }

    if (savedDC != 0)
        RestoreDC(dc, savedDC);
}


// ============================================================
// Custom sound
// ============================================================

void PlayRetroAlarm() {
    constexpr int sampleRate = 22050;
    constexpr int durationMs = 450;
    constexpr int frequency = 30;

    static std::vector<int16_t> samples(
        sampleRate * durationMs / 1000
    );

    std::mt19937 rng(42);
    std::uniform_int_distribution<int> noise(-1500, 1500);

    for (int i = 0; i < samples.size(); ++i) {
        int square = (i * frequency / (sampleRate / 2)) % 2
            ? 14000 : -14000;

        // Rhythmic interruption of the buzz
        //bool active = (i / (sampleRate / 12)) % 2 == 0;
        bool active = true;

        samples[i] = active
            ? static_cast<int16_t>(square + noise(rng))
            : 0;
    }

    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 1;
    format.nSamplesPerSec = sampleRate;
    format.wBitsPerSample = 16;
    format.nBlockAlign = 2;
    format.nAvgBytesPerSec = sampleRate * 2;

    HWAVEOUT device = nullptr;

    if (waveOutOpen(&device, WAVE_MAPPER, &format,
        0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR)
        return;

    WAVEHDR header{};
    header.lpData = reinterpret_cast<LPSTR>(samples.data());
    header.dwBufferLength =
        static_cast<DWORD>(samples.size() * sizeof(int16_t));

    if (waveOutPrepareHeader(device, &header, sizeof(header))
        == MMSYSERR_NOERROR) {
        if (waveOutWrite(device, &header, sizeof(header))
            == MMSYSERR_NOERROR) {
            while (!(header.dwFlags & WHDR_DONE))
                Sleep(10);
        }

        waveOutUnprepareHeader(device, &header, sizeof(header));
    }

    waveOutClose(device);
}


// ============================================================
// Timer logic
// ============================================================

bool ReadPeriod(milliseconds& result) {
    BOOL valid = FALSE;

    UINT value = GetDlgItemInt(
        hMain,
        ID_PERIOD,
        &valid,
        FALSE
    );

    if (!valid || value == 0 || value > 9999)
        return false;

    result = minutes(value);

    return true;
}


void UpdateDisplay() {
    long long totalSeconds =
        ceil<seconds>(remaining).count();

    if (totalSeconds < 0)
        totalSeconds = 0;

    if (totalSeconds == lastDisplayedSeconds)
        return;

    lastDisplayedSeconds = totalSeconds;

    wchar_t text[32]{};

    swprintf_s(
        text,
        L"%02lld:%02lld",
        totalSeconds / 60,
        totalSeconds % 60
    );

    SetWindowTextW(hDisplay, text);
}


void UpdateCounter() {
    wchar_t text[64]{};

    swprintf_s(
        text,
        L"Completed: %llu",
        static_cast<unsigned long long>(completed)
    );

    SetWindowTextW(hCounter, text);
}


void UpdateControls() {
    const wchar_t* status = L"READY";

    switch (state) {
    case TimerState::Ready:
        status = L"READY";
        break;

    case TimerState::Running:
        status = L"COUNTDOWN IN PROGRESS";
        break;

    case TimerState::Paused:
        status = L"PAUSED";
        break;

    case TimerState::Expired:
        status = L"TIME IS UP";
        break;
    }

    SetWindowTextW(hStatus, status);

    EnableWindow(
        hPeriod,
        state == TimerState::Ready ||
        state == TimerState::Expired
    );

    EnableWindow(
        hStart,
        state != TimerState::Running
    );

    EnableWindow(
        hPause,
        state == TimerState::Running
    );

    SetWindowTextW(
        hStart,
        state == TimerState::Paused
        ? L"Resume"
        : L"Start"
    );
}


void ShowNotification();


void OnExpiration() {
    KillTimer(hMain, TIMER_ID);

    state = TimerState::Expired;
    remaining = milliseconds::zero();

    ++completed;

    UpdateDisplay();
    UpdateCounter();
    UpdateControls();

    if (soundEnabled) {
        /*PlaySoundW(
            L"SystemExclamation",
            nullptr,
            SND_ALIAS | SND_ASYNC
        );*/
        PlayRetroAlarm();
    }

    if (popupEnabled)
        ShowNotification();
}


void UpdateTimer() {
    if (state != TimerState::Running)
        return;

    auto now = Clock::now();

    if (now >= endTime) {
        OnExpiration();
        return;
    }

    remaining = duration_cast<milliseconds>(
        endTime - now
    );

    UpdateDisplay();
}


void StartTimer() {
    if (state == TimerState::Running)
        return;

    if (state != TimerState::Paused) {
        if (!ReadPeriod(remaining)) {
            MessageBoxW(
                hMain,
                L"Enter a period from 1 to 9999 minutes.",
                L"Invalid period",
                MB_OK | MB_ICONWARNING
            );

            return;
        }
    }

    if (SetTimer(
        hMain,
        TIMER_ID,
        UPDATE_INTERVAL,
        nullptr) == 0) {
        MessageBoxW(
            hMain,
            L"Failed to initialize the timer.",
            L"Error",
            MB_OK | MB_ICONERROR
        );

        return;
    }

    endTime = Clock::now() + remaining;
    state = TimerState::Running;

    UpdateDisplay();
    UpdateControls();
}


void PauseTimer() {
    if (state != TimerState::Running)
        return;

    UpdateTimer();

    // UpdateTimer may have detected expiration.
    if (state != TimerState::Running)
        return;

    KillTimer(hMain, TIMER_ID);

    state = TimerState::Paused;

    UpdateControls();
}


void ResetTimer() {
    milliseconds period{};

    if (!ReadPeriod(period)) {
        MessageBoxW(
            hMain,
            L"Enter a period from 1 to 9999 minutes.",
            L"Invalid period",
            MB_OK | MB_ICONWARNING
        );

        return;
    }

    KillTimer(hMain, TIMER_ID);

    remaining = period;
    state = TimerState::Ready;

    UpdateDisplay();
    UpdateControls();
}


// ============================================================
// Custom notification window
// ============================================================

LRESULT CALLBACK NotificationProc(
    HWND hwnd,
    UINT message,
    WPARAM wParam,
    LPARAM lParam) {
    switch (message) {
    case WM_CREATE:
    {
        HWND title = AddControl(
            hwnd,
            L"STATIC",
            L"Time is up!",
            SS_CENTER,
            20, 35, 320, 32
        );

        wchar_t text[80]{};

        swprintf_s(
            text,
            L"Completed intervals: %llu",
            static_cast<unsigned long long>(completed)
        );

        HWND counter = AddControl(
            hwnd,
            L"STATIC",
            text,
            SS_CENTER,
            20, 72, 320, 24
        );

        HWND dismiss = AddButton(
            hwnd,
            L"Dismiss",
            115, 104, 135, 32,
            ID_DISMISS
        );

        if (!title || !counter || !dismiss)
            return -1;

        return 0;
    }

    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);

        DrawFrame(hwnd, dc, L"Notification");

        EndPaint(hwnd, &ps);

        return 0;
    }

    case WM_CTLCOLORSTATIC:
    {
        HDC dc = reinterpret_cast<HDC>(wParam);

        SetTextColor(dc, Theme::Foreground);
        SetBkColor(dc, Theme::Background);

        return reinterpret_cast<LRESULT>(hBackground);
    }

    case WM_DRAWITEM:
    {
        auto* item =
            reinterpret_cast<DRAWITEMSTRUCT*>(lParam);

        if (item && item->CtlType == ODT_BUTTON) {
            DrawButton(*item);
            return TRUE;
        }

        break;
    }

    case WM_COMMAND:
    {
        if (LOWORD(wParam) == ID_DISMISS) {
            DestroyWindow(hwnd);
            return 0;
        }

        break;
    }

    case WM_NCHITTEST:
    {
        LRESULT result = DefWindowProcW(
            hwnd, message, wParam, lParam
        );

        return result == HTCLIENT
            ? HTCAPTION
            : result;
    }

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        hNotification = nullptr;
        return 0;
    }

    return DefWindowProcW(
        hwnd, message, wParam, lParam
    );
}


void ShowNotification() {
    if (hNotification)
        DestroyWindow(hNotification);

    constexpr int width = 360;
    constexpr int height = 160;

    // Center on the monitor containing the main window.
    HMONITOR monitor = MonitorFromWindow(
        hMain,
        MONITOR_DEFAULTTONEAREST
    );

    MONITORINFO info{};
    info.cbSize = sizeof(info);

    RECT area{};

    if (GetMonitorInfoW(monitor, &info)) {
        area = info.rcWork;
    } else {
        SystemParametersInfoW(
            SPI_GETWORKAREA,
            0,
            &area,
            0
        );
    }

    int x = area.left +
        (area.right - area.left - width) / 2;

    int y = area.top +
        (area.bottom - area.top - height) / 2;

    hNotification = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        L"RetroTimerNotification",
        L"Time is up!",
        WS_POPUP | WS_CLIPCHILDREN,
        x, y,
        width, height,
        hMain,
        nullptr,
        hInstance,
        nullptr
    );

    if (!hNotification) {
        // Fallback if custom notification creation fails.
        MessageBoxW(
            hMain,
            L"Time is up!",
            L"Timer",
            MB_OK | MB_TOPMOST | MB_ICONINFORMATION
        );

        return;
    }

    ShowWindow(hMain, SW_RESTORE);
    ShowWindow(hNotification, SW_SHOW);

    SetWindowPos(
        hNotification,
        HWND_TOPMOST,
        0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE
    );

    SetForegroundWindow(hNotification);

    SetFocus(
        GetDlgItem(hNotification, ID_DISMISS)
    );
}


// ============================================================
// Main window controls
// ============================================================

bool CreateControls(HWND hwnd) {
    hMain = hwnd;

    HWND periodLabel = AddControl(
        hwnd,
        L"STATIC",
        L"Period (min):",
        0,
        30, 42, 155, 25
    );

    hPeriod = AddControl(
        hwnd,
        L"EDIT",
        L"25",
        ES_NUMBER | ES_CENTER | WS_TABSTOP,
        190, 39, 75, 24,
        ID_PERIOD
    );

    hDisplay = AddControl(
        hwnd,
        L"STATIC",
        L"25:00",
        SS_CENTER,
        20, 75, 360, 65
    );

    hStatus = AddControl(
        hwnd,
        L"STATIC",
        L"READY",
        SS_CENTER,
        20, 140, 360, 22
    );

    hStart = AddButton(
        hwnd,
        L"Start",
        30, 170, 105, 32,
        ID_START
    );

    hPause = AddButton(
        hwnd,
        L"Pause",
        146, 170, 105, 32,
        ID_PAUSE
    );

    HWND reset = AddButton(
        hwnd,
        L"Reset",
        262, 170, 105, 32,
        ID_RESET
    );

    hCounter = AddControl(
        hwnd,
        L"STATIC",
        L"Completed: 0",
        0,
        30, 230, 190, 25
    );

    HWND resetCounter = AddButton(
        hwnd,
        L"Reset counter",
        226, 225, 145, 30,
        ID_RESET_COUNTER
    );

    hSound = AddButton(
        hwnd,
        L"Play alarm sound",
        30, 266, 340, 24,
        ID_SOUND
    );

    hPopup = AddButton(
        hwnd,
        L"Bring window to top",
        30, 290, 340, 24,
        ID_POPUP
    );

    HWND minimize = AddButton(
        hwnd,
        L"_",
        340, 13, 22, 22,
        ID_MINIMIZE
    );

    HWND close = AddButton(
        hwnd,
        L"X",
        364, 13, 22, 22,
        ID_CLOSE
    );

    if (!periodLabel || !hPeriod ||
        !hDisplay || !hStatus ||
        !hStart || !hPause || !reset ||
        !hCounter || !resetCounter ||
        !hSound || !hPopup ||
        !minimize || !close) {
        return false;
    }

    SendMessageW(
        hDisplay,
        WM_SETFONT,
        reinterpret_cast<WPARAM>(hTimerFont),
        TRUE
    );

    SendMessageW(
        hPeriod,
        EM_SETLIMITTEXT,
        4,
        0
    );

    UpdateDisplay();
    UpdateCounter();
    UpdateControls();

    return true;
}


// ============================================================
// Main window message handler
// ============================================================

LRESULT CALLBACK WindowProc(
    HWND hwnd,
    UINT message,
    WPARAM wParam,
    LPARAM lParam) {
    switch (message) {
    case WM_CREATE:
        return CreateControls(hwnd) ? 0 : -1;

    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);

        DrawFrame(hwnd, dc, L"Interval Timer");

        HPEN oldPen = static_cast<HPEN>(
            SelectObject(
                dc,
                GetStockObject(BLACK_PEN)
            )
            );

        // Horizontal separator
        MoveToEx(dc, 24, 218, nullptr);
        LineTo(dc, 376, 218);

        SelectObject(dc, oldPen);

        EndPaint(hwnd, &ps);

        return 0;
    }

    case WM_CTLCOLORSTATIC:
    {
        HDC dc = reinterpret_cast<HDC>(wParam);

        SetTextColor(dc, Theme::Foreground);
        SetBkColor(dc, Theme::Background);

        return reinterpret_cast<LRESULT>(hBackground);
    }

    case WM_CTLCOLOREDIT:
    {
        HDC dc = reinterpret_cast<HDC>(wParam);

        SetTextColor(dc, Theme::Foreground);
        SetBkColor(dc, Theme::Button);

        return reinterpret_cast<LRESULT>(
            GetStockObject(WHITE_BRUSH)
            );
    }

    case WM_DRAWITEM:
    {
        auto* item =
            reinterpret_cast<DRAWITEMSTRUCT*>(lParam);

        if (item && item->CtlType == ODT_BUTTON) {
            DrawButton(*item);
            return TRUE;
        }

        break;
    }

    case WM_COMMAND:
    {
        int id = LOWORD(wParam);

        switch (id) {
        case ID_START:
            StartTimer();
            break;

        case ID_PAUSE:
            PauseTimer();
            break;

        case ID_RESET:
            ResetTimer();
            break;

        case ID_RESET_COUNTER:
            completed = 0;
            UpdateCounter();
            break;

        case ID_SOUND:
            soundEnabled = !soundEnabled;
            InvalidateRect(hSound, nullptr, TRUE);
            break;

        case ID_POPUP:
            popupEnabled = !popupEnabled;
            InvalidateRect(hPopup, nullptr, TRUE);
            break;

        case ID_MINIMIZE:
            ShowWindow(hwnd, SW_MINIMIZE);
            break;

        case ID_CLOSE:
            DestroyWindow(hwnd);
            return 0;

        case ID_PERIOD:
        {
            if (HIWORD(wParam) == EN_CHANGE &&
                hPeriod && hDisplay &&
                (state == TimerState::Ready ||
                    state == TimerState::Expired)) {
                milliseconds period{};

                if (ReadPeriod(period)) {
                    remaining = period;
                    state = TimerState::Ready;

                    UpdateDisplay();
                    UpdateControls();
                }
            }

            break;
        }
        }

        return 0;
    }

    case WM_TIMER:
    {
        if (wParam == TIMER_ID)
            UpdateTimer();

        return 0;
    }

    case WM_NCHITTEST:
    {
        // Make the empty background draggable.
        LRESULT result = DefWindowProcW(
            hwnd, message, wParam, lParam
        );

        return result == HTCLIENT
            ? HTCAPTION
            : result;
    }

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
    {
        KillTimer(hwnd, TIMER_ID);

        if (hNotification)
            DestroyWindow(hNotification);

        PlaySoundW(nullptr, nullptr, 0);

        PostQuitMessage(0);

        return 0;
    }
    }

    return DefWindowProcW(
        hwnd, message, wParam, lParam
    );
}


// ============================================================
// Initialization and cleanup
// ============================================================

void ReleaseResources() {
    if (hFont)
        DeleteObject(hFont);

    if (hTimerFont)
        DeleteObject(hTimerFont);

    if (hTitleFont)
        DeleteObject(hTitleFont);

    if (hBackground)
        DeleteObject(hBackground);
}


bool RegisterWindowClasses() {
    WNDCLASSW mainClass{};

    mainClass.lpfnWndProc = WindowProc;
    mainClass.hInstance = hInstance;
    mainClass.lpszClassName = L"RetroTimerWindow";
    mainClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    mainClass.hbrBackground = hBackground;
    mainClass.hIcon = LoadIconW(
        hInstance,
        MAKEINTRESOURCEW(IDI_APP_ICON)
    );

    if (!RegisterClassW(&mainClass))
        return false;

    WNDCLASSW notificationClass = mainClass;

    notificationClass.lpfnWndProc = NotificationProc;
    notificationClass.lpszClassName =
        L"RetroTimerNotification";

    return RegisterClassW(&notificationClass) != 0;
}


// ============================================================
// Application entry point
// ============================================================

int WINAPI wWinMain(
    HINSTANCE instance,
    HINSTANCE,
    PWSTR,
    int nCmdShow) {
    hInstance = instance;

    hFont = MakeFont(16);
    hTimerFont = MakeFont(56);
    hTitleFont = MakeFont(16);

    hBackground = CreateSolidBrush(
        Theme::Background
    );

    if (!hFont || !hTimerFont ||
        !hTitleFont || !hBackground) {
        ReleaseResources();
        return 1;
    }

    if (!RegisterWindowClasses()) {
        ReleaseResources();
        return 1;
    }

    HWND hwnd = CreateWindowExW(
        WS_EX_APPWINDOW,
        L"RetroTimerWindow",
        L"Interval Timer",
        WS_POPUP |
        WS_SYSMENU |
        WS_MINIMIZEBOX |
        WS_CLIPCHILDREN,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        Theme::Width,
        Theme::Height,
        nullptr,
        nullptr,
        hInstance,
        nullptr
    );

    if (!hwnd) {
        MessageBoxW(
            nullptr,
            L"Failed to create application window.",
            L"Error",
            MB_OK | MB_ICONERROR
        );

        ReleaseResources();

        return 1;
    }

    // Center the main window.
    RECT area{};

    SystemParametersInfoW(
        SPI_GETWORKAREA,
        0,
        &area,
        0
    );

    SetWindowPos(
        hwnd,
        nullptr,
        area.left +
        (area.right - area.left - Theme::Width) / 2,
        area.top +
        (area.bottom - area.top - Theme::Height) / 2,
        0, 0,
        SWP_NOSIZE | SWP_NOZORDER
    );

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    BOOL result;

    while ((result = GetMessageW(
        &msg, nullptr, 0, 0)) > 0) {
        // Preserve keyboard navigation between controls.
        HWND target =
            hNotification ? hNotification : hMain;

        if (!IsDialogMessageW(target, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (result == -1 && IsWindow(hwnd))
        DestroyWindow(hwnd);

    UnregisterClassW(
        L"RetroTimerNotification",
        hInstance
    );

    UnregisterClassW(
        L"RetroTimerWindow",
        hInstance
    );

    ReleaseResources();

    return result == -1
        ? 1
        : static_cast<int>(msg.wParam);
}
