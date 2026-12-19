#Requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Python,
    [Parameter(Mandatory)][ValidateSet('gsw-ui-clock', 'gsw-ui-performance')][string]$EvidenceName
)

$ErrorActionPreference='Stop'
if ($env:GITHUB_ACTIONS -ne 'true' -or -not $IsWindows) { throw 'Remote Windows only.' }
$root=Join-Path $env:RUNNER_TEMP $EvidenceName
New-Item -ItemType Directory -Path $root | Out-Null
"GSW_UI_PERF_ROOT=$root" | Out-File $env:GITHUB_ENV -Encoding utf8 -Append
$os=Get-CimInstance Win32_OperatingSystem -Property Caption,BuildNumber
Write-Host "Clock host: $($os.Caption) build $($os.BuildNumber) / $env:ImageVersion"
if ($os.Caption -notmatch 'Windows Server 2025') { throw 'A Windows Server 2025 host is required.' }
"GSW_UI_WINDOWS_BUILD=$($os.BuildNumber)" | Out-File $env:GITHUB_ENV -Encoding utf8 -Append

& ./scripts/setup_native_ci_display.ps1
& $Python -I -B "$PSScriptRoot/test_admission.py"
if ($LASTEXITCODE -ne 0) { throw 'Admission receipt controls failed.' }

# Resolve the installed Visual Studio once, then pin both application builds to it.
$build=Join-Path $env:RUNNER_TEMP 'ui-host-check'
cmake -S $PSScriptRoot -B $build -A x64
if ($LASTEXITCODE -ne 0) { throw 'Preflight configuration failed.' }
$generator=(Get-Content -LiteralPath "$build/CMakeCache.txt" |
    Where-Object { $_ -match '^CMAKE_GENERATOR:INTERNAL=' }) -replace '^CMAKE_GENERATOR:INTERNAL=', ''
if ($generator -notin @('Visual Studio 17 2022', 'Visual Studio 18 2026')) {
    throw "Unsupported compiler generator: $generator"
}
"GSW_UI_GENERATOR=$generator" | Out-File $env:GITHUB_ENV -Encoding utf8 -Append
cmake --build $build --config Release
if ($LASTEXITCODE -ne 0) { throw 'Preflight build failed.' }
ctest --test-dir $build -C Release --no-tests=error --output-on-failure
if ($LASTEXITCODE -ne 0) { throw 'Host admission controls failed.' }
