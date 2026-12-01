# 编译并整理出可拷贝的 dist\Lumina 目录。
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
& "$PSScriptRoot\build.ps1"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$dist = Join-Path $root "dist\Lumina"
if (Test-Path $dist) { Remove-Item $dist -Recurse -Force }
New-Item -ItemType Directory -Path $dist | Out-Null
New-Item -ItemType Directory -Path (Join-Path $dist "docs") | Out-Null
New-Item -ItemType Directory -Path (Join-Path $dist "samples") | Out-Null

Copy-Item "$root\build\Release\Lumina.exe" $dist
Copy-Item "$root\README.md" $dist
Copy-Item "$root\LICENSE" $dist
Copy-Item "$root\CHANGELOG.md" $dist
Copy-Item "$root\docs\*" (Join-Path $dist "docs") -Recurse
if (Test-Path "$root\samples") {
    Copy-Item "$root\samples\*" (Join-Path $dist "samples") -Recurse -ErrorAction SilentlyContinue
}

$zip = Join-Path $root "dist\Lumina-1.0.0-win64.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path $dist -DestinationPath $zip
Write-Host "已打包 $zip"
