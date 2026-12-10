param(
    [Parameter(Mandatory=$true)][string]$Kb,
    [Parameter(Mandatory=$true)][string]$Arch,
    [string]$Product = 'Windows 7',
    [ValidateSet('msu','exe')][string]$Extension = 'msu',
    [Parameter(Mandatory=$true)][string]$OutFile
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

function Get-Page([string]$Url) {
    $client = New-Object System.Net.WebClient
    $client.Headers.Add('User-Agent', 'Mozilla/5.0')
    $client.Headers.Add('Accept-Language', 'en-US')
    try {
        return $client.DownloadString($Url)
    } finally {
        $client.Dispose()
    }
}

$searchUrl = 'https://www.catalog.update.microsoft.com/Search.aspx?q=' + $Kb
$html = Get-Page $searchUrl

$rows = [regex]::Matches($html, '(?s)<tr[^>]*id="([0-9a-f-]{36})_R\d+".*?</tr>')
$pick = $null
foreach ($row in $rows) {
    $title = ([regex]::Match($row.Value, '<a[^>]*>(?s)(.*?)</a>').Groups[1].Value -replace '\s+', ' ').Trim()
    if ($title -notmatch ([regex]::Escape($Product))) { continue }
    if ($Arch -eq 'x86') {
        if ($title -match 'x64|Itanium') { continue }
    } else {
        if ($title -notmatch $Arch) { continue }
    }
    if ($title -match 'Itanium|Embedded') { continue }
    $pick = $row.Groups[1].Value
    break
}
if (-not $pick) {
    Write-Error "No matching update found for $Kb ($Arch, $Product)"
    exit 2
}

$json = '[{"size":0,"updateID":"' + $pick + '","uidInfo":"' + $pick + '"}]'
$request = [System.Net.WebRequest]::Create('https://www.catalog.update.microsoft.com/DownloadDialog.aspx')
$request.Method = 'POST'
$request.ContentType = 'application/x-www-form-urlencoded'
$body = 'updateIDs=' + [System.Uri]::EscapeDataString($json)
$bytes = [Text.Encoding]::UTF8.GetBytes($body)
$request.ContentLength = $bytes.Length
$stream = $request.GetRequestStream()
$stream.Write($bytes, 0, $bytes.Length)
$stream.Close()

$response = $request.GetResponse()
$reader = New-Object IO.StreamReader($response.GetResponseStream())
$dialog = $reader.ReadToEnd()
$reader.Close()
$response.Close()

$link = [regex]::Match($dialog, 'https://[^"''\s]+\.' + $Extension).Value
if (-not $link) {
    Write-Error "Download link not found for $Kb ($Extension)"
    exit 3
}

$parent = Split-Path -Parent $OutFile
if ($parent -and -not (Test-Path $parent)) {
    New-Item -ItemType Directory -Path $parent -Force | Out-Null
}

$download = New-Object System.Net.WebClient
$download.Headers.Add('User-Agent', 'Mozilla/5.0')
try {
    $download.DownloadFile($link, $OutFile)
} finally {
    $download.Dispose()
}

if (Test-Path $OutFile) {
    Write-Output $OutFile
    exit 0
}
exit 4
