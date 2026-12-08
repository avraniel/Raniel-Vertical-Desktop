# Phase 0 feasibility

KWin's Slide effect responds to desktop and gesture events. Its per-output state advances two damped springs using the render view's animation clock. It retargets from the current spring or gesture position, uses normalized desktop grid coordinates, adjusts for wrapping, then translates and clips each relevant window to the output. It keeps both workspaces paintable through compositor-owned visibility references. Docks are elevated, all-desktop windows can stay fixed, and wallpaper movement is optional. Outputs use their own render clocks and geometry, so the code does not imply hardware frame lock. No KWin code is incorporated.

- [KWin upstream](https://invent.kde.org/plasma/kwin)
- [KWin Slide implementation, GitHub mirror](https://github.com/KDE/kwin/blob/master/src/plugins/slide/slide.cpp)

The public virtual desktop manager can inspect or move windows but has no switch, create, or remove method. Native keyboard commands have the widest compatibility and leave Windows in charge of animation. VirtualDesktopAccessor and MScholtes VirtualDesktop use private shell interfaces, with version-specific layouts. Windhawk Virtual Desktop Helper distinguishes the plain switch from the animated switch. The plain call is the candidate for bypassing the horizontal animation for this utility's own actions. It leaves shell settings alone, but compatibility needs a build and interface check plus local validation. Windhawk's animation mods hook Explorer on Windows 11 and depend on private behavior, so neither is required.

- [Microsoft virtual desktop manager](https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/nn-shobjidl_core-ivirtualdesktopmanager)
- [VirtualDesktopAccessor](https://github.com/Ciantic/VirtualDesktopAccessor)
- [MScholtes ABI reference](https://github.com/MScholtes/VirtualDesktop/blob/master/VirtualDesktop11-24H2.cs)
- [Windhawk Virtual Desktop Helper](https://github.com/ramensoftware/windhawk-mods/blob/main/mods/virtual-desktop-helper.wh.cpp)
- [Windhawk suppression mod](https://windhawk.net/mods/disable-virtual-desktop-transition)
- [Windhawk duration and easing mod](https://windhawk.net/mods/smooth-virtual-desktop-switching)

DWM owns the system scene. DirectComposition can animate application visuals on DWM's schedule. There is no documented extension point to substitute a workspace effect in the Windows shell or obtain the whole hidden workspace as a live scene. DXGI desktop duplication gives a GPU texture of the visible output and requires reacquisition on display or desktop changes that invalidate duplication. Windows Graphics Capture gives D3D frames for a selected display/window and has capture policy and border considerations. Neither guarantees both live workspaces. Per-window capture adds z-order, transparency, cloaking and lifetime problems. Caching desktops gives the desired two-sided motion at the cost of stale content and more memory. Capturing the destination after switching requires masking the handoff and can reproduce the delay or flash.

- [DirectComposition](https://learn.microsoft.com/en-us/windows/win32/directcomp/directcomposition-portal)
- [DXGI desktop duplication](https://learn.microsoft.com/en-us/windows/win32/direct3ddxgi/desktop-dup-api)
- [Windows Graphics Capture](https://learn.microsoft.com/en-us/windows/apps/develop/media-authoring-processing/screen-capture)

Start by probing and testing the private controller on the local 26300.10075 build. For animation, test a single-output D3D11/DirectComposition overlay using the outgoing desktop texture, then reveal the live destination under it. A work-area clip can preserve registered edge appbars, though embedded panels and popups require validation. An outgoing-only overlay trades the incoming slide for freshness. Plan one GPU copy per transition, and a compositor-driven transform with no per-frame CPU uploads. A 1920x1080 BGRA surface costs about 8 MiB per buffer, and 3840x2160 costs about 32 MiB. At 60 Hz each frame has about 16.7 ms and a 300 ms transition spans about 18 refresh intervals. GPU capture readiness and shell/overlay handoff are the major latency unknowns. Measure them on the RX 580 before enabling the effect by default or expanding to multiple outputs.
