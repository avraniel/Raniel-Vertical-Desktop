# Performance and verification

| Check | Result |
| --- | --- |
| Native x64 release build | Passed with MSVC 17.14.45 and Windows SDK 10.0.28000.0 |
| Navigation logic | Passed for first/last boundaries, single-desktop handling, wrapping and an interior step |
| Explorer probe | Exit 13. The sandbox process runs under a different Windows account from interactive Explorer. |
| Temporary desktop create, switch and remove | Stopped at the same identity check, before modifying any desktops |
| Hotkeys, native animation bypass and visible handoff | Pending interactive verification |
| Input latency, per-frame timing, actual FPS, CPU/GPU usage and transition duration | Unmeasured. The GPU prototype is pending. |
| Flicker, double transitions, mixed-monitor behavior and YASB compatibility | Pending GPU and interactive tests |

The 60 FPS target is open. An interactive GPU evaluation should record input-to-present latency separately from the shell call, collect present intervals and CPU/GPU utilization over repeated transitions, and inspect both directions and the final handoff for flashes. On mixed-refresh outputs, record frame pacing per output.

## Experimental slide build

The separate RanielVerticalDesktop-Slide.exe build compiled successfully and passed --test-logic. Its --probe returned 13 under the sandbox process account. No interactive slide timing or RX 580 measurements are available. The target animation time in the DirectComposition curve is 300 ms. Capture is attempted before switching, with a 12 ms frame wait bound that excludes initialization and composition synchronization.

## GPU Slide Preview 3

The release build and boundary/wrapping logic test passed. Visible smoothness and frame timing for this preview remain unmeasured in the interactive desktop session.
