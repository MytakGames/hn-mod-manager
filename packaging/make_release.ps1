# Builds the release exe, runs the core tests and makes dist\HNModManager-<version>.zip
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release | Out-Null
cmake --build build
cmake --build build --target hn_tests
& .\build\hn_tests.exe
if ($LASTEXITCODE -ne 0) { throw "core tests failed" }
$version = (Select-String -Path CMakeLists.txt -Pattern 'project\(HNModManager VERSION ([0-9.]+)').Matches[0].Groups[1].Value
# staged under build\ (a copy of the app may be running from an older dist folder)
$out = Join-Path $root "build\release-stage"
if (Test-Path $out) { Remove-Item -Recurse -Force $out }
New-Item -ItemType Directory -Force $out | Out-Null
Copy-Item build\HNModManager.exe, packaging\README.txt, packaging\THIRD_PARTY_NOTICES.txt $out
New-Item -ItemType Directory -Force (Join-Path $root "dist") | Out-Null
$zip = Join-Path $root "dist\HNModManager-$version.zip"
if (Test-Path $zip) { Remove-Item -Force $zip }
Compress-Archive -Path "$out\*" -DestinationPath $zip
Get-FileHash $zip -Algorithm SHA256 | ForEach-Object { "$($_.Hash)  $(Split-Path -Leaf $zip)" } | Set-Content "$zip.sha256" -Encoding ascii
"Ready: $zip"
