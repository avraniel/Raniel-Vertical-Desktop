# Raniel Vertical Desktop v0.13.1

A Windows 11 x64 tray utility for vertical desktop switching, animated transitions and a wallpaper-backed workspace overview.

**Compatibility** covers the Windows 26300 build family. Each launch checks that Explorer exposes the expected interface and reports a valid desktop list. While Explorer starts, the app retries up to 60 times at one-second intervals. A change to the private interface can still require an app update. The desktop controller uses a private Explorer interface. See [RESEARCH.md](RESEARCH.md) for background.

## Getting started

1. [Build the app](BUILD.md) and exit any older version from its tray menu.
2. Run `build\RanielVerticalDesktop-v0.13.1.exe`.
3. Left-click the tray icon for Overview. Right-click for animation duration, bounce strength, infinite scrolling and [Start with Windows](STARTUP.md).

| Shortcut | Action |
| --- | --- |
| Win + Ctrl + Up / Down | Previous / next desktop |
| Win + Ctrl + Shift | Toggle Overview on release |
| Win + Ctrl + Shift + Down | Create a desktop |
| Win + Ctrl + Shift + Up | Close the current desktop |

Press and release all three modifiers without another key to toggle Overview. The keyboard hook tracks modifier state and cancels the gesture when another key is pressed. It does not record keystrokes.

In Overview, scroll or use the arrow keys to browse. Click a workspace or press Enter to switch. Esc closes Overview. Each card can show a representative window. Wallpaper selection and video frame capture depend on what Windows makes available.

## Animation

Rapid switches queue in order and skip intermediate bounces when another move is queued. Use `--multi-monitor` for additional displays, `--instant` to skip animations or `--wrap` to enable wrapping. Unsupported displays can switch instantly.

The local build and automated checks passed. Live keyboard activation, wallpaper matching and animation smoothness still need interactive verification on the supported Windows build.




