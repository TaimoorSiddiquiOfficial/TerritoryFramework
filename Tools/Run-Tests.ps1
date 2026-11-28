#Runs one automation-test filter headless against a host project, and reports what actually
#happened. Two things this exists to stop:
#
#  * A stale binary. UnrealEditor-Cmd loads the compiled DLL from disk, so a run after a failed
#    build silently re-tests the *previous* code and reports green. The staleness check below
#    refuses to run in that case instead.
#  * A defect that only an allocator that poisons freed memory can see. -Stomp passes
#    -stompmalloc, which turns a read of a destroyed temporary into an access violation.
#    TerritoryFramework.Tales.Tasks.FloorGarrisonObjectives and
#    TerritoryFramework.Guards.Floors.ProgressReadsItsOwnFloorSnapshot both cover dangling
#    reads of ATerritoryVolume::GetGarrisonSnapshot(), which returns its read model by value.
#    Run the same filter both ways: the default allocator is expected to pass, Stomp is
#    expected to catch the hazard. A filter that only ever runs under the default allocator
#    is not evidence about that class of defect.
#
#Usage:
#  Tools/Run-Tests.ps1 -Filter TerritoryFramework.Guards.Floors
#  Tools/Run-Tests.ps1 -Filter TerritoryFramework.Guards.Floors -Stomp
param(
    [Parameter(Mandatory=$true)][string]$Filter,
    [switch]$Stomp,
    [string]$EngineRoot,
    [string]$Project,
    [string]$StartupMap = '/Engine/Maps/Entry',
    [string]$ReportPath,
    [ValidateRange(1, 2147483)][int]$TimeoutSeconds = 1800,
    [ValidatePattern('^[A-Za-z][A-Za-z0-9_]*$')][string[]]$DisabledPlugins = @(),
    [string[]]$RequiredTests = @()
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/Invoke-BoundedProcess.ps1"

$plugin = [IO.Path]::GetFullPath("$PSScriptRoot/..")
$project = if ($Project) { [IO.Path]::GetFullPath($Project) }
    else { [IO.Path]::GetFullPath("$plugin/../../TDA.uproject") }
if (-not (Test-Path -LiteralPath $project)) { throw "Host project not found: $project" }
$projectRoot = Split-Path -Parent $project

if (-not $EngineRoot) {
    $association = (Get-Content -LiteralPath $project -Raw | ConvertFrom-Json).EngineAssociation
    if (-not $association) { throw 'The host project declares no EngineAssociation; pass -EngineRoot.' }
    if ($association.StartsWith('{')) {
        # A GUID association is a custom or source install. UnrealBuildTool resolves it through
        # this per-user key rather than through the launcher's install folder, so a version string
        # would not name the same engine. This host project uses one.
        $EngineRoot = (Get-ItemProperty -Path 'HKCU:/SOFTWARE/Epic Games/Unreal Engine/Builds' `
            -ErrorAction SilentlyContinue).$association
        if (-not $EngineRoot) { throw "No engine is registered for $association; pass -EngineRoot." }
    }
    else { $EngineRoot = "C:/Program Files/Epic Games/UE_$association" }
}
$editor = "$EngineRoot/Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
if (-not (Test-Path -LiteralPath $editor)) { throw "UnrealEditor-Cmd not found: $editor" }

#Refuse to test a binary the current sources were not built into.
#
# Each module is checked against its own sources. A single whole-tree check against the runtime DLL
# reports a stale binary whenever an editor-only file changes, and the editor module is where the
# tests live, so that false positive fires on every test-only edit. Pairing a module with its own
# directory keeps the guarantee that matters - no module is tested older than its code - while
# letting a change that genuinely needs only one module relink only that module.
$modules = @(
    @{ Name = 'TerritoryFramework';       Dir = "$plugin/Source/TerritoryFramework" },
    @{ Name = 'TerritoryFrameworkEditor'; Dir = "$plugin/Source/TerritoryFrameworkEditor" }
)
# Narrative is an installed dependency: UBT can refresh its import library while
# retaining the existing DLL. A source-only patch must never count as a tested fix.
$nativeDescriptor = "$projectRoot/Plugins/NarrativePro/NarrativePro.uplugin"
# The Marketplace installer may keep the plugin in a hashed folder, and the editor prefers the
# project copy over an identical engine copy, so resolve the project plugin before the engine one.
if (-not (Test-Path -LiteralPath $nativeDescriptor) -and (Test-Path -LiteralPath "$projectRoot/Plugins")) {
    $nativeProject = @(Get-ChildItem -LiteralPath "$projectRoot/Plugins" -Filter NarrativePro.uplugin -File -Recurse |
        Sort-Object FullName | Select-Object -First 1)
    if ($nativeProject.Count) { $nativeDescriptor = $nativeProject[0].FullName }
}
if (-not (Test-Path -LiteralPath $nativeDescriptor)) {
    $nativeInstalled = Get-ChildItem -LiteralPath "$EngineRoot/Engine/Plugins" -Filter NarrativePro.uplugin -File -Recurse | Select-Object -First 1
    if ($nativeInstalled) { $nativeDescriptor = $nativeInstalled.FullName }
}
if (Test-Path -LiteralPath $nativeDescriptor) {
    $nativeRoot = Split-Path -Parent $nativeDescriptor
    $modules += @{ Name = 'NarrativeSaveSystem'; Dir = "$nativeRoot/Source/NarrativeSaveSystem"; Dll = "$nativeRoot/Binaries/Win64/UnrealEditor-NarrativeSaveSystem.dll" }
}
foreach ($module in $modules) {
    $moduleDll = if ($module.Dll) { $module.Dll } else { "$plugin/Binaries/Win64/UnrealEditor-$($module.Name).dll" }
    if (-not (Test-Path -LiteralPath $moduleDll)) {
        throw "UnrealEditor-$($module.Name).dll is missing; build before running tests."
    }
    if (-not (Test-Path -LiteralPath $module.Dir)) { continue }
    $newestSource = Get-ChildItem -LiteralPath $module.Dir -Recurse -File |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    $moduleDllItem = Get-Item -LiteralPath $moduleDll
    if ($newestSource.LastWriteTime -gt $moduleDllItem.LastWriteTime) {
        throw ("UnrealEditor-$($module.Name).dll is older than $($newestSource.Name). " +
            "Build before running tests, or this run tests the previous code. " +
            "A host editor holding the DLLs blocks the link; close it first.")
    }
}

$label = if ($Stomp) { 'stomp' } else { 'default' }
$log = "$projectRoot/Saved/Tests/$($Filter -replace '[^A-Za-z0-9_.]','_').$label.log"
New-Item -ItemType Directory -Path (Split-Path -Parent $log) -Force | Out-Null

$arguments = @(
    "`"$project`"",
    "`"$StartupMap`"",
    "-ExecCmds=`"Automation RunTests $Filter; Quit`"",
    '-unattended', '-nopause', '-nosplash', '-nullrhi', '-NoSound',
    '-log', '-stdout', '-FullStdOutLogOutput',
    # The suite asserts player-facing copy, and the project now ships a Portuguese
    # translation, so the run has to start on the native culture. Without this pin a
    # developer who left the editor in pt-PT fails copy assertions that are not broken.
    '-culture=en',
    '-TestExit="Automation Test Queue Empty"'
)
if ($Stomp) { $arguments += '-stompmalloc' }
if ($DisabledPlugins.Count) { $arguments += '-DisablePlugins=' + ($DisabledPlugins -join ',') }

Write-Host "Running $Filter under the $label allocator. Log: $log"
$process = Invoke-BoundedProcess -FilePath $editor -ArgumentList $arguments `
    -StandardOutputPath $log -StandardErrorPath "$log.err" -TimeoutSeconds $TimeoutSeconds
$text = (Get-Content -LiteralPath $log -Raw) + (Get-Content -LiteralPath "$log.err" -Raw)
$result = Get-TerritoryAutomationResult -Text $text -ExitCode $process.ExitCode -TimedOut $process.TimedOut
$completed = @([regex]::Matches($text, 'Test Completed\. Result=\{Success(?:WithWarnings)?\}[^\r\n]*Path=\{([^}]+)\}') | ForEach-Object { $_.Groups[1].Value })
$missing = @($RequiredTests | Where-Object { $_ -notin $completed })
$result | Add-Member required_tests @($RequiredTests)
$result | Add-Member missing_required_tests @($missing)
if ($missing.Count) {
    $result.passed = $false
    Write-Host ('FAILED - required regressions were not completed successfully: ' + ($missing -join ', '))
}
$success = $result.success
$warned = $result.success_with_warnings
$failed = $result.failures
$crash = $result.crash
if ($ReportPath) {
    $result | Add-Member filter $Filter
    $result | Add-Member log $log
    $result | Add-Member project $project
    $result | Add-Member disabled_plugins @($DisabledPlugins)
    $result | Add-Member finished_utc ([DateTime]::UtcNow.ToString('o'))
    $reportFile = [IO.Path]::GetFullPath($ReportPath)
    New-Item -ItemType Directory -Path (Split-Path -Parent $reportFile) -Force | Out-Null
    $result | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $reportFile -Encoding utf8
}
if ($process.TimedOut) {
    Write-Host "FAILED - automation exceeded $TimeoutSeconds seconds; stopped child process $($process.ProcessId). See $log"
    exit 1
}

Write-Host ("exit=$($process.ExitCode)  success=$success  successWithWarnings=$warned  " +
    "fail=$failed  crash=$crash")
if ($crash) {
    $frames = [regex]::Matches($text, 'TerritoryFramework[^\r\n]*\.cpp:\d+')
    if ($frames.Count) { Write-Host "First frames: $($frames[0].Value)" }
}
#A run that never reached the queue is not a pass, however clean the counts look.
if (-not $result.passed) {
    Write-Host "FAILED - see $log"
    exit 1
}
Write-Host 'PASSED'
