#pragma once
#include <wincodec.h>

// Decode the actual desktop image, including the extensionless Windows wallpaper cache.
inline HBITMAP DecodeBackground(PCWSTR path, int width, int height) {
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapScaler> scaler;
    ComPtr<IWICFormatConverter> convert;
    UINT w{}, h{};
    if (!path || !*path || FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,
        CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateDecoderFromFilename(path,nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&decoder)) ||
        FAILED(decoder->GetFrame(0,&frame)) || FAILED(frame->GetSize(&w,&h)) || !w || !h) return nullptr;
    const double scale = min(1.0,min(4096.0/max(w,h),max(double(width)/w,double(height)/h)));
    w=max(1u,UINT(w*scale)); h=max(1u,UINT(h*scale));
    if (FAILED(factory->CreateBitmapScaler(&scaler)) ||
        FAILED(scaler->Initialize(frame.Get(),w,h,WICBitmapInterpolationModeLinear)) ||
        FAILED(factory->CreateFormatConverter(&convert)) ||
        FAILED(convert->Initialize(scaler.Get(),GUID_WICPixelFormat32bppBGR,WICBitmapDitherTypeNone,
            nullptr,0,WICBitmapPaletteTypeCustom))) return nullptr;
    BITMAPINFO info{};
    auto& header=info.bmiHeader;
    header.biSize=sizeof(header);
    header.biWidth=static_cast<LONG>(w);
    header.biHeight=-static_cast<LONG>(h);
    header.biPlanes=1;
    header.biBitCount=32;
    void* bits{};
    HBITMAP image=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    if (image && FAILED(convert->CopyPixels(nullptr,w*4,w*h*4,static_cast<BYTE*>(bits)))) {
        DeleteObject(image);
        return nullptr;
    }
    return image;
}

struct StudioFrame {
    HMONITOR monitor;
    HBITMAP image{};
    static BOOL CALLBACK Visit(HWND hwnd, LPARAM param) {
        auto& self=*reinterpret_cast<StudioFrame*>(param);
        if (!IsWindowVisible(hwnd) || MonitorFromWindow(hwnd,MONITOR_DEFAULTTONULL)!=self.monitor) return TRUE;
        wchar_t parent[64]{};
        GetClassNameW(GetParent(hwnd),parent,ARRAYSIZE(parent));
        if (wcscmp(parent,L"WorkerW") && wcscmp(parent,L"Progman")) return TRUE;
        DWORD pid{};
        GetWindowThreadProcessId(hwnd,&pid);
        HANDLE proc=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
        if (!proc) return TRUE;
        wchar_t path[1024]{};
        DWORD length=ARRAYSIZE(path);
        BOOL ok=QueryFullProcessImageNameW(proc,0,path,&length);
        CloseHandle(proc);
        auto name=wcsrchr(path,L'\\');
        if (!ok || !name || _wcsicmp(name+1,L"RanielWallpaperStudio.exe")) return TRUE;
        RECT r{};
        if (!GetClientRect(hwnd,&r) || r.right<100 || r.bottom<100) return TRUE;
        HDC screen=GetDC(nullptr), dc=CreateCompatibleDC(screen);
        HBITMAP bitmap=CreateCompatibleBitmap(screen,r.right,r.bottom);
        auto prior=SelectObject(dc,bitmap);
        PatBlt(dc,0,0,r.right,r.bottom,BLACKNESS);
        DWORD_PTR reply{};
        const auto painted=SendMessageTimeoutW(hwnd,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(dc),
            PRF_CLIENT,SMTO_ABORTIFHUNG|SMTO_BLOCK,60,&reply);
        if (painted) {
            for (int i=1;i<=5;++i) {
                COLORREF pixel=GetPixel(dc,i*r.right/6,i*r.bottom/6);
                if (pixel && pixel!=CLR_INVALID) { self.image=bitmap; break; }
            }
        }
        SelectObject(dc,prior);
        DeleteDC(dc);
        ReleaseDC(nullptr,screen);
        if (!self.image) DeleteObject(bitmap);
        return !self.image;
    }
    static BOOL CALLBACK Root(HWND hwnd, LPARAM param) {
        wchar_t cls[64]{};
        GetClassNameW(hwnd,cls,ARRAYSIZE(cls));
        if (!wcscmp(cls,L"WorkerW") || !wcscmp(cls,L"Progman")) EnumChildWindows(hwnd,Visit,param);
        return !reinterpret_cast<StudioFrame*>(param)->image;
    }
};

