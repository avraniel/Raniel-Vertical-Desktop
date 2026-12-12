#pragma once
#include <shobjidl.h>
#include <windowsx.h>
#include "background.h"

struct Overview {
    HBITMAP wallpaper{};
    ~Overview() { if (wallpaper) DeleteObject(wallpaper); }

    std::wstring backgroundName;
    void LoadWallpaper(HMONITOR monitor, const GUID& desktopId) {
        backgroundName=L"Solid background";
        if (wallpaper) DeleteObject(wallpaper);
        wallpaper = nullptr;
        StudioFrame studio{monitor};
        EnumWindows(StudioFrame::Root,reinterpret_cast<LPARAM>(&studio));
        if (studio.image) { wallpaper=studio.image; backgroundName=L"Wallpaper Studio"; return; }
        std::wstring path;
        ComPtr<IDesktopWallpaper> desk;
        if (SUCCEEDED(CoCreateInstance(__uuidof(DesktopWallpaper), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&desk)))) {
            UINT count{};
            desk->GetMonitorDevicePathCount(&count);
            for (UINT i=0; i<count; ++i) {
                PWSTR id{}, file{};
                if (FAILED(desk->GetMonitorDevicePathAt(i,&id))) continue;
                RECT r{};
                if (SUCCEEDED(desk->GetMonitorRECT(id,&r)) &&
                    MonitorFromRect(&r, MONITOR_DEFAULTTONULL)==monitor &&
                    SUCCEEDED(desk->GetWallpaper(id,&file)) && file) path=file;
                CoTaskMemFree(file);
                CoTaskMemFree(id);
                if (!path.empty()) break;
            }
        }
        MONITORINFO info{sizeof(info)};
        GetMonitorInfoW(monitor,&info);
        const auto r=info.rcMonitor;
        auto load=[&](PCWSTR file) {
            if (wallpaper || !file || !*file) return;
            wallpaper=DecodeBackground(file,r.right-r.left,r.bottom-r.top);
            if (wallpaper) {
                const auto leaf=wcsrchr(file,L'\\');
                backgroundName=leaf ? leaf+1 : file;
            }
        };
        auto registryImage=[&](PCWSTR key,PCWSTR value) {
            wchar_t filename[2048]{};
            DWORD bytes=sizeof(filename);
            if (!wallpaper && RegGetValueW(HKEY_CURRENT_USER,key,value,RRF_RT_REG_SZ,
                nullptr,filename,&bytes)==ERROR_SUCCESS) load(filename);
        };
        wchar_t guid[40]{};
        StringFromGUID2(desktopId,guid,ARRAYSIZE(guid));
        std::wstring key=L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\VirtualDesktops\\Desktops\\";
        key+=guid;
        registryImage(key.c_str(),L"Wallpaper");
        load(path.c_str());
        registryImage(L"Control Panel\\Desktop",L"Wallpaper");
        wchar_t file[2048]{};
        if (!wallpaper && SystemParametersInfoW(SPI_GETDESKWALLPAPER,ARRAYSIZE(file),file,0)) load(file);
        if (!wallpaper) {
            wchar_t cached[1024]{};
            const DWORD n=ExpandEnvironmentStringsW(L"%APPDATA%\\Microsoft\\Windows\\Themes\\TranscodedWallpaper",
                cached,ARRAYSIZE(cached));
            if (n && n<=ARRAYSIZE(cached)) load(cached);
        }
    }

    void Backdrop(HDC dc, RECT r, BYTE opacity) const {
        BITMAP bm{};
        if (!wallpaper || !GetObjectW(wallpaper,sizeof(bm),&bm)) return;
        const int w=r.right-r.left, h=r.bottom-r.top;
        if (w<=0 || h<=0 || bm.bmWidth<=0 || bm.bmHeight<=0) return;
        const double ratio=min(double(bm.bmWidth)/w,double(bm.bmHeight)/h);
        const int sw=max(1,int(w*ratio)), sh=max(1,int(h*ratio));
        HDC src=CreateCompatibleDC(dc);
        auto prior=SelectObject(src,wallpaper);
        AlphaBlend(dc,r.left,r.top,w,h,src,(bm.bmWidth-sw)/2,(bm.bmHeight-sh)/2,sw,sh,
            BLENDFUNCTION{AC_SRC_OVER,0,opacity,0});
        SelectObject(src,prior);
        DeleteDC(src);
    }
    struct Card {
        GUID id{};
        HWND source{};
        HTHUMBNAIL thumb{};
        std::wstring caption;
        RECT bounds{};
        int count{};
    };
    std::vector<Card> cards;
    ComPtr<IVirtualDesktopManager> lookup;
    HWND host{};
    int current{}, selected{}, wheel{};
    bool open{}, closing{}, motion{};
    ULONGLONG start{};
    static constexpr UINT_PTR timer = 9;

    static BOOL CALLBACK Collect(HWND w, LPARAM context) {
        auto& self = *reinterpret_cast<Overview*>(context);
        if (w == self.host || !IsWindowVisible(w) || GetWindow(w, GW_OWNER) ||
            (GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) return TRUE;
        wchar_t label[180]{};
        GUID id{};
        if (!GetWindowTextW(w, label, ARRAYSIZE(label)) ||
            FAILED(self.lookup->GetWindowDesktopId(w, &id))) return TRUE;
        for (auto& card : self.cards) {
            if (!IsEqualGUID(id, card.id)) continue;
            ++card.count;
            if (!card.source || (IsIconic(card.source) && !IsIconic(w))) {
                card.source = w;
                card.caption = label;
            }
            break;
        }
        return TRUE;
    }

    void Hide() {
        if (!open) return;
        open = closing = false;
        KillTimer(host, timer);
        for (auto& c : cards) if (c.thumb) DwmUnregisterThumbnail(c.thumb);
        cards.clear();
        ShowWindow(host, SW_HIDE);
    }

    void Show(HWND window, bool animate) {
        ComPtr<ShellDesktopManager> manager;
        DesktopState state;
        if (FAILED(Connect(manager)) || FAILED(ReadDesktops(*manager.Get(), state))) {
            MessageBoxW(nullptr, L"Could not read desktops.", L"Desktop Overview", MB_ICONWARNING);
            return;
        }
        host = window;
        cards.clear();
        cards.resize(state.desktops.size());
        for (size_t i = 0; i < cards.size(); ++i)
            if (FAILED(state.desktops[i]->GetId(&cards[i].id))) { cards.clear(); return; }
        if (SUCCEEDED(CoCreateInstance(__uuidof(VirtualDesktopManager), nullptr, CLSCTX_ALL,
                                      IID_PPV_ARGS(&lookup)))) {
            EnumWindows(Collect, reinterpret_cast<LPARAM>(this));
            lookup.Reset();
        }
        current = selected = state.current;
        wheel = 0;
        motion = animate;
        POINT point{};
        GetCursorPos(&point);
        MONITORINFO info{sizeof(info)};
        if (!GetMonitorInfoW(MonitorFromPoint(point, MONITOR_DEFAULTTOPRIMARY), &info)) return;
        LoadWallpaper(MonitorFromPoint(point, MONITOR_DEFAULTTOPRIMARY),cards[current].id);
        RECT r = info.rcWork;
        SetWindowPos(host, HWND_TOPMOST, r.left, r.top, r.right-r.left, r.bottom-r.top, SWP_NOACTIVATE);
        open = true;
        start = motion && SetTimer(host, timer, 15, nullptr) ? GetTickCount64() : 0;
        ShowWindow(host, SW_SHOW);
        SetForegroundWindow(host);
        SetFocus(host);
        InvalidateRect(host, nullptr, FALSE);
        UpdateWindow(host);
    }

    void Move(int direction, bool wrap) {
        if (closing) return;
        const int index = Adjacent(selected, static_cast<int>(cards.size()), direction, wrap);
        if (index >= 0) selected = index;
        start = 0;
        KillTimer(host, timer);
        InvalidateRect(host, nullptr, FALSE);
    }

    void Commit() {
        GUID target = cards[selected].id;
        Hide();
        ComPtr<ShellDesktopManager> manager;
        DesktopState state;
        if (SUCCEEDED(Connect(manager)) && SUCCEEDED(ReadDesktops(*manager.Get(), state))) {
            for (auto& desktop : state.desktops) {
                GUID id{};
                if (SUCCEEDED(desktop->GetId(&id)) && IsEqualGUID(target, id) &&
                    SUCCEEDED(manager->SwitchDesktop(desktop.Get()))) return;
            }
        }
        MessageBoxW(nullptr, L"Desktop unavailable. Reopen Desktop Overview.", L"Desktop Overview", MB_ICONWARNING);
    }

    void Choose(int index) {
        if (closing) return;
        selected = index;
        closing = true;
        if (!motion || !SetTimer(host, timer, 15, nullptr)) { Commit(); return; }
        start = GetTickCount64();
    }

    void Tick() {
        if (!open || !start) return;
        if (GetTickCount64() - start >= 180) {
            KillTimer(host, timer);
            if (closing) { Commit(); return; }
            start = 0;
        }
        InvalidateRect(host, nullptr, FALSE);
    }

    void Paint() {
        PAINTSTRUCT ps{};
        HDC screen = BeginPaint(host, &ps);
        RECT client{};
        GetClientRect(host, &client);
        const int w = client.right, h = client.bottom;
        HDC dc = CreateCompatibleDC(screen);
        HBITMAP buffer = CreateCompatibleBitmap(screen, w, h);
        auto oldBitmap = SelectObject(dc, buffer);
        SetBkMode(dc, TRANSPARENT);
        auto box = [&](RECT r, COLORREF color) {
            SetDCBrushColor(dc, color);
            FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        };
        auto label = [&](RECT r, const std::wstring& str, int size, COLORREF color) {
            auto font = CreateFontW(-size,0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,0,0,
                                    CLEARTYPE_QUALITY,0,L"Segoe UI");
            auto prior = SelectObject(dc,font);
            SetTextColor(dc,color);
            DrawTextW(dc,str.c_str(),-1,&r,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
            SelectObject(dc,prior);
            DeleteObject(font);
        };
        const auto mint = RGB(97,232,199);
        const auto soft = RGB(163,181,203);
        box(client,RGB(9,14,24));
        Backdrop(dc,client,155);
        const int unit = max(12,min(w/55,h/48));
        const int width = min(w-30,int(w*0.57)), height = int(h*0.57), left = (w-width)/2;
        const int total = static_cast<int>(cards.size());
        const int top = (h-height)/2;
        label({unit,0,w,unit*3},L"Workspaces    "+std::to_wstring(selected+1)+L" / "+
            std::to_wstring(total),unit,RGB(243,248,255));
        label({unit,3*unit,left-unit,5*unit},backgroundName,unit-2,soft);
        label({unit,h-4*unit,left-unit,h-2*unit},L"Scroll to browse",unit-1,soft);
        label({unit,h-2*unit,left-unit,h},L"Enter to switch   ·   Esc to close",unit-2,soft);
        double t = start ? min(1.0,static_cast<double>(GetTickCount64()-start)/180.0) : 1.0;
        const double zoom = closing ? t*t : (1-t)*(1-t);
        for (int i=0; i<total; ++i) {
            auto& c = cards[i];
            c.bounds = {};
            if (abs(i-selected)>1) {
                if (c.thumb) { DwmUnregisterThumbnail(c.thumb); c.thumb=nullptr; }
                continue;
            }
            const int y = top+(i-selected)*(height+unit);
            RECT r{left,y,left+width,y+height};
            c.bounds = r;
            box(r,i==selected ? mint : RGB(74,85,101));
            InflateRect(&r,-3,-3);
            box(r,RGB(20,30,44));
            Backdrop(dc,r,i==selected ? 255 : 195);
            if (i==selected) {
            const int mid = h/2;
            label({unit,mid-unit,left-unit,mid+unit},L"Desktop "+std::to_wstring(i+1)+
                (i==current ? L"   •   Current" : L""),unit,i==selected?mint:soft);
            label({unit,mid+unit,left-unit,mid+3*unit},c.source ? c.caption : L"No visible windows",unit-2,soft);
            }
            RECT dest=r;
            InflateRect(&dest,-width/10,-height/10);
            if (!c.source) continue;
            if (!c.thumb && FAILED(DwmRegisterThumbnail(host,c.source,&c.thumb))) continue;
            SIZE size{};
            if (FAILED(DwmQueryThumbnailSourceSize(c.thumb,&size)) || size.cx<=0 || size.cy<=0) continue;
            const double scale = min(double(dest.right-dest.left)/size.cx,double(dest.bottom-dest.top)/size.cy);
            const int cx=(dest.left+dest.right)/2, cy=(dest.top+dest.bottom)/2;
            const int dx=int(size.cx*scale/2), dy=int(size.cy*scale/2);
            dest={cx-dx,cy-dy,cx+dx,cy+dy};
            if (i==selected && zoom>0) {
                const auto mix=[&](int a,int b){return int(a+(b-a)*zoom);};
                dest={mix(dest.left,0),mix(dest.top,0),mix(dest.right,w),mix(dest.bottom,h)};
            }
            DWM_THUMBNAIL_PROPERTIES props{};
            props.dwFlags=DWM_TNP_RECTDESTINATION|DWM_TNP_VISIBLE;
            props.rcDestination=dest;
            props.dwFlags |= DWM_TNP_OPACITY;
            props.opacity = i==selected ? 255 : 170;
            props.fVisible=i==selected || zoom<0.05;
            DwmUpdateThumbnailProperties(c.thumb,&props);
        }
        BitBlt(screen,0,0,w,h,dc,0,0,SRCCOPY);
        SelectObject(dc,oldBitmap);
        DeleteObject(buffer);
        DeleteDC(dc);
        EndPaint(host,&ps);
    }
};






