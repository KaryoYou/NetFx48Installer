<#
.SYNOPSIS
    Build, tag and publish a GitHub release in one command.

.DESCRIPTION
    Runs verify.ps1, creates an annotated tag, creates the GitHub release with
    the installer attached, then downloads the asset back and compares hashes.
    Credentials come from GITHUB_TOKEN / GH_TOKEN or the stored git credential.

.PARAMETER Version
    Release tag, for example v1.0.1.

.PARAMETER Title
    Release title. Defaults to "<version> - NetFx48Installer".

.PARAMETER NotesFile
    Markdown file used as the release body. Defaults to
    tools\release-notes-template.md.

.PARAMETER Asset
    File to attach. Defaults to deploy\NetFx48Installer.exe.

.PARAMETER Draft
    Create the release as a draft instead of publishing it immediately.

.PARAMETER Prerelease
    Mark the release as a pre-release.

.PARAMETER SkipBuild
    Use the existing asset without running verify.ps1.

.PARAMETER DryRun
    Print the plan without tagging or publishing anything.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File tools\publish-release.ps1 -Version v1.0.1

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File tools\publish-release.ps1 -Version v1.1.0 -Draft -NotesFile notes\v1.1.0.md
#>
param(
    [Parameter(Mandatory = $true)][string]$Version,
    [string]$Title,
    [string]$NotesFile,
    [string]$Asset = 'deploy\NetFx48Installer.exe',
    [switch]$Draft,
    [switch]$Prerelease,
    [switch]$SkipBuild,
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$root = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $root

function Write-Step([string]$text) {
    Write-Host ''
    Write-Host "== $text" -ForegroundColor Cyan
}

function Fail([string]$text) {
    Write-Host "[error] $text" -ForegroundColor Red
    exit 1
}

function Warn([string]$text) {
    Write-Host "[warn] $text" -ForegroundColor Yellow
}

function Get-StoredGitHubToken {
    # Windows PowerShell 5.1 mangles piped input for git credential fill,
    # so feed the request through a temp file and let cmd redirect stdin.
    $inputFile = Join-Path $env:TEMP ("netfx-cred-" + [guid]::NewGuid().ToString('N') + ".txt")
    try {
        [IO.File]::WriteAllText($inputFile, "protocol=https`nhost=github.com`n`n", [Text.Encoding]::ASCII)
        $output = & cmd /c "git credential fill < `"$inputFile`""
        foreach ($line in $output) {
            if ($line -match '^password=(.+)$') {
                return $Matches[1].Trim()
            }
        }
    }
    finally {
        Remove-Item -LiteralPath $inputFile -Force -ErrorAction SilentlyContinue
    }
    return $null
}

if ($Version -notmatch '^v\d+\.\d+\.\d+$') {
    Fail 'Version must look like v1.2.3'
}
if (-not $Title) {
    $Title = "$Version - NetFx48Installer"
}

# ---------------------------------------------------------------- git state

Write-Step 'Check git state'

$branch = (& git rev-parse --abbrev-ref HEAD).Trim()
if ($LASTEXITCODE -ne 0 -or -not $branch) {
    Fail 'not inside a git working tree'
}

$dirty = & git status --porcelain
if ($dirty) {
    if ($DryRun) { Warn 'working tree has uncommitted changes (ignored in dry run)' }
    else { Fail 'working tree has uncommitted changes; commit them first' }
}

& git fetch --quiet origin $branch
if ($LASTEXITCODE -ne 0) {
    if ($DryRun) { Warn "cannot fetch origin/$branch (ignored in dry run)" }
    else { Fail "cannot fetch origin/$branch; check the network and remote" }
}

$localCommit = (& git rev-parse HEAD).Trim()
$remoteCommit = & git rev-parse --verify --quiet "origin/$branch"
if (-not $remoteCommit) {
    if ($DryRun) { Warn "branch $branch has no upstream yet" }
    else { Fail "branch $branch is not pushed; run git push first" }
}
elseif ($remoteCommit.Trim() -ne $localCommit) {
    if ($DryRun) { Warn "local $branch differs from origin/$branch" }
    else { Fail "local $branch differs from origin/$branch; push or pull first" }
}

$tagExists = & git tag --list $Version
if ($tagExists) {
    $tagCommit = (& git rev-parse "$Version^{commit}").Trim()
    if ($tagCommit -ne $localCommit) {
        Fail "tag $Version already exists on another commit ($tagCommit)"
    }
    Warn "tag $Version already exists on HEAD; reusing it"
    & git push origin $Version
    if ($LASTEXITCODE -ne 0) {
        Fail "cannot push existing tag $Version; the remote tag may point to another commit"
    }
}

$remoteUrl = (& git remote get-url origin).Trim()
$remoteUrl = $remoteUrl -replace '\.git$', ''
if ($remoteUrl -notmatch 'github\.com[:/]([^/]+)/([^/]+)$') {
    Fail "cannot parse the GitHub owner and repo from $remoteUrl"
}
$owner = $Matches[1]
$repo = $Matches[2]
$slug = "$owner/$repo"

# ---------------------------------------------------------------- build

if (-not $SkipBuild) {
    Write-Step 'Build and test'
    & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root 'verify.ps1')
    if ($LASTEXITCODE -ne 0) {
        Fail 'verify.ps1 failed; release aborted'
    }
}
else {
    Warn 'build skipped; make sure the asset matches the current commit'
}

if (-not (Test-Path -LiteralPath $Asset)) {
    Fail "asset not found: $Asset"
}
$assetItem = Get-Item -LiteralPath $Asset
$assetName = $assetItem.Name
$assetPath = $assetItem.FullName
$assetSize = $assetItem.Length
$assetHash = (Get-FileHash -LiteralPath $assetPath -Algorithm SHA256).Hash

# ---------------------------------------------------------------- notes

$templatePath = Join-Path $PSScriptRoot 'release-notes-template.md'
if (-not (Test-Path -LiteralPath $templatePath)) {
    Fail "notes template not found: $templatePath"
}

$marker = '<!-- CHECKSUMS -->'
$template = Get-Content -Raw -Encoding UTF8 -LiteralPath $templatePath
$markerIndex = $template.IndexOf($marker)
if ($markerIndex -lt 0) {
    Fail "notes template is missing the $marker marker"
}
$defaultBody = $template.Substring(0, $markerIndex)
$checksumBlock = $template.Substring($markerIndex + $marker.Length)

$previousTag = & git describe --tags --abbrev=0 HEAD
if ($LASTEXITCODE -ne 0) { $previousTag = $null }
$compareUrl = ''
if ($previousTag -and $previousTag.Trim() -ne $Version) {
    $compareUrl = "https://github.com/$slug/compare/$($previousTag.Trim())...$Version"
}

if ($NotesFile) {
    if (-not (Test-Path -LiteralPath $NotesFile)) {
        Fail "notes file not found: $NotesFile"
    }
    $body = Get-Content -Raw -Encoding UTF8 -LiteralPath $NotesFile
}
else {
    $body = $defaultBody
}

function Format-Notes([string]$text) {
    $result = $text.Replace('{{VERSION}}', $Version)
    if ($compareUrl) {
        $result = $result.Replace('{{COMPARE}}', $compareUrl)
    }
    else {
        $result = [regex]::Replace($result, '(?m)^.*\{\{COMPARE\}\}.*(\r?\n)?', '')
    }
    $result = $result.Replace('{{SIZE}}', "$assetSize")
    $result = $result.Replace('{{SHA256}}', $assetHash)
    return $result
}

$body = (Format-Notes $body).Trim()
$checksums = (Format-Notes $checksumBlock).Trim()
if (-not $body) {
    Fail 'release notes are empty'
}
$notes = $body + "`n`n" + $checksums + "`n"

# ---------------------------------------------------------------- dry run

if ($DryRun) {
    Write-Step 'Dry run'
    Write-Host "repo:    $slug"
    Write-Host "branch:  $branch @ $($localCommit.Substring(0, 7))"
    Write-Host "tag:     $Version"
    Write-Host "title:   $Title"
    Write-Host "asset:   $assetPath"
    Write-Host "size:    $assetSize bytes"
    Write-Host "sha256:  $assetHash"
    Write-Host "draft:   $($Draft.IsPresent)   prerelease: $($Prerelease.IsPresent)"
    Write-Host ''
    Write-Host 'release notes:'
    Write-Host $notes
    Write-Host ''
    Write-Host 'dry run only; nothing was tagged or published'
    exit 0
}

# ---------------------------------------------------------------- credentials

Write-Step 'Check GitHub access'

$token = $env:GITHUB_TOKEN
if (-not $token) { $token = $env:GH_TOKEN }
if (-not $token) {
    $token = Get-StoredGitHubToken
}
if (-not $token) {
    Fail 'no GitHub token; set GITHUB_TOKEN or sign in with git push once'
}

$headers = @{
    Authorization          = "token $token"
    'User-Agent'           = 'NetFx48Installer-release'
    Accept                 = 'application/vnd.github+json'
    'X-GitHub-Api-Version' = '2022-11-28'
}

$existingRelease = $null
try {
    $existingRelease = Invoke-RestMethod -Uri "https://api.github.com/repos/$slug/releases/tags/$Version" -Headers $headers -Method Get
}
catch {
    $status = $null
    if ($_.Exception.Response) { $status = $_.Exception.Response.StatusCode.value__ }
    if ($status -ne 404) {
        Fail "cannot query existing releases (HTTP $status)"
    }
}
if ($existingRelease) {
    Fail "release $Version already exists: $($existingRelease.html_url)"
}
Write-Host "token accepted for $slug" -ForegroundColor Green

# ---------------------------------------------------------------- tag

if (-not $tagExists) {
    Write-Step "Tag $Version"
    & git tag -a $Version -m "Release $Version"
    if ($LASTEXITCODE -ne 0) { Fail "cannot create tag $Version" }
    & git push origin $Version
    if ($LASTEXITCODE -ne 0) { Fail "cannot push tag $Version" }
}

# ---------------------------------------------------------------- release

Write-Step "Create release $Version"
$payload = @{
    tag_name         = $Version
    name             = $Title
    body             = $notes
    draft            = $Draft.IsPresent
    prerelease       = $Prerelease.IsPresent
} | ConvertTo-Json -Depth 3
$payloadBytes = [Text.Encoding]::UTF8.GetBytes($payload)
try {
    $release = Invoke-RestMethod -Uri "https://api.github.com/repos/$slug/releases" -Headers $headers -Method Post -ContentType 'application/json; charset=utf-8' -Body $payloadBytes
}
catch {
    Fail "cannot create the release; check token permissions: $($_.Exception.Message)"
}
Write-Host "release id $($release.id)"

Write-Step "Upload $assetName"
$uploadUrl = "https://uploads.github.com/repos/$slug/releases/$($release.id)/assets?name=" + [Uri]::EscapeDataString($assetName)
try {
    $uploaded = Invoke-RestMethod -Uri $uploadUrl -Headers $headers -Method Post -ContentType 'application/octet-stream' -InFile $assetPath
}
catch {
    Fail "cannot upload $assetName; release is at $($release.html_url) and can be finished manually: $($_.Exception.Message)"
}
if ($uploaded.state -ne 'uploaded') {
    Fail "asset upload ended in state '$($uploaded.state)'; open $($release.html_url) to finish it manually"
}
Write-Host "asset size $($uploaded.size) bytes"

# ---------------------------------------------------------------- verify

Write-Step 'Verify downloaded asset'
$tempFile = Join-Path $env:TEMP ("netfx-release-check-" + [guid]::NewGuid().ToString('N') + ".exe")
$downloadHeaders = @{
    Authorization = "token $token"
    'User-Agent'  = 'NetFx48Installer-release'
    Accept        = 'application/octet-stream'
}
try {
    Invoke-WebRequest -Uri "https://api.github.com/repos/$slug/releases/assets/$($uploaded.id)" -Headers $downloadHeaders -OutFile $tempFile -UseBasicParsing
}
catch {
    Remove-Item -LiteralPath $tempFile -Force -ErrorAction SilentlyContinue
    Fail "cannot download the uploaded asset; open $($release.html_url) to check it"
}
$downloadHash = (Get-FileHash -LiteralPath $tempFile -Algorithm SHA256).Hash
Remove-Item -LiteralPath $tempFile -Force
if ($downloadHash -ne $assetHash) {
    Fail "uploaded asset hash mismatch (local $assetHash, remote $downloadHash)"
}

Write-Step 'Done'
Write-Host "release:  $($release.html_url)"
Write-Host "download: $($uploaded.browser_download_url)"
Write-Host "sha256:   $assetHash"
