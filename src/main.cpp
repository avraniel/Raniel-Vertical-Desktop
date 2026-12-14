#include "desktop.h"
#include "slide.h"
#include <shellapi.h>
#include <cwchar>
#include <string>
#include <deque>

#include "overview.h"
#include "chord.h"
namespace {
constexpr wchar_t title[] = L"Raniel Vertical Desktop v0.13.1";
HICON DesktopIcon(int pixels) {
    return static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1),
        IMAGE_ICON, pixels, pixels, LR_SHARED));
}

constexpr UINT trayMessage = WM_APP + 1;
constexpr UINT prepareSlide = WM_APP + 2;
constexpr UINT_PTR slideTimer = 1;
enum Action { previous = 1, next, create, closeDesktop, exitUtility, toggleStartup, toggleWrap, overviewAction };
constexpr wchar_t runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t startupName[] = L"RanielVerticalDesktop";

constexpr wchar_t settings[] = L"Software\\RanielVerticalDesktop";
constexpr UINT presets[] = {100, 250, 300, 450, 500, 750, 1000, 1500, 2000, 2500, 3000};
constexpr UINT bounceLevels[] = {0, 1, 2, 3, 5, 8};
constexpr UINT firstBounce = 1200;
constexpr UINT firstTime = 1000, customTime = 1100;

UINT LoadDuration() {
    DWORD ms{}, size = sizeof(ms);
    if (RegGetValueW(HKEY_CURRENT_USER, settings, L"DurationMs", RRF_RT_REG_DWORD,
        nullptr, &ms, &size) == ERROR_SUCCESS && ms >= 100 && ms <= 3000) return ms;
    return 450;
}

std::wstring Seconds(UINT ms) {
    wchar_t text[24]{};
    swprintf_s(text, L"%.3f", ms / 1000.0);
    std::wstring value(text);
    while (value.back() == L'0') value.pop_back();
    if (value.back() == L'.') value.pop_back();
    return value;
}

UINT ParseTime(std::wstring text) {
    for (auto& ch : text) if (ch == L',') ch = L'.';
    wchar_t* end{};
    const double seconds = wcstod(text.c_str(), &end);
    if (*end || !(seconds >= 0.1 && seconds <= 3.0)) return 0;
    return static_cast<UINT>(seconds * 1000 + 0.5);
}

INT_PTR CALLBACK DurationDialog(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        SendDlgItemMessageW(dlg, 102, EM_SETLIMITTEXT, 20, 0);
        SetDlgItemTextW(dlg, 102, Seconds(static_cast<UINT>(lp)).c_str());
        return TRUE;
    }
    if (msg != WM_COMMAND) return FALSE;
    if (LOWORD(wp) == IDCANCEL) return EndDialog(dlg, 0);
    if (LOWORD(wp) != IDOK) return FALSE;
    wchar_t input[32]{};
    GetDlgItemTextW(dlg, 102, input, ARRAYSIZE(input));
    const UINT ms = ParseTime(input);
    if (ms) return EndDialog(dlg, ms);
    MessageBoxW(dlg, L"Enter 0.1 to 3 seconds.", title, MB_ICONWARNING);
    return TRUE;
}

bool StartsWithWindows() {
    DWORD size = 0;
    return RegGetValueW(HKEY_CURRENT_USER, runKey, startupName, RRF_RT_REG_SZ,
        nullptr, nullptr, &size) == ERROR_SUCCESS;
}

LSTATUS SetStartup(bool enable, const std::wstring& options) {
    if (!enable) {
        const auto result = RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, startupName);
        return result == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : result;
    }

    wchar_t path[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    if (!length) return GetLastError();
    if (length >= ARRAYSIZE(path)) return ERROR_FILENAME_EXCED_RANGE;
    const std::wstring command = L"\"" + std::wstring(path, length) + L"\"" + options;
    if (command.size() >= MAX_PATH) return ERROR_FILENAME_EXCED_RANGE;
    const auto status=RegSetKeyValueW(HKEY_CURRENT_USER, runKey, startupName, REG_SZ, command.c_str(),
        static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
    if (status!=ERROR_SUCCESS) return status;
    wchar_t saved[MAX_PATH]{};
    DWORD bytes=sizeof(saved);
    const auto check=RegGetValueW(HKEY_CURRENT_USER,runKey,startupName,RRF_RT_REG_SZ,
        nullptr,saved,&bytes);
    if (check!=ERROR_SUCCESS) return check;
    return command==saved ? ERROR_SUCCESS : ERROR_INVALID_DATA;
}
bool PreviousStartup(const std::wstring& command, std::wstring& flags) {
    if (command.empty() || command.front()!=L'"') return false;
    const auto end=command.find(L'"',1);
    if (end==std::wstring::npos) return false;
    const auto path=command.substr(1,end-1);
    const auto file=path.substr(path.find_last_of(L"\\")+1);
    const std::wstring prefix=L"RanielVerticalDesktop-v";
    if (file.size()<=prefix.size()+4 || file.compare(0,prefix.size(),prefix) ||
        file.substr(file.size()-4)!=L".exe") return false;
    const auto version=file.substr(prefix.size(),file.size()-prefix.size()-4);
    if (version.find_first_not_of(L"0123456789.")!=std::wstring::npos) return false;
    flags=command.substr(end+1);
    return flags.empty() || flags.front()==L' ';
}

bool StartupDisabled() {
    BYTE data[64]{};
    DWORD bytes=sizeof(data);
    return RegGetValueW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run",
        startupName,RRF_RT_REG_BINARY,nullptr,data,&bytes)==ERROR_SUCCESS &&
        bytes>0 && (data[0]==3 || data[0]==7);
}

std::wstring StartupOptions(const std::wstring& previous) {
    std::wstring flags;
    if (!PreviousStartup(previous, flags)) return {};
    flags+=L" ";
    std::wstring result;
    for (auto option : {L" --instant", L" --multi-monitor", L" --wrap"})
        if (flags.find(std::wstring(option)+L" ")!=std::wstring::npos) result+=option;
    return result;
}

void RepairStartup(const std::wstring& flags) {
    const auto result=SetStartup(true,flags);
    if (result!=ERROR_SUCCESS) {
        wchar_t message[128]{};
        swprintf_s(message,L"Startup registration failed (Windows error %ld).",result);
        MessageBoxW(nullptr,message,title,MB_ICONWARNING);
    } else if (StartupDisabled()) {
        MessageBoxW(nullptr,L"Windows has disabled this startup app. Turn on RanielVerticalDesktop in Startup Apps.",
            title,MB_ICONWARNING);
        ShellExecuteW(nullptr,L"open",L"ms-settings:startupapps",nullptr,nullptr,SW_SHOWNORMAL);
    } else {
        MessageBoxW(nullptr,L"Start with Windows is registered for this account. The startup path was verified.",
            title,MB_ICONINFORMATION);
    }
}

void UpdateExistingStartup() {
    wchar_t entry[MAX_PATH]{}, path[MAX_PATH]{};
    DWORD bytes=sizeof(entry);
    if (RegGetValueW(HKEY_CURRENT_USER,runKey,startupName,RRF_RT_REG_SZ,
        nullptr,entry,&bytes)!=ERROR_SUCCESS) return;
    std::wstring flags;
    if (!PreviousStartup(entry,flags)) return;
    const auto length=GetModuleFileNameW(nullptr,path,ARRAYSIZE(path));
    if (!length || length>=ARRAYSIZE(path)) return;
    const auto updated=L"\""+std::wstring(path)+L"\""+flags;
    if (updated!=entry && SetStartup(true,flags)!=ERROR_SUCCESS)
        MessageBoxW(nullptr,L"Could not update the existing startup path. Toggle Start with Windows off and on.",
            title,MB_ICONWARNING);
}

struct Hotkey { Action action; UINT modifiers; UINT key; };
constexpr UINT base = MOD_WIN | MOD_CONTROL | MOD_NOREPEAT;
constexpr Hotkey keys[] = {
    {previous, base, VK_UP}, {next, base, VK_DOWN},
    {create, base | MOD_SHIFT, VK_DOWN}, {closeDesktop, base | MOD_SHIFT, VK_UP}
};

HRESULT Dispatch(Action action, bool wrap, Slide* slide, HWND window, bool& animating, bool continuing) {
    ComPtr<ShellDesktopManager> manager;
    DesktopState state;
    HRESULT hr;
    if (FAILED(hr = Connect(manager)) || FAILED(hr = ReadDesktops(*manager.Get(), state))) return hr;
    const auto count = static_cast<int>(state.desktops.size());
    if (action == create) {
        ComPtr<RanielDesktop> created;
        if (FAILED(hr = manager->CreateDesktop(&created))) return hr;
        return manager->SwitchDesktop(created.Get());
    }
    if (action == closeDesktop) {
        if (count < 2) return S_FALSE;
        const int fallback = state.current > 0 ? state.current - 1 : 1;
        return manager->RemoveDesktop(state.desktops[state.current].Get(), state.desktops[fallback].Get());
    }
    const int target = Adjacent(state.current, count, action == next ? 1 : -1, wrap);
    if (target < 0) return S_FALSE;
    const auto instance = reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(window, GWLP_HINSTANCE));
    const bool staged = slide && slide->Stage(instance, continuing);
    hr = manager->SwitchDesktop(state.desktops[target].Get());
    if (staged) {
        slide->Timing(continuing);
        animating = SUCCEEDED(hr) && slide->Animate(action == next ? 1 : -1) &&
            SetTimer(window, slideTimer, slide->travelMs + (slide->multiMonitor ? 16 : 0), nullptr) != 0;
        if (!animating) slide->Hide();
    }
    return hr;
}

bool NavigationTest() {
    return Adjacent(0, 1, 1, true) == -1 && Adjacent(0, 3, -1, false) == -1 &&
        Adjacent(2, 3, 1, false) == -1 && Adjacent(0, 3, -1, true) == 2 &&
        Adjacent(2, 3, 1, true) == 0 && Adjacent(1, 3, 1, false) == 2;
}

bool ShellAvailable() {
    DWORD shellProcessId = 0;
    GetWindowThreadProcessId(GetShellWindow(), &shellProcessId);
    if (!shellProcessId) return false;
    HANDLE shell = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, shellProcessId);
    if (!shell) return false;

    alignas(TOKEN_USER) BYTE shellUser[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE]{};
    alignas(TOKEN_USER) BYTE ownUser[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE]{};
    HANDLE shellToken = nullptr;
    HANDLE ownToken = nullptr;
    DWORD size = 0;
    const bool sameUser = OpenProcessToken(shell, TOKEN_QUERY, &shellToken) &&
        OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &ownToken) &&
        GetTokenInformation(shellToken, TokenUser, shellUser, sizeof(shellUser), &size) &&
        GetTokenInformation(ownToken, TokenUser, ownUser, sizeof(ownUser), &size) &&
        EqualSid(reinterpret_cast<TOKEN_USER*>(shellUser)->User.Sid,
                 reinterpret_cast<TOKEN_USER*>(ownUser)->User.Sid);
    if (ownToken) CloseHandle(ownToken);
    if (shellToken) CloseHandle(shellToken);
    CloseHandle(shell);
    return sameUser;
}

int SelfTest(bool mutate) {
    if (!NavigationTest()) return 1;
    ComPtr<ShellDesktopManager> manager;
    if (FAILED(Connect(manager))) return 2;
    DesktopState initial;
    if (FAILED(ReadDesktops(*manager.Get(), initial))) return 3;
    if (!mutate) return 0;

    // Use only a newly created desktop as the removal target.
    auto original = initial.desktops[initial.current];
    GUID originalId{}, temporaryId{};
    if (FAILED(original->GetId(&originalId))) return 4;
    ComPtr<RanielDesktop> temporary;
    if (FAILED(manager->CreateDesktop(&temporary))) return 5;
    auto isCurrent = [&](REFGUID expected) {
        ComPtr<RanielDesktop> current;
        GUID id{};
        return SUCCEEDED(manager->GetCurrentDesktop(&current)) &&
            SUCCEEDED(current->GetId(&id)) && IsEqualGUID(id, expected);
    };
    bool switchingWorks = SUCCEEDED(temporary->GetId(&temporaryId));
    for (int repeat = 0; switchingWorks && repeat < 5; ++repeat) {
        switchingWorks = SUCCEEDED(manager->SwitchDesktop(temporary.Get())) && isCurrent(temporaryId) &&
            SUCCEEDED(manager->SwitchDesktop(original.Get())) && isCurrent(originalId);
    }
    const bool restored = SUCCEEDED(manager->SwitchDesktop(original.Get()));
    const bool removed = SUCCEEDED(manager->RemoveDesktop(temporary.Get(), original.Get()));
    DesktopState finalState;
    if (!restored || !removed || FAILED(ReadDesktops(*manager.Get(), finalState)) ||
        finalState.desktops.size() != initial.desktops.size() || !isCurrent(originalId)) return 7;
    return switchingWorks ? 0 : 6;
}

struct App {
    NOTIFYICONDATAW tray{sizeof(tray)};
    UINT taskbarCreated{};
    bool wrap{};
    bool animate{};
    bool animating{};
    bool dispatching{};
    Overview overview;
    HHOOK shortcut{};
    void RegisterOverview(HWND window) {
        chordTarget=window;
        shortcut=SetWindowsHookExW(WH_KEYBOARD_LL,OverviewKeyboard,GetModuleHandleW(nullptr),0);
    }
    void UnregisterOverview(HWND) {
        if (shortcut) UnhookWindowsHookEx(shortcut);
        shortcut=nullptr;
        chordTarget=nullptr;
    }
    const wchar_t* OverviewLabel() const {
        return shortcut ? L"Desktop Overview\tWin+Ctrl+Shift" : L"Desktop Overview (click tray icon)";
    }
    Slide slide;
    std::deque<Action> pending;
    bool settling{};

    void FinishStep() {
        KillTimer(tray.hWnd, slideTimer);
        if (!animating) return;
        animating = false;
        bool maySettle = !settling;
        // A boundary press returns S_FALSE without staging a new desktop.
        while (!pending.empty()) {
            const Action action = pending.front();
            pending.pop_front();
            if (Execute(action, true) != S_FALSE) {
                maySettle = false;
                Drain(false);
                break;
            }
        }
        if (!animating && maySettle && slide.settleMs && slide.Settle() &&
            SetTimer(tray.hWnd, slideTimer, slide.settleMs + 10, nullptr)) {
            animating = settling = true;
            return;
        }
        settling = false;
        if (!animating) {
            slide.Hide();
            DwmFlush();
        }
    }

    void AddTray(HWND window) {
        tray.hWnd = window;
        tray.uID = 1;
        tray.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        tray.hIcon = DesktopIcon(GetSystemMetrics(SM_CXSMICON));
        tray.uCallbackMessage = trayMessage;
        swprintf_s(tray.szTip, L"%s  |  %s", title, OverviewLabel());
        Shell_NotifyIconW(NIM_ADD, &tray);
    }

    void RunAction(Action action) {
        if (action == overviewAction) {
            if (overview.open) overview.Hide();
            else if (!dispatching) {
                pending.clear();
                if (animating) {
                    KillTimer(tray.hWnd, slideTimer);
                    slide.Hide();
                    animating = settling = false;
                }
                overview.Show(tray.hWnd, animate);
            }
            return;
        }
        if (overview.open) {
            if (action == previous || action == next) overview.Move(action == next ? 1 : -1, wrap);
            else overview.Hide();
            return;
        }
        if (action == toggleWrap) {
            wrap = !wrap;
            const DWORD value = wrap ? 1 : 0;
            if (RegSetKeyValueW(HKEY_CURRENT_USER, settings, L"Wrap", REG_DWORD,
                &value, sizeof(value)) != ERROR_SUCCESS)
                MessageBoxW(tray.hWnd, L"Wrapping changed for this session only.", title, MB_ICONWARNING);
            return;
        }
        if (action == toggleStartup) {
            if (StartupDisabled() && StartsWithWindows()) {
                ShellExecuteW(nullptr,L"open",L"ms-settings:startupapps",nullptr,nullptr,SW_SHOWNORMAL);
                return;
            }
            std::wstring options;

            if (!animate) options += L" --instant";
            if (slide.multiMonitor) options += L" --multi-monitor";
            const auto result = SetStartup(!StartsWithWindows(), options);
            if (result != ERROR_SUCCESS) {
                wchar_t message[128]{};
                swprintf_s(message, L"Could not change Start with Windows (error %ld).", result);
                MessageBoxW(tray.hWnd, message, title, MB_OK | MB_ICONWARNING);
            }
            return;
        }
        if (action == exitUtility) {
            DestroyWindow(tray.hWnd);
            return;
        }
        if (action == previous || action == next) {
            pending.push_back(action);
            if (!dispatching && !animating) Drain(false);
            return;
        }
        if (dispatching) return;
        pending.clear();
        if (animating) {
            KillTimer(tray.hWnd, slideTimer);
            slide.Hide();
            animating = settling = false;
        }
        Execute(action, false);
        Drain(false);
    }

    void Drain(bool continuing) {
        while (!animating && !pending.empty()) {
            const Action action = pending.front();
            pending.pop_front();
            Execute(action, continuing);
            continuing = false;
        }
    }

    HRESULT Execute(Action action, bool continuing) {
        dispatching = true;
        const HRESULT hr = Dispatch(action, wrap, animate ? &slide : nullptr, tray.hWnd, animating, continuing);
        dispatching = false;
        if (FAILED(hr)) pending.clear();
        if (FAILED(hr)) {
            tray.uFlags = NIF_INFO;
            swprintf_s(tray.szInfo, L"The shell request failed (0x%08lX). Windows shortcuts remain available.",
                static_cast<unsigned long>(hr));
            wcscpy_s(tray.szInfoTitle, title);
            tray.dwInfoFlags = NIIF_WARNING;
            Shell_NotifyIconW(NIM_MODIFY, &tray);
        }
        return hr;
    }

    void Menu(HWND window) {
        POINT cursor{};
        GetCursorPos(&cursor);
        HMENU menu = CreatePopupMenu();
        if (!menu) return;
        AppendMenuW(menu, MF_STRING, overviewAction, OverviewLabel());
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        if (HMENU levels = CreatePopupMenu()) {
            for (UINT level : bounceLevels) {
                const std::wstring label = level ? std::to_wstring(level) + L"%" : L"Off";
                AppendMenuW(levels, MF_STRING | (level == slide.bouncePercent ? MF_CHECKED : 0),
                    firstBounce + level, label.c_str());
            }
            AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(levels), L"Bounce strength");
        }
        HMENU times = CreatePopupMenu();
        if (times) {
            for (UINT i = 0; i < ARRAYSIZE(presets); ++i)
                AppendMenuW(times, MF_STRING | (slide.durationMs == presets[i] ? MF_CHECKED : 0),
                    firstTime + i, (Seconds(presets[i]) + L" s").c_str());
            AppendMenuW(times, MF_STRING, customTime, L"Custom...");
            AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(times),
                (L"Animation duration (" + Seconds(slide.durationMs) + L" s)").c_str());
        }
        AppendMenuW(menu, MF_STRING, previous, L"Previous desktop");
        AppendMenuW(menu, MF_STRING, next, L"Next desktop");
        AppendMenuW(menu, MF_STRING, create, L"Create desktop");
        AppendMenuW(menu, MF_STRING, closeDesktop, L"Close current desktop");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING | (wrap ? MF_CHECKED : MF_UNCHECKED),
            toggleWrap, L"Infinite scrolling");
        AppendMenuW(menu, MF_STRING | (StartsWithWindows() && !StartupDisabled() ? MF_CHECKED : MF_UNCHECKED),
            toggleStartup, L"Start with Windows");
        AppendMenuW(menu, MF_STRING, exitUtility, L"Exit");
        SetForegroundWindow(window);
        const auto action = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
            cursor.x, cursor.y, 0, window, nullptr);
        DestroyMenu(menu);
        PostMessageW(window, WM_NULL, 0, 0);
        for (UINT level : bounceLevels) {
            if (static_cast<UINT>(action) != firstBounce + level) continue;
            slide.bouncePercent = level;
            if (RegSetKeyValueW(HKEY_CURRENT_USER, settings, L"BouncePercent", REG_DWORD,
                &level, sizeof(level)) != ERROR_SUCCESS)
                MessageBoxW(window, L"Bounce changed for this session only.", title, MB_ICONWARNING);
            return;
        }
        if (action == customTime || (action >= firstTime && action < firstTime + ARRAYSIZE(presets))) {
            const INT_PTR ms = action == customTime ?
                DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101), window, DurationDialog, slide.durationMs)
                : static_cast<INT_PTR>(presets[action - firstTime]);
            if (ms <= 0) return;
            slide.durationMs = static_cast<UINT>(ms);
            if (RegSetKeyValueW(HKEY_CURRENT_USER, settings, L"DurationMs", REG_DWORD,
                &slide.durationMs, sizeof(slide.durationMs)) != ERROR_SUCCESS)
                MessageBoxW(window, L"Duration changed for this session only.", title, MB_ICONWARNING);
            return;
        }
        if (action) RunAction(static_cast<Action>(action));
    }
};

LRESULT CALLBACK WindowProc(HWND window, UINT msg, WPARAM wparam, LPARAM lparam) {
    if (msg == WM_NCCREATE) {
        const auto* params = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(params->lpCreateParams));
    }
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!app) return DefWindowProcW(window, msg, wparam, lparam);
    if (msg == app->taskbarCreated) {
        app->AddTray(window);
        return 0;
    }
    auto& view = app->overview;
    if (view.open) {
        switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: view.Paint(); return 0;
        case WM_MOUSEWHEEL:
            view.wheel += GET_WHEEL_DELTA_WPARAM(wparam);
            while (abs(view.wheel) >= WHEEL_DELTA) {
                const int dir = view.wheel < 0 ? 1 : -1;
                view.wheel += dir * WHEEL_DELTA;
                view.Move(dir, app->wrap);
            }
            return 0;
        case WM_KEYDOWN:
            if (wparam == VK_ESCAPE) view.Hide();
            if (wparam == VK_RETURN) view.Choose(view.selected);
            if (wparam == VK_UP || wparam == VK_DOWN) view.Move(wparam == VK_DOWN ? 1 : -1, app->wrap);
            return 0;
        case WM_LBUTTONUP: {
            POINT p{GET_X_LPARAM(lparam),GET_Y_LPARAM(lparam)};
            for (int i=0; i<static_cast<int>(view.cards.size()); ++i) {
                if (PtInRect(&view.cards[i].bounds,p)) { view.Choose(i); return 0; }
            }
            view.Hide();
            return 0;
        }
        case WM_RBUTTONUP:
        case WM_CLOSE: view.Hide(); return 0;
        case WM_ACTIVATE:
            if (LOWORD(wparam)==WA_INACTIVE) view.Hide();
            break;
        case WM_DISPLAYCHANGE:
        case WM_SETTINGCHANGE:
        case WM_DESTROY: view.Hide(); break;
        case WM_TIMER:
            if (wparam==Overview::timer) { view.Tick(); return 0; }
            break;
        }
    }
    switch (msg) {
    case chordMessage:
        app->RunAction(overviewAction);
        return 0;
    case WM_HOTKEY:
        app->RunAction(static_cast<Action>(wparam));
        return 0;
    case WM_TIMER:
        if (wparam == slideTimer) app->FinishStep();
        return 0;
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE:
        app->pending.clear();
        app->settling = false;
        app->slide.Reset();
        KillTimer(window, slideTimer);
        app->animating = false;
        if (app->animate && app->slide.multiMonitor) PostMessageW(window, prepareSlide, 0, 0);
        return 0;
    case prepareSlide:
        if (!app->dispatching && !app->animating) {
            app->slide.Prepare(reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(window, GWLP_HINSTANCE)));
        }
        return 0;
    case trayMessage:
        if (LOWORD(lparam) == WM_RBUTTONUP) app->Menu(window);
        if (LOWORD(lparam) == WM_LBUTTONUP) app->RunAction(overviewAction);
        return 0;
    case WM_DESTROY:
        app->UnregisterOverview(window);

        for (auto key : keys) UnregisterHotKey(window, key.action);
        Shell_NotifyIconW(NIM_DELETE, &app->tray);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, msg, wparam, lparam);
}

template<class Check, class Wait>
int WaitForExplorer(Check check, Wait wait) {
    for (unsigned attempt=0;;++attempt) {
        int result=check();
        if (result==0 || result==1 || attempt>=60) return result;
        wait();
    }
}

int Run(HINSTANCE instance, PCWSTR command) {
    if (wcscmp(command, L"--probe") == 0) return SelfTest(false);
    if (wcscmp(command, L"--test-desktops") == 0) return SelfTest(true);
    const int probe = FAILED(CheckWindowsBuild()) ? 14 : WaitForExplorer([] {
        return ShellAvailable() ? SelfTest(false) : 13;
    }, [] { Sleep(1000); });
    if (probe) {
        const wchar_t* reason = probe == 14 ?
            L"This version supports Windows build 26300 and its servicing updates." :
            probe == 13 ? L"Explorer is unavailable in this session. Start the app from your desktop." :
            probe == 2 ? L"Explorer did not provide the virtual desktop interface." :
            probe == 3 ? L"Explorer did not return a valid desktop list." :
            L"The navigation self-test failed.";
        wchar_t message[256]{};
        swprintf_s(message, L"%s\nStartup check %d. Windows shortcuts remain available.", reason, probe);
        MessageBoxW(nullptr, message, title, MB_OK | MB_ICONWARNING);
        return probe;
    }
    App app;
    app.slide.durationMs = LoadDuration();
    DWORD savedBounce{}, bytes = sizeof(savedBounce);
    if (RegGetValueW(HKEY_CURRENT_USER, settings, L"BouncePercent", RRF_RT_REG_DWORD,
        nullptr, &savedBounce, &bytes) == ERROR_SUCCESS) {
        for (UINT level : bounceLevels)
            if (level == savedBounce) app.slide.bouncePercent = level;
    }
    const bool repair=wcscmp(command,L"--repair-startup")==0;
    std::wstring flags=command;
    if (repair) {
        wchar_t previousEntry[MAX_PATH]{};
        DWORD bytesNeeded=sizeof(previousEntry);
        const auto status=RegGetValueW(HKEY_CURRENT_USER,runKey,startupName,RRF_RT_REG_SZ,
            nullptr,previousEntry,&bytesNeeded);
        std::wstring oldFlags;
        if ((status==ERROR_SUCCESS && !PreviousStartup(previousEntry,oldFlags)) ||
            (status!=ERROR_SUCCESS && status!=ERROR_FILE_NOT_FOUND && status!=ERROR_PATH_NOT_FOUND)) {
            MessageBoxW(nullptr,L"Existing startup entry could not be verified. No changes were made.",title,MB_ICONWARNING);
            return 15;
        }
        flags=StartupOptions(previousEntry);
    }
    const std::wstring options = L" " + flags + L" ";
    DWORD savedWrap{}, wrapBytes = sizeof(savedWrap);
    app.wrap = options.find(L" --wrap ") != std::wstring::npos ||
        (RegGetValueW(HKEY_CURRENT_USER, settings, L"Wrap", RRF_RT_REG_DWORD,
            nullptr, &savedWrap, &wrapBytes) == ERROR_SUCCESS && savedWrap != 0);
    app.animate = options.find(L" --instant ") == std::wstring::npos;
    app.slide.multiMonitor = options.find(L" --multi-monitor ") != std::wstring::npos;
    app.taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW cls{};
    cls.hIcon = DesktopIcon(GetSystemMetrics(SM_CXICON));

    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cls.hInstance = instance;
    cls.lpszClassName = L"RanielVerticalDesktop03";
    cls.lpfnWndProc = WindowProc;
    if (!RegisterClassW(&cls)) return 8;
    WNDCLASSW overlay{};
    overlay.hInstance = instance;
    overlay.lpszClassName = L"RanielSlide03";
    overlay.lpfnWndProc = [](HWND window, UINT msg, WPARAM wparam, LPARAM lparam) -> LRESULT {
        if (msg == WM_NCHITTEST) return HTTRANSPARENT;
        return DefWindowProcW(window, msg, wparam, lparam);
    };
    if (!RegisterClassW(&overlay)) return 8;
    HWND window = CreateWindowExW(WS_EX_TOOLWINDOW, cls.lpszClassName, title, WS_POPUP,
        0, 0, 0, 0, nullptr, nullptr, instance, &app);
    if (!window) return 9;
    for (auto key : keys) {
        if (!RegisterHotKey(window, key.action, key.modifiers, key.key)) {
            DestroyWindow(window);
            MessageBoxW(nullptr, L"A shortcut is already registered. Close any earlier Raniel Desktop instance and retry.",
                title, MB_OK | MB_ICONWARNING);
            return 10;
        }
    }
    app.RegisterOverview(window);
    app.AddTray(window);
    if (repair) RepairStartup(flags);
    else UpdateExistingStartup();
    if (!app.shortcut) MessageBoxW(nullptr,
        L"Win+Ctrl+Shift unavailable. Left-click the tray icon for Overview.", title, MB_ICONINFORMATION);
    if (app.animate && app.slide.multiMonitor) PostMessageW(window, prepareSlide, 0, 0);
    MSG message{};
    BOOL result;
    while ((result = GetMessageW(&message, nullptr, 0, 0)) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return result < 0 ? 11 : 0;
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    int count = 0;
    auto arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!arguments) return 14;
    std::wstring command = count > 1 ? arguments[1] : L"";
    for (int i = 2; i < count; ++i) {
        command += L" ";
        command += arguments[i];
    }
    LocalFree(arguments);
    if (command.rfind(L"--test-image ",0)==0) {
        if (FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED))) return 31;
        HBITMAP image=DecodeBackground(command.c_str()+13,1920,1080);
        if (image) DeleteObject(image);
        CoUninitialize();
        return image ? 0 : 32;
    }
    if (command == L"--test-overview-route") {
        App app;
        WNDCLASSW cls{};
        cls.lpfnWndProc=WindowProc;
        cls.hInstance=instance;
        cls.lpszClassName=L"RanielOverviewTest11";
        app.taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
        if (!RegisterClassW(&cls)) return 40;
        HWND host=CreateWindowExW(WS_EX_TOOLWINDOW,cls.lpszClassName,L"",WS_POPUP,
            0,0,320,200,nullptr,nullptr,instance,&app);
        if (!host) return 41;
        app.overview.host=host;
        app.overview.open=true;
        SendMessageW(host,chordMessage,0,0);
        if (app.overview.open) return 44;
        DestroyWindow(host);
        return 0;
    }
    if (command == L"--test-shortcuts") {
        App app;
        HWND host = CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",L"",WS_POPUP,
            0,0,1,1,nullptr,nullptr,instance,nullptr);
        if (!host) return 30;
        app.RegisterOverview(host);
        const bool installed=app.shortcut!=nullptr;
        app.UnregisterOverview(host);
        DestroyWindow(host);
        if (!installed) return 45;
        for (DWORD win : {VK_LWIN,VK_RWIN}) for (DWORD ctrl : {VK_LCONTROL,VK_RCONTROL})
        for (DWORD shift : {VK_LSHIFT,VK_RSHIFT}) for (DWORD extra : {0,VK_UP,VK_DOWN,'A'+0}) {
            OverviewChord chord;
            for (DWORD key : {ctrl,shift,win}) if (chord.Update(key,true)) return 46;
            if (extra) { chord.Update(extra,true); chord.Update(extra,false); }
            if (chord.Update(shift,false) || chord.Update(win,false)) return 47;
            if (chord.Update(ctrl,false)!=(extra==0)) return 48;
            if (chord.Update(ctrl,false)) return 49;
        }
        return 0;
    }
    if (command == L"--test-overview") {
        Overview view;
        view.host = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP,
            0, 0, 1280, 720, nullptr, nullptr, instance, nullptr);
        if (!view.host) return 20;
        view.open = true;
        HDC screen = GetDC(view.host);
        view.wallpaper = CreateCompatibleBitmap(screen,32,24);
        HDC sample = CreateCompatibleDC(screen);
        auto old = SelectObject(sample,view.wallpaper);
        PatBlt(sample,0,0,32,24,WHITENESS);
        SelectObject(sample,old);
        HBITMAP dest=CreateCompatibleBitmap(screen,64,64);
        SelectObject(sample,dest);
        view.Backdrop(sample,{0,0,64,64},255);
        if (GetPixel(sample,32,32)!=RGB(255,255,255)) return 26;
        SelectObject(sample,old);
        DeleteObject(dest);
        DeleteDC(sample);
        ReleaseDC(view.host,screen);
        for (int cardCount : {1,2,3,8}) {
            view.cards.resize(cardCount);
            view.selected = 0;
            view.Move(-1, false);
            if (view.selected != 0) return 21;
            view.Move(-1, true);
            if (view.selected != cardCount-1) return 22;
            for (int i=0; i<cardCount; ++i) {
                view.Move(1,true);
                view.Paint();
                if (view.selected != i || IsRectEmpty(&view.cards[i].bounds)) return 23;
                int visible = 0;
                for (auto& card : view.cards) if (!IsRectEmpty(&card.bounds)) ++visible;
                if (visible != 1 + (i>0) + (i+1<cardCount)) return 24;
            }
        }
        view.Hide();
        DestroyWindow(view.host);
        return view.open || !view.cards.empty() ? 25 : 0;
    }
    if (command == L"--test-duration") {
        for (UINT ms = 100; ms <= 3000; ++ms) if (ParseTime(Seconds(ms)) != ms) return 1;
        return NavigationTest() && ParseTime(L"1,25") == 1250 && !ParseTime(L"3.1") &&
            !ParseTime(L"0.09") && !ParseTime(L"abc") && FindResourceW(instance, MAKEINTRESOURCEW(101), RT_DIALOG) ? 0 : 2;
    }
    if (command == L"--test-icon") {
        for (int pixels : {16,20,24,28,32,40,48,64,96,128,256}) {
            ICONINFO info{};
            if (!GetIconInfo(DesktopIcon(pixels), &info)) return 52;
            BITMAP bitmap{};
            const bool valid = GetObjectW(info.hbmColor, sizeof(bitmap), &bitmap) &&
                bitmap.bmWidth == pixels && bitmap.bmHeight == pixels && bitmap.bmBitsPixel == 32;
            DeleteObject(info.hbmColor);
            DeleteObject(info.hbmMask);
            if (!valid) return 53;
        }
        return 0;
    }
    if (command == L"--test-build") {
        if (!SupportedBuild(L"26300") || SupportedBuild(L"26301") ||
            SupportedBuild(L"26100") || SupportedBuild(L"")) return 50;
        std::wstring flags;
        if (PreviousStartup(L"",flags) || PreviousStartup(L"\"other.exe\"",flags) ||
            !PreviousStartup(L"\"C:\\My Apps\\RanielVerticalDesktop-v0.12.2.exe\" --multi-monitor",flags)
            || flags!=L" --multi-monitor") return 57;
        if (!StartupOptions(L"").empty() ||
            StartupOptions(L"\"C:\\Tools\\RanielVerticalDesktop-v0.13.exe\" --multi-monitor --instant --repair-startup")
                != L" --instant --multi-monitor") return 58;
        int tries=0, waits=0;
        const int results[]={13,2,3,0};
        if (WaitForExplorer([&]{return results[tries++];},[&]{++waits;}) != 0 || waits!=3) return 54;
        waits=0;
        if (WaitForExplorer([]{return 13;},[&]{++waits;}) != 13 || waits!=60) return 55;
        if (WaitForExplorer([]{return 1;},[&]{++waits;}) != 1 || waits!=60) return 56;
        return SUCCEEDED(CheckWindowsBuild()) ? 0 : 51;
    }
    if (command == L"--test-logic") {
        Slide test;
        test.Timing(false);
        if (test.travelMs != 279 || test.settleMs != 171) return 3;
        test.Timing(true);
        if (test.travelMs != 193 || test.settleMs != 171) return 4;
        test.bouncePercent = 0;
        test.Timing(false);
        if (test.travelMs != 450 || test.settleMs) return 5;
        App simulated;
        simulated.animating = true;
        for (Action key : {next, next, previous}) simulated.RunAction(key);
        return NavigationTest() && simulated.pending == std::deque<Action>{next, next, previous} ? 0 : 1;
    }
    if ((command == L"--probe" || command == L"--test-desktops") && !ShellAvailable()) return 13;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr)) return 12;
    const int result = Run(instance, command.c_str());
    CoUninitialize();
    return result;
}
























