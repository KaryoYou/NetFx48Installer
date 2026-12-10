param(
    [string]$Gcc,
    [switch]$Preview,
    [switch]$Deploy
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$sourceDir = Join-Path $root 'native'
$outputDir = Join-Path $root 'build\native'
$toolchainRoot = Join-Path $env:LOCALAPPDATA 'NetFx48Installer\mingw32'

function Test-Gcc([string]$path) {
    if (-not $path -or -not (Test-Path $path)) {
        return $false
    }
    $machine = & $path -dumpmachine 2>$null
    return ($machine -match '^i686')
}

if (-not $Gcc) {
    $candidates = @()
    $onPath = Get-Command 'gcc.exe' -ErrorAction SilentlyContinue
    if ($onPath) {
        $candidates += $onPath.Source
    }
    $candidates += (Join-Path $toolchainRoot 'bin\gcc.exe')
    $candidates += (Join-Path $toolchainRoot 'mingw32\bin\gcc.exe')

    foreach ($candidate in $candidates) {
        if (Test-Gcc $candidate) {
            $Gcc = $candidate
            break
        }
    }
}

if (-not $Gcc) {
    throw ("32-bit gcc not found. Put i686 mingw-w64 at $toolchainRoot\bin\gcc.exe " +
        "or pass -Gcc.")
}

$windres = Join-Path (Split-Path -Parent $Gcc) 'windres.exe'
if (-not (Test-Path $windres)) {
    throw "windres.exe not found next to $Gcc"
}

New-Item -ItemType Directory -Force -Path $outputDir | Out-Null

$commonFlags = @(
    '-O2', '-s', '-finput-charset=UTF-8',
    '-D_WIN32_WINNT=0x0601', '-DWINVER=0x0601',
    '-Wl,--major-subsystem-version,6', '-Wl,--minor-subsystem-version,1',
    ("-specs=" + (Join-Path $sourceDir 'mingw-no-manifest.specs'))
)

$guiSources = @(
    (Join-Path $sourceDir 'main.c'),
    (Join-Path $sourceDir 'ui.c'),
    (Join-Path $sourceDir 'domain.c'),
    (Join-Path $sourceDir 'probe.c'),
    (Join-Path $sourceDir 'install.c'),
    (Join-Path $sourceDir 'download.c'),
    (Join-Path $sourceDir 'support.c'),
    (Join-Path $sourceDir 'check.c')
)

$libs = @('-lkernel32', '-luser32', '-lgdi32', '-lcomctl32', '-lshell32', '-lshlwapi',
    '-lwinhttp', '-ladvapi32', '-lole32', '-luuid')

$resource = Join-Path $outputDir 'app.res.o'
& $windres -i (Join-Path $sourceDir 'app.rc') -o $resource --include-dir $sourceDir
if ($LASTEXITCODE -ne 0) {
    throw "windres failed, exit code $LASTEXITCODE"
}

$guiExe = Join-Path $outputDir 'NetFx48Installer.exe'
& $Gcc @commonFlags -mwindows -static -static-libgcc -o $guiExe @guiSources $resource @libs
if ($LASTEXITCODE -ne 0) {
    throw "native gui build failed, exit code $LASTEXITCODE"
}

$checkSources = @(
    (Join-Path $sourceDir 'check_main.c'),
    (Join-Path $sourceDir 'check.c'),
    (Join-Path $sourceDir 'domain.c'),
    (Join-Path $sourceDir 'probe.c'),
    (Join-Path $sourceDir 'download.c')
)

$checkExe = Join-Path $outputDir 'netfx48-check.exe'
& $Gcc @commonFlags -mconsole -static -static-libgcc -o $checkExe @checkSources @libs
if ($LASTEXITCODE -ne 0) {
    throw "native check build failed, exit code $LASTEXITCODE"
}

$outputs = @($guiExe, $checkExe)

if ($Preview) {
    $previewResource = Join-Path $outputDir 'app.preview.res.o'
    & $windres -i (Join-Path $sourceDir 'app.preview.rc') -o $previewResource --include-dir $sourceDir
    if ($LASTEXITCODE -ne 0) {
        throw "windres (preview) failed, exit code $LASTEXITCODE"
    }

    $previewExe = Join-Path $outputDir 'NetFx48Installer.preview.exe'
    & $Gcc @commonFlags -mwindows -static -static-libgcc -o $previewExe @guiSources $previewResource @libs
    if ($LASTEXITCODE -ne 0) {
        throw "native preview build failed, exit code $LASTEXITCODE"
    }
    $outputs += $previewExe
}

foreach ($file in $outputs) {
    $info = Get-Item $file
    Write-Output ("Built {0} ({1:N0} bytes)" -f $info.FullName, $info.Length)
}

if ($Deploy) {
    $deployDir = Join-Path $root 'deploy'
    New-Item -ItemType Directory -Force -Path $deployDir | Out-Null

    $target = Join-Path $deployDir 'NetFx48Installer.exe'
    Copy-Item -LiteralPath $guiExe -Destination $target -Force

    # 清理旧版部署残留（C# 双界面与启动器时期）
    foreach ($stale in @(
        'NetFx48Installer.Net20.exe',
        'NetFx48Installer.Net4.exe',
        'NetFx48Installer.Domain.dll',
        'NetFx48Installer.Application.dll',
        'NetFx48Installer.Infrastructure.dll'
    )) {
        Remove-Item -LiteralPath (Join-Path $deployDir $stale) -Force -ErrorAction SilentlyContinue
    }

    Write-Output ("Deployed {0} ({1:N0} bytes)" -f $target, (Get-Item $target).Length)
}
