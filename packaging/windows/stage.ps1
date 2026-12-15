# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
#
# Stage the Qt viewer for the Windows installer (ADR-046): ircam-viewfinder.exe, the Qt libraries, QML modules and
# plugins it needs (windeployqt), the Visual C++ redistributable installer, the manual when built, and the licences.
#   packaging\windows\stage.ps1 -BuildDir build\windows-msvc-release -OutDir dist-qt
# Then: ISCC packaging\windows\openrmh-ircam.iss /DAppVersion=4.0.0-qewave.1
param(
    [string]$BuildDir = "build\windows-msvc-release",
    [string]$OutDir = "dist-qt"
)
$ErrorActionPreference = "Stop"
$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$exe = Get-ChildItem -Path (Join-Path $root $BuildDir) -Recurse -Filter "ircam-viewfinder.exe" | Select-Object -First 1
if (-not $exe) { throw "ircam-viewfinder.exe not found under $BuildDir" }
$out = Join-Path $root $OutDir
if (Test-Path $out) { Remove-Item -Recurse -Force $out }
New-Item -ItemType Directory -Path $out, (Join-Path $out "licenses") | Out-Null
Copy-Item $exe.FullName $out
# Qt (LGPL, dynamic): the libraries, the QML modules the viewer imports (found from its .qml files) and the plugins.
# --compiler-runtime adds vc_redist.x64.exe (the Visual C++ runtime installer) when the MSVC environment is set.
& windeployqt --release --qmldir (Join-Path $root "app\quick\qml") --compiler-runtime --no-translations (Join-Path $out "ircam-viewfinder.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed ($LASTEXITCODE)" }
Copy-Item (Join-Path $root "LICENSE"), (Join-Path $root "NOTICE.md") $out
$manual = Join-Path $root "build\manual\IRCAMSoftwareManual.pdf"
if (Test-Path $manual) { Copy-Item $manual $out }
$lic = Join-Path $out "licenses"
Copy-Item (Join-Path $root "packaging\windows\licenses\*") $lic
Copy-Item (Join-Path $root "third_party\directshow_camera\LICENSE") (Join-Path $lic "directshow_camera-LICENSE.txt")
Copy-Item (Join-Path $root "third_party\stb\LICENSE") (Join-Path $lic "stb-LICENSE.txt")
Copy-Item (Join-Path $root "third_party\nlohmann\LICENSE.MIT") (Join-Path $lic "nlohmann-json-LICENSE.txt")
Write-Host "Staged in $out"
