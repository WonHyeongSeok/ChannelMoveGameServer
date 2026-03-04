# fix_absl_links.ps1
# Scans vcpkg for all absl_*.lib files and patches both vcxproj files
# Run from the GameServer solution root folder (where GameServer.sln lives)

$vcpkgBase = "C:\vcpkg\installed\x64-windows"
$debugLibDir  = Join-Path $vcpkgBase "debug\lib"
$releaseLibDir = Join-Path $vcpkgBase "lib"

$debugLibs   = (Get-ChildItem "$debugLibDir\absl_*.lib"   -ErrorAction SilentlyContinue).Name -join ";"
$releaseLibs = (Get-ChildItem "$releaseLibDir\absl_*.lib" -ErrorAction SilentlyContinue).Name -join ";"

if (-not $debugLibs) {
    Write-Host "[ERROR] No absl_*.lib files found in: $debugLibDir"
    Write-Host "        Make sure protobuf is installed via vcpkg:"
    Write-Host "        C:\vcpkg\vcpkg.exe install protobuf:x64-windows"
    Read-Host  "Press Enter to exit"
    exit 1
}

$debugCount   = ($debugLibs   -split ";").Count
$releaseCount = ($releaseLibs -split ";").Count
Write-Host "[OK] Found $debugCount  absl debug libs"
Write-Host "[OK] Found $releaseCount absl release libs"
Write-Host ""

$root     = $PSScriptRoot
$projects = @(
    (Join-Path $root "GameServer\GameServer.vcxproj"),
    (Join-Path $root "DunmmyClient\DunmmyClient.vcxproj")
)

foreach ($proj in $projects) {
    if (-not (Test-Path $proj)) {
        Write-Host "[SKIP] File not found: $proj"
        continue
    }

    $xml = [xml](Get-Content $proj -Encoding UTF8)
    $changed = $false

    foreach ($group in $xml.Project.ItemDefinitionGroup) {
        $link = $group.Link
        if (-not $link) { continue }
        $deps = $link.AdditionalDependencies
        if (-not $deps) { continue }

        # Skip if absl libs are already present
        if ($deps -match "absl_") {
            Write-Host "[SKIP] Already patched: $(Split-Path $proj -Leaf) | $($group.Condition)"
            continue
        }

        $isDebug = $group.Condition -match "Debug"
        $extra   = if ($isDebug) { $debugLibs } else { $releaseLibs }

        $link.AdditionalDependencies = "$extra;$deps"
        Write-Host "[PATCHED] $(Split-Path $proj -Leaf) | $($group.Condition)"
        $changed = $true
    }

    if ($changed) {
        $xml.Save($proj)
        Write-Host "[SAVED]  $proj"
    }
    Write-Host ""
}

Write-Host "============================================"
Write-Host " Done! Now do the following in Visual Studio:"
Write-Host "   1. Right-click GameServer project -> Reload Project"
Write-Host "   2. Right-click DunmmyClient project -> Reload Project"
Write-Host "   3. Build -> Rebuild Solution"
Write-Host "============================================"
Read-Host "Press Enter to exit"
