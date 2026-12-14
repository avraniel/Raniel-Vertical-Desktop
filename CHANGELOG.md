# Changelog

## v0.13.1

- Add sign-in startup repair with path verification and wait up to 60 seconds for Explorer.

## v0.13

- Check Explorer compatibility at startup across Windows 26300 servicing revisions.
- Retry Explorer initialization during sign-in and preserve existing startup preferences when upgrading.

## v0.12.2

- Added a stacked desktop icon for the system tray and executable, with 11 sizes for different display scales.

## v0.12.1

- Allow Windows 26300.10251 through startup validation and retain 26300.10075.
- Distinguish build validation, Explorer connection and desktop enumeration errors.

## v0.12 — Changes since v0.3

- Added adjustable duration, bounce, queued navigation and persistent infinite scrolling.
- Added vertical Overview with wallpaper, window previews and mouse and keyboard navigation.
- Changed the Overview shortcut to Win + Ctrl + Shift on release. Adding an arrow still creates or closes a desktop.
- Added wallpaper source labels and checks for shortcut handling, timing and Overview rendering.

## v0.3 Phase 1 prototype

- Added KWin and Windows compositor feasibility research.
- Added a native x64 controller, vertical hotkeys, tray controls and optional wrapping on the explicitly gated local build.
- Added read-only and temporary-desktop diagnostics.
- Preserved the v0.2 implementation and scripts in a separate backup.

## v0.3 experimental GPU slide

- Added an opt-out D3D11 and DirectComposition outgoing slide for the primary monitor.
- Added instant fallback when a capture or composition step fails.

## GPU Slide Preview 2

- Added per-output capture and a shared DirectComposition start time where available.
- Initialized GPU resources at startup and after display or work-area changes.
- Replaced smoothstep with a 300 ms critically damped response.

## GPU Slide Preview 3

- Restored primary-monitor capture and the original 300 ms smoothstep curve as defaults after feedback that Preview 2 felt less smooth.
- Kept multi-monitor animation available through --multi-monitor.

## v0.3 startup build

- Added a per-user Start with Windows tray toggle.




