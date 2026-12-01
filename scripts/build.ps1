# 配置、编译、运行核心测试和播放自检。
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

if (-not (Test-Path "$root\resources\lumina.ico")) {
    & "$PSScriptRoot\gen-icon.ps1"
}

Write-Host "配置 CMake..."
cmake -S $root -B "$root\build" -G "Visual Studio 16 2019" -A x64
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "编译 Release..."
cmake --build "$root\build" --config Release --parallel
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "核心测试..."
& "$root\build\Release\lumina_tests.exe"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "播放自检..."
& "$root\build\Release\Lumina.exe" --self-test
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "完成。程序在 build\Release\Lumina.exe"
