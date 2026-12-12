#pragma once
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <memory>

class SlideOutput {
    HMONITOR monitor_;
    bool unavailable_{};
    HWND window_{};
    RECT work_{}, display_{};
    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
    ComPtr<IDXGIOutputDuplication> capture_;
    ComPtr<IDXGISwapChain1> swap_;
    ComPtr<IDCompositionDevice> compositor_;
    ComPtr<IDCompositionTarget> target_;
    ComPtr<IDCompositionVisual> visual_;

    ComPtr<IDXGISwapChain1> incomingSwap_;
    ComPtr<IDCompositionVisual> incoming_;
    bool canCaptureBehind_{};
    LARGE_INTEGER beforeSwitch_{};

    bool Initialize(HINSTANCE instance) {
        MONITORINFO info{sizeof(info)};
        if (!GetMonitorInfoW(monitor_, &info)) return false;
        work_ = info.rcWork;
        display_ = info.rcMonitor;
        const auto width = static_cast<UINT>(work_.right - work_.left);
        const auto height = static_cast<UINT>(work_.bottom - work_.top);
        if (!width || !height) return false;

        ComPtr<IDXGIFactory2> factory;
        if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return false;
        for (UINT a = 0; ; ++a) {
            ComPtr<IDXGIAdapter1> adapter;
            if (FAILED(factory->EnumAdapters1(a, &adapter))) break;
            for (UINT i = 0; ; ++i) {
                ComPtr<IDXGIOutput> output;
                if (FAILED(adapter->EnumOutputs(i, &output))) break;
                DXGI_OUTPUT_DESC desc{};
                if (FAILED(output->GetDesc(&desc)) || desc.Monitor != monitor_ ||
                    desc.Rotation != DXGI_MODE_ROTATION_IDENTITY) continue;
                ComPtr<IDXGIOutput1> output1;
                if (FAILED(output.As(&output1)) ||
                    FAILED(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr,
                        D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
                        &device_, nullptr, &context_)) ||
                    FAILED(output1->DuplicateOutput(device_.Get(), &capture_))) return false;
                break;
            }
            if (capture_) break;
        }
        if (!capture_) return false;
        ComPtr<IDXGIDevice> dxgiDevice;
        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width = width;
        desc.Height = height;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 2;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        desc.Scaling = DXGI_SCALING_STRETCH;
        desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
        window_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW |
            WS_EX_TRANSPARENT | WS_EX_NOREDIRECTIONBITMAP, L"RanielSlide03", L"", WS_POPUP,
            work_.left, work_.top, static_cast<int>(width), static_cast<int>(height),
            nullptr, nullptr, instance, nullptr);
        if (!window_) return false;
        // Keep the outgoing cover visible while duplication samples the desktop beneath it.
        canCaptureBehind_ = SetWindowDisplayAffinity(window_, WDA_EXCLUDEFROMCAPTURE) != FALSE;
        if (canCaptureBehind_ && FAILED(factory->CreateSwapChainForComposition(
                device_.Get(), &desc, nullptr, &incomingSwap_))) canCaptureBehind_ = false;
        return SUCCEEDED(factory->CreateSwapChainForComposition(device_.Get(), &desc, nullptr, &swap_)) &&
            SUCCEEDED(device_.As(&dxgiDevice)) &&
            SUCCEEDED(DCompositionCreateDevice(dxgiDevice.Get(), IID_PPV_ARGS(&compositor_))) &&
            SUCCEEDED(compositor_->CreateTargetForHwnd(window_, TRUE, &target_)) &&
            SUCCEEDED(compositor_->CreateVisual(&visual_)) &&
            SUCCEEDED(visual_->SetContent(swap_.Get())) &&
            SUCCEEDED(target_->SetRoot(visual_.Get()));
    }

public:
    explicit SlideOutput(HMONITOR monitor) : monitor_(monitor) {}
    ~SlideOutput() { Reset(); }

    void Prepare(HINSTANCE instance) {
        if (!unavailable_ && !window_ && !Initialize(instance)) {
            Reset();
            unavailable_ = true;
        }
    }

    void Reset() {
        if (window_) DestroyWindow(window_);
        window_ = nullptr;
        incoming_.Reset();
        incomingSwap_.Reset();
        visual_.Reset();
        target_.Reset();
        compositor_.Reset();
        swap_.Reset();
        capture_.Reset();
        context_.Reset();
        device_.Reset();
    }

    bool Stage(HINSTANCE instance, DWORD timeout, bool continuing) {
        Prepare(instance);
        if (!window_) return false;

        const bool reuse = continuing && incoming_;
        if (reuse) {
            swap_.Swap(incomingSwap_);
            if (FAILED(visual_->SetContent(swap_.Get()))) { Reset(); return false; }
        }
        if (FAILED(visual_->RemoveAllVisuals()) || FAILED(visual_->SetOffsetY(0.0f)) ||
            FAILED(compositor_->Commit())) { Reset(); return false; }
        incoming_.Reset();
        return reuse || CopyFrame(swap_.Get(), timeout, false);
    }

    bool CopyFrame(IDXGISwapChain1* chain, DWORD timeout, bool destination) {
        DXGI_OUTDUPL_FRAME_INFO frame{};
        ComPtr<IDXGIResource> desktop;
        const HRESULT acquired = capture_->AcquireNextFrame(timeout, &frame, &desktop);
        if (acquired == DXGI_ERROR_WAIT_TIMEOUT) return false;
        if (FAILED(acquired) && destination) return false;
        if (FAILED(acquired)) {
            Reset();
            return false;
        }

        ComPtr<ID3D11Texture2D> source, buffer;
        bool copied = false;
        if ((!destination || frame.LastPresentTime.QuadPart > beforeSwitch_.QuadPart) &&
            SUCCEEDED(desktop.As(&source)) && SUCCEEDED(chain->GetBuffer(0, IID_PPV_ARGS(&buffer)))) {
            D3D11_TEXTURE2D_DESC texture{};
            source->GetDesc(&texture);
            const D3D11_BOX area{
                static_cast<UINT>(work_.left - display_.left),
                static_cast<UINT>(work_.top - display_.top), 0,
                static_cast<UINT>(work_.right - display_.left),
                static_cast<UINT>(work_.bottom - display_.top), 1
            };
            if (area.right <= texture.Width && area.bottom <= texture.Height) {
                context_->CopySubresourceRegion(buffer.Get(), 0, 0, 0, 0, source.Get(), 0, &area);
                copied = true;
            }
        }
        const HRESULT released = capture_->ReleaseFrame();
        if (!copied || FAILED(released) || FAILED(chain->Present(0, DXGI_PRESENT_DO_NOT_WAIT))) {
            if (!destination) Reset();
            return false;
        }
        return true;
    }

    bool CanCaptureBehind() const { return canCaptureBehind_; }

    void CaptureIncoming(int direction, DWORD waitMs) {
        if (!canCaptureBehind_ || !CopyFrame(incomingSwap_.Get(), waitMs, true)) return;
        // The child inherits the parent's animated translation. Their edges stay one height apart.
        const float offset = static_cast<float>((work_.bottom - work_.top) * direction);
        if (FAILED(compositor_->CreateVisual(&incoming_)) ||
            FAILED(incoming_->SetContent(incomingSwap_.Get())) ||
            FAILED(incoming_->SetOffsetY(offset)) ||
            FAILED(visual_->AddVisual(incoming_.Get(), TRUE, nullptr))) incoming_.Reset();
    }

    void Show() { ShowWindow(window_, SW_SHOWNOACTIVATE); }
    void MarkSwitch() { QueryPerformanceCounter(&beforeSwitch_); }

    LARGE_INTEGER NextFrameTime() const {
        DCOMPOSITION_FRAME_STATISTICS frames{};
        if (FAILED(compositor_->GetFrameStatistics(&frames))) return {};
        return frames.nextEstimatedFrameTime;
    }

    bool Animate(int direction, LARGE_INTEGER beginTime, double seconds, double bounce, bool settling) {

        const float distance = static_cast<float>(work_.bottom - work_.top) * static_cast<float>(-direction);
        ComPtr<IDCompositionAnimation> animation;
        if (FAILED(compositor_->CreateAnimation(&animation))) return false;
        if (beginTime.QuadPart) animation->SetAbsoluteBeginTime(beginTime);
        // Reach the edge, rebound into the work area, then settle without exposing a gap.
        const auto segment = [&](double start, double span, double from, double to, double slope) {
            const double delta = (to - from) * distance;
            const double t = span * seconds;
            return SUCCEEDED(animation->AddCubic(start * seconds, static_cast<float>(from * distance),
                static_cast<float>(slope * delta / t),
                static_cast<float>((3 - 2 * slope) * delta / (t * t)),
                static_cast<float>((slope - 2) * delta / (t * t * t))));
        };
        if (settling) {
            constexpr double split = 16.0 / 38.0;
            if (!segment(0, split, 1, 1 - bounce, 0) ||
                !segment(split, 1 - split, 1 - bounce, 1, 0)) return false;
        } else if (!segment(0, 1, 0, 1, bounce > 0 ? 1.65 : 3.0)) return false;
        return SUCCEEDED(animation->End(seconds, distance)) &&
            SUCCEEDED(visual_->SetOffsetY(animation.Get())) &&
            SUCCEEDED(compositor_->Commit());
    }

    void Hide() {
        if (window_) ShowWindow(window_, SW_HIDE);
    }
};

class Slide {
    std::vector<std::unique_ptr<SlideOutput>> outputs_;
    std::vector<SlideOutput*> staged_;

    static BOOL CALLBACK AddOutput(HMONITOR monitor, HDC, LPRECT, LPARAM data) {
        auto& self = *reinterpret_cast<Slide*>(data);
        self.outputs_.push_back(std::make_unique<SlideOutput>(monitor));
        return TRUE;
    }

public:
    UINT bouncePercent = 3;
    bool multiMonitor{}; UINT durationMs = 450;

    void Prepare(HINSTANCE instance) {
        if (outputs_.empty()) {
            if (multiMonitor) {
                EnumDisplayMonitors(nullptr, nullptr, AddOutput, reinterpret_cast<LPARAM>(this));
            } else {
                const auto primary = MonitorFromPoint(POINT{}, MONITOR_DEFAULTTOPRIMARY);
                if (primary) outputs_.push_back(std::make_unique<SlideOutput>(primary));
            }
        }
        for (const auto& output : outputs_) output->Prepare(instance);
    }

    bool Stage(HINSTANCE instance, bool continuing) {
        Hide();
        if (outputs_.empty()) Prepare(instance);
        const auto started = GetTickCount64();
        for (const auto& output : outputs_) {
            const auto elapsed = GetTickCount64() - started;
            const DWORD remaining = elapsed < 12 ? static_cast<DWORD>(12 - elapsed) : 0;
            if (output->Stage(instance, remaining, continuing)) staged_.push_back(output.get());
        }
        if (staged_.empty()) return false;
        for (auto* output : staged_) output->Show();
        if (SUCCEEDED(DwmFlush())) {
            for (auto* output : staged_) output->MarkSwitch();
            return true;
        }
        Hide();
        return false;
    }

    UINT travelMs{}, settleMs{}, activeBounce{};
    int activeDirection{};

    void Timing(bool continuing) {
        activeBounce = bouncePercent;
        settleMs = activeBounce ? durationMs * 38 / 100 : 0;
        travelMs = durationMs - settleMs;
        if (continuing && travelMs > 150) travelMs = 150 + (travelMs - 150) / 3;
    }

    bool Settle() {
        bool moved = false;
        for (auto* output : staged_) {
            if (output->Animate(activeDirection, {}, settleMs / 1000.0, activeBounce / 100.0, true))
                moved = true;
        }
        return moved;
    }

    bool Animate(int direction) {
        activeDirection = direction;
        if (staged_.empty()) return false;
        bool capture = false;
        for (auto* output : staged_) capture |= output->CanCaptureBehind();
        if (capture && SUCCEEDED(DwmFlush()) && SUCCEEDED(DwmFlush())) {
            const auto start = GetTickCount64();
            for (auto* output : staged_) {
                const auto elapsed = GetTickCount64() - start;
                output->CaptureIncoming(direction, elapsed < 16 ? static_cast<DWORD>(16 - elapsed) : 0);
            }
        }
        const auto beginTime = staged_.size() > 1 ? staged_.front()->NextFrameTime() : LARGE_INTEGER{};
        bool animated = false;
        for (auto* output : staged_) {
            if (output->Animate(direction, beginTime, travelMs / 1000.0, activeBounce / 100.0, false)) animated = true;
            else output->Hide();
        }
        return animated;
    }

    void Hide() {
        for (auto* output : staged_) output->Hide();
        staged_.clear();
    }

    void Reset() {
        Hide();
        outputs_.clear();
    }
};






