# Build

Install Visual Studio 2022 Build Tools with the MSVC x64 toolset and a Windows SDK. Run build.cmd from Command Prompt or PowerShell. It locates Visual Studio using vswhere, activates the x64 developer environment and compiles C++20 with warnings treated as errors and a static C++ runtime.

The output is build\RanielVerticalDesktop-v0.13.1.exe. The executable uses inbox Windows libraries.

Run these checks in PowerShell after building.

```powershell
$exe = '.\build\RanielVerticalDesktop-v0.13.1.exe'
foreach ($test in '--test-icon','--test-build','--test-logic','--test-duration','--test-overview','--test-shortcuts','--test-overview-route') {
    $p = Start-Process $exe -ArgumentList $test -Wait -PassThru
    if ($p.ExitCode) { throw "$test failed with exit code $($p.ExitCode)" }
}
```

Run `--probe` separately in an interactive Windows session to check Explorer access.




