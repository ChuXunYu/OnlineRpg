# OnlineRpg Windows 构建与测试脚本 (PowerShell)
# 支持 Visual Studio (MSVC)、MinGW 和 Ninja

param(
    [ValidateSet("Release", "Debug")]
    [string]$Config = "Release",
    [switch]$Clean
)

$ErrorActionPreference = "Stop"

Write-Host "================================================" -ForegroundColor Cyan
Write-Host "  OnlineRpg v2.1 Build ($Config)" -ForegroundColor Cyan
Write-Host "================================================" -ForegroundColor Cyan

if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    Write-Host "ERROR: CMake not found. Please install CMake and add it to PATH." -ForegroundColor Red
    exit 1
}

if ($Clean -and (Test-Path "build")) {
    Write-Host "[0/3] Cleaning build directory..." -ForegroundColor Yellow
    Remove-Item -Recurse -Force "build"
}

Write-Host "[1/3] Configuring CMake..." -ForegroundColor Yellow
cmake -B build -DCMAKE_BUILD_TYPE=$Config
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "[2/3] Building server, client, unit_tests..." -ForegroundColor Yellow
cmake --build build --config $Config --parallel
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "[3/3] Running unit tests..." -ForegroundColor Yellow
ctest --test-dir build -C $Config --output-on-failure
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# 定位输出目录（MSVC 多配置在 build\bin\$Config，MinGW/Ninja 在 build\bin）
$binDir = if (Test-Path "build\bin\$Config\server.exe") {
    "build\bin\$Config"
} else {
    "build\bin"
}

Write-Host ""
Write-Host "================================================" -ForegroundColor Green
Write-Host "  Build & Unit Tests Passed!" -ForegroundColor Green
Write-Host "================================================" -ForegroundColor Green
Write-Host "Start server : .\$binDir\server.exe 8888 data/game.db 8080" -ForegroundColor White
Write-Host "Open Web UI  : http://127.0.0.1:8080" -ForegroundColor White
Write-Host "Start client : .\$binDir\client.exe 127.0.0.1 8888" -ForegroundColor White
