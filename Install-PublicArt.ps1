# Run with Unreal Editor closed. Windows PowerShell 5.1+; no external dependencies.
param([string]$ProjectRoot, [switch]$CheckOnly)
$ErrorActionPreference = 'Stop'
try {
    $repo = (Resolve-Path -LiteralPath $PSScriptRoot).Path
    if (-not $ProjectRoot) {
        $parent = Split-Path -Parent $repo
        while ($parent) {
            $projects = @(Get-ChildItem -LiteralPath $parent -File -Filter '*.uproject')
            if ($projects.Count -eq 1) { $ProjectRoot = $parent; break }
            if ($projects.Count -gt 1) { throw 'Multiple .uproject files found. Specify -ProjectRoot explicitly.' }
            $next = Split-Path -Parent $parent
            if ($next -eq $parent) { break }
            $parent = $next
        }
    }
    if (-not $ProjectRoot) { throw 'Project not found. Place this repository in Project/Plugins/DesertBuildingLab, or specify -ProjectRoot.' }
    $project = (Resolve-Path -LiteralPath $ProjectRoot).Path
    if (@(Get-ChildItem -LiteralPath $project -File -Filter '*.uproject').Count -ne 1) { throw 'ProjectRoot must contain exactly one .uproject file.' }
    $manifest = Get-Content -LiteralPath (Join-Path $repo 'Examples/manifest.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    $prefix = 'Examples/Content/DesertBuildingLabOpenSource/'
    $destRoot = [IO.Path]::GetFullPath((Join-Path $project 'Content/DesertBuildingLabOpenSource'))
    $sourceRoot = [IO.Path]::GetFullPath((Join-Path $repo $prefix))
    $plan = @(); $conflicts = @(); $absent = @(); $seen = @{}
    if (-not $manifest.success -or $manifest.virtual_root -ne '/Game/DesertBuildingLabOpenSource' -or @($manifest.files).Count -lt 1) { throw 'Unexpected or incomplete public art manifest.' }
    foreach ($entry in $manifest.files) {
        if (-not $entry.path.StartsWith($prefix, [StringComparison]::Ordinal)) { throw "Unexpected asset path: $($entry.path)" }
        $relative = $entry.path.Substring($prefix.Length)
        if ($relative -match '(^|/|\\)\.\.?(/|\\|$)' -or $relative -match '[:\\]' -or $relative -notmatch '\.uasset$' -or $seen.ContainsKey($relative)) { throw "Invalid or duplicate asset path: $relative" }
        $seen[$relative] = $true
        $src = [IO.Path]::GetFullPath((Join-Path $sourceRoot $relative))
        $dst = [IO.Path]::GetFullPath((Join-Path $destRoot $relative))
        if (-not $src.StartsWith($sourceRoot.TrimEnd('\','/')+'\',[StringComparison]::OrdinalIgnoreCase) -or -not $dst.StartsWith($destRoot.TrimEnd('\','/')+'\',[StringComparison]::OrdinalIgnoreCase)) { throw 'Asset path escapes expected root.' }
        if (-not (Test-Path -LiteralPath $src -PathType Leaf)) { throw "Source asset missing: $relative. Re-download the complete GitHub repository." }
        if ((Get-Item -LiteralPath $src).Length -ne $entry.bytes -or (Get-FileHash -LiteralPath $src -Algorithm SHA256).Hash -ne $entry.sha256) { throw "Source asset hash mismatch: $relative" }
        if (Test-Path -LiteralPath $dst) {
            if (-not (Test-Path -LiteralPath $dst -PathType Leaf) -or (Get-FileHash -LiteralPath $dst -Algorithm SHA256).Hash -ne $entry.sha256) { $conflicts += $relative }
        } else { $absent += $relative; $plan += [pscustomobject]@{source=$src;destination=$dst;sha256=$entry.sha256;relative=$relative} }
    }
    Write-Host "Project: $project"
    Write-Host "Expected assets: $($manifest.files.Count); missing: $($plan.Count); different existing files: $($conflicts.Count)"
    if ($conflicts.Count) {
        $conflicts | ForEach-Object { Write-Host "DIFFERENT: $_" }
        throw 'Existing assets differ from the public kit. Nothing copied. Preserve your edits; have the project owner review these files before replacing any of them.'
    }
    if ($CheckOnly) {
        if ($absent.Count) { $absent | ForEach-Object { Write-Host "MISSING: $_" }; exit 2 }
        Write-Host "PASS: all $($manifest.files.Count) public assets match the repository."; exit 0
    }
    # Validate every source and existing destination before writing anything; never overwrite.
    foreach ($item in $plan) {
        [void][IO.Directory]::CreateDirectory((Split-Path -Parent $item.destination))
        [IO.File]::Copy($item.source, $item.destination, $false)
        if ((Get-FileHash -LiteralPath $item.destination -Algorithm SHA256).Hash -ne $item.sha256) { throw "Copy verification failed: $($item.relative)" }
    }
    Write-Host "PASS: all $($manifest.files.Count) public assets present and verified. Copied $($plan.Count) missing assets."
    Write-Host 'Start Unreal, wait for shader compilation, and open the building designer. On 0.4.9-ui.1 manually select DA_ExampleHouse_Style in Advanced resources.'
    exit 0
} catch {
    Write-Error -ErrorAction Continue $_.Exception.Message
    exit 1
}
