#include "desktop.h"
#include "slide.h"
#include <shellapi.h>
#include <cwchar>
#include <string>

namespace {
constexpr wchar_t title[] = L"Raniel Vertical Desktop v0.3";
constexpr UINT trayMessage = WM_APP + 1;
constexpr UINT prepareSlide = WM_APP + 2;
constexpr UINT_PTR slideTimer = 1;
enum Action { previous = 1, next, create, closeDesktop, exitUtility, toggleStartup };
constexpr wchar_t runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t startupName[] = L"RanielVerticalDesktop";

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
    return RegSetKeyValueW(HKEY_CURRENT_USER, runKey, startupName, REG_SZ, command.c_str(),
        static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
}
struct Hotkey { Action action; UINT modifiers; UINT key; };
constexpr UINT base = MOD_WIN | MOD_CONTROL | MOD_NOREPEAT;
constexpr Hotkey keys[] = {
    {previous, base, VK_UP}, {next, base, VK_DOWN},
    {create, base | MOD_SHIFT, VK_DOWN}, {closeDesktop, base | MOD_SHIFT, VK_UP}
};

HRESULT Dispatch(Action action, bool wrap, Slide* slide, HWND window, bool& animating) {
    ComPtr<ShellDesktopManager> manager;
    DesktopState state;
    HRESULT hr;
    if (FAILED(hr = Connect(manager)) || FAILED(hr = ReadDesktops(*manager.Get(), state))) return hr;
    const auto count = static_cast<int>(state.desktops.size());
    if (action == create) {
        ComPtr<ShellDesktop> created;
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
    const bool staged = slide && slide->Stage(instance);
    hr = manager->SwitchDesktop(state.desktops[target].Get());
    if (staged) {
        animating = SUCCEEDED(hr) && slide->Animate(action == next ? 1 : -1) &&
            SetTimer(window, slideTimer, slide->multiMonitor ? 335 : 310, nullptr) != 0;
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
    ComPtr<ShellDesktop> temporary;
    if (FAILED(manager->CreateDesktop(&temporary))) return 5;
    auto isCurrent = [&](REFGUID expected) {
        ComPtr<ShellDesktop> current;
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
    Slide slide;

    void AddTray(HWND window) {
        tray.hWnd = window;
        tray.uID = 1;
        tray.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        tray.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        tray.uCallbackMessage = trayMessage;
        wcscpy_s(tray.szTip, title);
        Shell_NotifyIconW(NIM_ADD, &tray);
    }

    void RunAction(Action action) {
        if (action == toggleStartup) {
            std::wstring options;
            if (wrap) options += L" --wrap";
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
        if (dispatching) return;
        dispatching = true;
        const bool canAnimate = animate && !animating;
        if (animating) {
            slide.Hide();
            slide.Reset();
            KillTimer(tray.hWnd, slideTimer);
            animating = false;
        }
        const HRESULT hr = Dispatch(action, wrap, canAnimate ? &slide : nullptr, tray.hWnd, animating);
        dispatching = false;
        if (FAILED(hr)) {
            tray.uFlags = NIF_INFO;
            swprintf_s(tray.szInfo, L"The shell request failed (0x%08lX). Windows shortcuts remain available.",
                static_cast<unsigned long>(hr));
            wcscpy_s(tray.szInfoTitle, title);
            tray.dwInfoFlags = NIIF_WARNING;
            Shell_NotifyIconW(NIM_MODIFY, &tray);
        }
    }

    void Menu(HWND window) {
        POINT cursor{};
        GetCursorPos(&cursor);
        HMENU menu = CreatePopupMenu();
        if (!menu) return;
        AppendMenuW(menu, MF_STRING, previous, L"Previous desktop");
        AppendMenuW(menu, MF_STRING, next, L"Next desktop");
        AppendMenuW(menu, MF_STRING, create, L"Create desktop");
        AppendMenuW(menu, MF_STRING, closeDesktop, L"Close current desktop");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING | (StartsWithWindows() ? MF_CHECKED : MF_UNCHECKED),
            toggleStartup, L"Start with Windows");
        AppendMenuW(menu, MF_STRING, exitUtility, L"Exit");
        SetForegroundWindow(window);
        const auto action = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
            cursor.x, cursor.y, 0, window, nullptr);
        DestroyMenu(menu);
        PostMessageW(window, WM_NULL, 0, 0);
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
    switch (msg) {
    case WM_HOTKEY:
        app->RunAction(static_cast<Action>(wparam));
        return 0;
    case WM_TIMER:
        if (wparam == slideTimer) {
            KillTimer(window, slideTimer);
            app->slide.Hide();
            DwmFlush();
            app->animating = false;
        }
        return 0;
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE:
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
        if (LOWORD(lparam) == WM_RBUTTONUP || LOWORD(lparam) == WM_LBUTTONUP) app->Menu(window);
        return 0;
    case WM_DESTROY:
        for (auto key : keys) UnregisterHotKey(window, key.action);
        Shell_NotifyIconW(NIM_DELETE, &app->tray);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, msg, wparam, lparam);
}

int Run(HINSTANCE instance, PCWSTR command) {
    if (wcscmp(command, L"--probe") == 0) return SelfTest(false);
    if (wcscmp(command, L"--test-desktops") == 0) return SelfTest(true);
    const int probe = SelfTest(false);
    if (probe) {
        MessageBoxW(nullptr, L"The virtual desktop backend is unavailable on this Windows build. Use Windows' default shortcuts.",
            title, MB_OK | MB_ICONWARNING);
        return probe;
    }
    App app;
    const std::wstring options = L" " + std::wstring(command) + L" ";
    app.wrap = options.find(L" --wrap ") != std::wstring::npos;
    app.animate = options.find(L" --instant ") == std::wstring::npos;
    app.slide.multiMonitor = options.find(L" --multi-monitor ") != std::wstring::npos;
    app.taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW cls{};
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
    app.AddTray(window);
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
    if (command == L"--test-logic") return NavigationTest() ? 0 : 1;
    if (!ShellAvailable()) return 13;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr)) return 12;
    const int result = Run(instance, command.c_str());
    CoUninitialize();
    return result;
}
