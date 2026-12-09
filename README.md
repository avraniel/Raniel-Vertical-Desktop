# Raniel Vertical Desktop v0.3 — KWin Inspired

GPU Slide Preview 3 for Windows 11 x64. This build is gated to Windows build 26300.10075 because the virtual desktop controller uses a private Explorer API.

Build the executable with [BUILD.md](BUILD.md). Read [RESEARCH.md](RESEARCH.md) for feasibility and [PERFORMANCE.md](PERFORMANCE.md) for verification status.

Exit the previous Raniel utility using its tray icon. Extract this ZIP and run RanielVerticalDesktop-Slide3.exe. Use Win+Ctrl+Down or Win+Ctrl+Up to navigate.

The default restores the original Slide.exe preview's primary-monitor capture and 300 ms smoothstep easing. Secondary monitors switch immediately. The outgoing frame slides away to reveal the live destination.

Launch with --multi-monitor to try animation on all supported outputs using the same smoothstep curve. An output that cannot supply a frame switches instantly. Rotated outputs are skipped. The --instant flag disables animation and --wrap enables desktop wrapping.

The build and navigation test passed. Visible smoothness and frame timing for this build remain unverified in the interactive desktop session. To uninstall, exit via the tray and delete the extracted folder.

## Start with Windows

Right-click the tray icon and select **Start with Windows** to launch the utility at sign-in. See [STARTUP.md](STARTUP.md) for setup and removal.
