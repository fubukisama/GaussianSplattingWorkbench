#Requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$EvidenceRoot,
    [Parameter(Mandatory)][string]$Python,
    [switch]$AfterBuild
)

$ErrorActionPreference='Stop'
if ($env:GITHUB_ACTIONS -ne 'true' -or -not $IsWindows) { throw 'Remote Windows admission only.' }
$probe=Join-Path $env:RUNNER_TEMP 'ui-host-check/Release/HostProbe.exe'
$proof=Join-Path $EvidenceRoot 'host-preflight.json'
if (Test-Path -LiteralPath $proof) { throw 'Refusing to replace a clock observation.' }
$raw=& $probe
$code=$LASTEXITCODE
$trace=$raw | ConvertFrom-Json
$count=($trace.windows | Measure-Object -Property refreshes -Sum).Sum
$qualified=($code -eq 0 -and $trace.reason -ceq '' -and $trace.windows.Count -eq 8 -and
    $trace.clock -ceq 'dxgi-marker-vblank/1' -and $trace.qpcHz -gt 0 -and
    $trace.completions.Count -eq (1 + $count))
[ordered]@{schema='gsw.ui_performance_host/2';sourceCommit=$env:GITHUB_SHA;runId=$env:GITHUB_RUN_ID;
    windowsBuild=$env:GSW_UI_WINDOWS_BUILD;generator=$env:GSW_UI_GENERATOR;
    job=$env:GITHUB_JOB;attempt=$env:GITHUB_RUN_ATTEMPT;runner=$env:RUNNER_NAME;logicalProcessors=[Environment]::ProcessorCount;
    probeSha256=(Get-FileHash -LiteralPath $probe).Hash.ToLowerInvariant();exitCode=$code;
    qualified=$qualified;trace=$trace} | ConvertTo-Json -Depth 6 |
    Set-Content -LiteralPath $proof -Encoding utf8
Write-Host "Presentation clock: $($trace.clock); windows=$($trace.windows.Count); stamps=$($trace.completions.Count)"
if ($code -eq 3) { throw "INCONCLUSIVE host: $($trace.reason). No paired samples taken." }
if (-not $qualified) { throw 'Preflight did not produce a valid decision.' }
$receipts=@($proof)
if ($AfterBuild) { $receipts+=Join-Path $EvidenceRoot 'before-build/host-preflight.json' }
& $Python -I -B "$PSScriptRoot/check_admission.py" @receipts
if ($LASTEXITCODE -ne 0) { throw 'Clock receipt verification failed. No paired samples taken.' }
