#pragma once
#include <windows.h>
#include <servprov.h>
#include <objectarray.h>
#include <wrl/client.h>
#include <vector>

using Microsoft::WRL::ComPtr;

MIDL_INTERFACE("3F07F4BE-B107-441A-AF0F-39D82529072C")
RanielDesktop : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE IsViewVisible(IUnknown*, BOOL*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetId(GUID*) = 0;
};

// Private shell ABI, ordered as documented by the references in RESEARCH.md.
MIDL_INTERFACE("53F5CA0B-158F-4124-900C-057158060B27")
ShellDesktopManager : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetCount(int*) = 0;
    virtual HRESULT STDMETHODCALLTYPE MoveViewToDesktop(IUnknown*, RanielDesktop*) = 0;
    virtual HRESULT STDMETHODCALLTYPE CanViewMoveDesktops(IUnknown*, BOOL*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentDesktop(RanielDesktop**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDesktops(IObjectArray**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetAdjacentDesktop(RanielDesktop*, int, RanielDesktop**) = 0;
    virtual HRESULT STDMETHODCALLTYPE SwitchDesktop(RanielDesktop*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SwitchDesktopAndMoveForegroundView(RanielDesktop*) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateDesktop(RanielDesktop**) = 0;
    virtual HRESULT STDMETHODCALLTYPE MoveDesktop(RanielDesktop*, int) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveDesktop(RanielDesktop*, RanielDesktop*) = 0;
};

struct DesktopState {
    std::vector<ComPtr<RanielDesktop>> desktops;
    int current = -1;
};

inline int Adjacent(int current, int count, int direction, bool wrap) {
    if (count < 2) return -1;
    const int next = current + direction;
    if (next >= 0 && next < count) return next;
    return wrap ? (next + count) % count : -1;
}

inline bool SupportedBuild(PCWSTR family, DWORD revision) {
    return wcscmp(family,L"26300")==0 && (revision==10075 || revision==10251);
}

inline HRESULT CheckWindowsBuild() {
    DWORD build = 0;
    DWORD size = sizeof(build);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
        L"UBR", RRF_RT_REG_DWORD, nullptr, &build, &size) != ERROR_SUCCESS)
        return E_NOTIMPL;
    wchar_t family[16]{};
    size = sizeof(family);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
        L"CurrentBuild", RRF_RT_REG_SZ, nullptr, family, &size) != ERROR_SUCCESS)
        return E_NOTIMPL;
    return SupportedBuild(family,build) ? S_OK : E_NOTIMPL;
}

inline HRESULT Connect(ComPtr<ShellDesktopManager>& manager) {
    if (FAILED(CheckWindowsBuild())) return E_NOTIMPL;

    constexpr GUID immersiveShell{0xc2f03a33, 0x21f5, 0x47fa, {0xb4,0xbb,0x15,0x63,0x62,0xa2,0xf2,0x39}};
    constexpr GUID desktopService{0xc5e0cdca, 0x7b6e, 0x41b2, {0x9f,0xc4,0xd9,0x39,0x75,0xcc,0x46,0x7b}};
    ComPtr<IServiceProvider> provider;
    HRESULT hr = CoCreateInstance(immersiveShell, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&provider));
    if (FAILED(hr)) return hr;
    return provider->QueryService(desktopService, IID_PPV_ARGS(&manager));
}

inline HRESULT ReadDesktops(ShellDesktopManager& manager, DesktopState& state) {
    ComPtr<RanielDesktop> current;
    ComPtr<IObjectArray> desktops;
    GUID currentId{};
    UINT count = 0;
    HRESULT hr;
    if (FAILED(hr = manager.GetCurrentDesktop(&current)) ||
        FAILED(hr = current->GetId(&currentId)) ||
        FAILED(hr = manager.GetDesktops(&desktops)) ||
        FAILED(hr = desktops->GetCount(&count))) return hr;

    state = {};
    for (UINT index = 0; index < count; ++index) {
        ComPtr<RanielDesktop> desktop;
        GUID id{};
        if (FAILED(hr = desktops->GetAt(index, IID_PPV_ARGS(&desktop))) ||
            FAILED(hr = desktop->GetId(&id))) return hr;
        if (IsEqualGUID(id, currentId)) state.current = static_cast<int>(index);
        state.desktops.push_back(std::move(desktop));
    }
    return state.current >= 0 ? S_OK : E_UNEXPECTED;
}


