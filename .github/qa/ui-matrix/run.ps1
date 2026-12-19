# SPDX-License-Identifier: GPL-3.0-or-later
# A supplemental test executable, never the packaged app or an installer.
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
if ($env:GITHUB_ACTIONS -cne 'true' -or $env:RUNNER_ENVIRONMENT -cne 'github-hosted' -or
    $env:RUNNER_OS -cne 'Windows' -or $env:GSW_MATRIX_SOURCE -cnotmatch '^[0-9a-f]{40}$') {
  throw 'Only run on disposable hosted Windows workers'
}
$root = Join-Path $env:RUNNER_TEMP 'gsw-matrix'
$build = Join-Path $PWD 'native/build-ui-matrix'
$exe = Join-Path $build 'Release/GSW UI Matrix.exe'
$env:PATH = "$env:QT_ROOT_DIR/bin;" + $env:PATH
$env:QT_QPA_PLATFORM = 'windows'
$env:QT_PLUGIN_PATH = "$env:QT_ROOT_DIR/plugins"
$env:QT_OPENGL = 'software'
$env:QT_SCALE_FACTOR_ROUNDING_POLICY = 'PassThrough'
$env:GSW_UNTITLED_ROOT = Join-Path $env:RUNNER_TEMP 'gsw-matrix-projects'
$env:TEMP = Join-Path $env:RUNNER_TEMP 'gsw-matrix-scratch'
$env:TMP = $env:TEMP
New-Item -ItemType Directory -Path $env:TEMP -ErrorAction Stop | Out-Null
$problem = [Collections.Generic.List[string]]::new()
$results = [Collections.Generic.List[object]]::new()
$locales = 'zh_CN','en_US','ja_JP'
$themes = 'light','dark'
function Check-Slice([string]$case,[string]$locale,[string]$theme,[string]$factor) {
  $id = "$case-$locale-$theme-$factor"
  $env:QT_SCALE_FACTOR = $factor
  $env:GSW_MATRIX_OUT = Join-Path $root $id
  $status = 'FAIL'
  $process = $null
  $details = ''
  try {
    if (Test-Path -LiteralPath $env:GSW_MATRIX_OUT) { throw 'Existing evidence folder refused' }
    $start = [Diagnostics.ProcessStartInfo]::new()
    $start.FileName = $exe
    $start.UseShellExecute = $false
    $start.CreateNoWindow = $true
    $start.RedirectStandardOutput = $true
    $start.RedirectStandardError = $true
    foreach($arg in @('--smoke-test-ui-matrix',$case,$locale,$theme)){ $start.ArgumentList.Add($arg) }
    $process = [Diagnostics.Process]::Start($start)
    $stdout = $process.StandardOutput.ReadToEndAsync()
    $stderr = $process.StandardError.ReadToEndAsync()
    if (!$process.WaitForExit(85000)) { $process.Kill($true); $process.WaitForExit(); throw 'Slice exceeded 85 seconds' }
    if (!$stdout.Wait(5000) -or !$stderr.Wait(5000)) { throw 'Process log incomplete' }
    [IO.File]::WriteAllText("$root/$id.log",$stdout.Result + $stderr.Result)
    $record = Get-Content -LiteralPath "$env:GSW_MATRIX_OUT/result.json" -Raw -Encoding utf8 | ConvertFrom-Json
    if ($record.source -cne $env:GSW_MATRIX_SOURCE -or $record.driver -cne $env:GITHUB_SHA -or
        !$record.passed -or !$record.checks.Count -or $record.errors.Count -or
        @($record.checks | Where-Object { $_.pass -ne $true }).Count -or $process.ExitCode -ne 0) {
      throw ("Failed checks: " + ($record.errors -join ', ') + " exit=" + $process.ExitCode)
    }
    $required = switch ($case) {
      'shell'      { 'shell','menu-1','menu-6','tree-dataset','tree-scene','tree-tasks','tree-reconstruction',
                     'task-context','projectDock-floating','taskDock-floating','inspectorDock-floating',
                     'about','exit-cancel','updates' }
      'training'   { '3dgs-curves','2dgs-curves','3dgs-docked','2dgs-docked','log',
                     'initialization','geometry-iso','geometry-xz' }
      'gestures'   { 'loaded','observation','tree-model','rectangle','lasso','brush',
                     'gizmo-0','gizmo-1','gizmo-2','gizmo-3' }
      'history'    { 'snapshots','backups','restore-selection','restore-progress','restore-result' }
      'recovery-layout' { 'settled-zh_CN','settled-en_US','settled-ja_JP' }
      'narrow'     { 'narrow-loaded','lock-target','lock-return','visible-target','visible-return','overflow-target','overflow-return' }
      'recovery'   { 'recovery','cancel-batch','confirm-batch','remove-progress' }
      'exchange'   { 'export-progress','import-progress' }
      'launcher'   { 'launcher-error' }
      'resume-3dgs'{ 'trust','guard-edited','guard-restored' }
      'resume-2dgs'{ 'trust','guard-edited','guard-restored' }
      default { throw 'Unrecognized case' }
    }
    $files = @($record.images | ForEach-Object { $_.image })
    foreach ($name in $required) { if ($files -cnotcontains "$name.png") { throw "Missing $name.png" } }
    foreach ($image in $record.images) {
      if ($image.image -cnotmatch '^[a-zA-Z0-9_-]+\.png$' -or
          ($case -eq 'recovery-layout' -and $image.image -cne "settled-$($image.locale).png") -or
          ($case -ne 'recovery-layout' -and $image.locale -cne $locale) -or
          ($case -notin 'launcher','recovery-layout' -and ($image.theme -cne $theme -or [double]$image.dpr -ne [double]$factor)) -or
          (Get-FileHash -LiteralPath (Join-Path $env:GSW_MATRIX_OUT $image.image)).Hash.ToLowerInvariant() -cne $image.sha256) {
        throw 'Image binding mismatch'
      }
    }
    $status = 'PASS'
  } catch {
    $details = $_.Exception.Message
    $problem.Add($id)
  } finally {
    if ($process) { $process.Dispose() }
    $results.Add([ordered]@{id=$id;status=$status;detail=$details})
    Write-Host "$id $status $details"
    $results | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath "$root/results.json" -Encoding utf8
  }
}
$targeted = $env:GSW_MATRIX_SCOPE -ceq 'followup'
if ($env:GSW_MATRIX_SCOPE -cnotin 'all','followup') { throw 'Unknown UI matrix scope' }
$cases = if ($targeted) { 'history','narrow' } else {
  'shell','training','resume-3dgs','resume-2dgs','history','recovery','exchange','narrow'
}
foreach ($locale in $locales) {
  foreach ($theme in $themes) {
    foreach ($case in $cases) {
      Check-Slice $case $locale $theme '1'
    }
  }
  Check-Slice 'launcher' $locale 'light' '1'
}
Check-Slice 'recovery-layout' 'zh_CN' 'light' '1'
if (!$targeted) {
  foreach ($factor in '1','1.25','1.5','1.75','2') {
    foreach ($theme in $themes) { Check-Slice 'gestures' 'zh_CN' $theme $factor }
  }
}
$expected = if ($targeted) { 16 } else { 62 }
if ($results.Count -ne $expected -or $problem.Count) { throw "UI witnesses incomplete: $($problem -join ', ')" }
