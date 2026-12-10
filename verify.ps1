param(
    [switch]$SkipTests
)

$ErrorActionPreference = 'Stop'
$root = $PSCommandPath | Split-Path -Parent
$solution = Join-Path $root 'NetFx48Installer.sln'
$vswhere = 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'

function Write-Step([string]$message) {
    Write-Host ''
    Write-Host "== $message" -ForegroundColor Cyan
}

function Fail([string]$message) {
    Write-Host "[FAIL] $message" -ForegroundColor Red
    exit 1
}

function Find-MSBuild {
    if (-not (Test-Path $vswhere)) {
        return $null
    }
    $install = & $vswhere -products * -requires Microsoft.Component.MSBuild -latest -property installationPath
    if (-not $install) {
        return $null
    }
    $candidate = Join-Path $install 'MSBuild\Current\Bin\MSBuild.exe'
    if (Test-Path $candidate) {
        return $candidate
    }
    return $null
}

$msbuild = Find-MSBuild
$exe = Join-Path $root 'deploy\NetFx48Installer.exe'
$check = $null

if ($msbuild) {
    Write-Step 'Build with Visual Studio (Release|Win32)'
    & $msbuild $solution /p:Configuration=Release /p:Platform=Win32 /v:m /nologo
    if ($LASTEXITCODE -ne 0) {
        Fail 'msbuild failed'
    }
    $check = Join-Path $root 'build\vs\Win32\Release\netfx48-check.exe'
}
else {
    Write-Step 'Build with mingw (no Visual Studio C++ tools found)'
    try {
        & (Join-Path $root 'tools\build-native.ps1') -Deploy
    }
    catch {
        Fail $_.Exception.Message
    }
    $check = Join-Path $root 'build\native\netfx48-check.exe'
}

if (-not $SkipTests) {
    Write-Step 'Run plan tests'
    if (-not (Test-Path $check)) {
        Fail "missing $check"
    }
    & $check | Out-Null
    if ($LASTEXITCODE -ne 0) {
        & $check
        Fail 'plan tests failed'
    }
}

Write-Step 'Check deploy output'
if (-not (Test-Path $exe)) {
    Fail 'missing deploy\NetFx48Installer.exe'
}
if ((Get-Item $exe).Length -lt 30000) {
    Fail 'deploy\NetFx48Installer.exe looks wrong (too small)'
}

Write-Host ''
Write-Host 'OK' -ForegroundColor Green
