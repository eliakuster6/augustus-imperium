# Augustus Imperium - Update fuer Windows.
# Laedt die neueste Version aus dem GitHub-Release "latest" und ersetzt die Dateien in diesem Ordner.
# Wird ueber "Augustus-aktualisieren.bat" gestartet.

$ErrorActionPreference = "Stop"
$Repo = "eliakuster6/augustus-imperium"
$Asset = "augustus-imperium-windows-x64.zip"
$InstallDir = $PSScriptRoot
$Marker = Join-Path $InstallDir ".imperium-version"

function Fail($message) {
    Write-Host ""
    Write-Host "FEHLER: $message" -ForegroundColor Red
    exit 1
}

Write-Host "=== Augustus Imperium aktualisieren ==="
Write-Host ""

if (-not (Test-Path (Join-Path $InstallDir "augustus.exe"))) {
    Fail "augustus.exe wurde nicht gefunden. Das Update-Skript muss im Augustus-Ordner liegen."
}

# GitHub verlangt TLS 1.2, das Windows PowerShell 5.1 nicht immer von sich aus nimmt
[Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
# ohne Fortschrittsbalken laedt Invoke-WebRequest viel schneller
$ProgressPreference = "SilentlyContinue"
$Url = "https://github.com/$Repo/releases/download/latest/$Asset"
$Api = "https://api.github.com/repos/$Repo/releases/tags/latest"
$Headers = @{ "User-Agent" = "augustus-imperium-update"; "Accept" = "application/vnd.github+json" }

# 1. Gibt es eine neue Version? (Das Repo ist oeffentlich: kein GitHub-Konto noetig.)
try {
    $release = Invoke-RestMethod -Uri $Api -Headers $Headers -UseBasicParsing
} catch {
    Fail "GitHub ist nicht erreichbar. Besteht eine Internetverbindung?"
}
$remoteId = ($release.assets | Where-Object { $_.name -eq $Asset } | Select-Object -First 1).updated_at
if (-not $remoteId) { Fail "Im Release 'latest' wurde keine Windows-Version gefunden." }
# PowerShell 7 macht aus dem Datum ein DateTime, PowerShell 5.1 laesst den Text
if ($remoteId -is [DateTime]) { $remoteId = $remoteId.ToUniversalTime().ToString("yyyy-MM-ddTHH:mm:ssZ") }

$force = $args -contains "--force"
if ((Test-Path $Marker) -and ((Get-Content $Marker -Raw).Trim() -eq $remoteId) -and -not $force) {
    Write-Host "Augustus ist schon auf dem neuesten Stand (Version vom $remoteId)."
    exit 0
}

# 2. Augustus darf nicht laufen
while (Get-Process -Name augustus -ErrorAction SilentlyContinue) {
    Read-Host "Augustus laeuft noch. Bitte beenden und dann Enter druecken"
}

# 3. Herunterladen und entpacken
$tmp = Join-Path ([IO.Path]::GetTempPath()) ("augustus-update-" + [Guid]::NewGuid())
New-Item -ItemType Directory -Path $tmp | Out-Null
try {
    Write-Host "Lade die neueste Version herunter ..."
    try {
        Invoke-WebRequest -Uri $Url -OutFile (Join-Path $tmp $Asset) -Headers $Headers -UseBasicParsing
    } catch {
        Fail "Download fehlgeschlagen."
    }

    $extract = Join-Path $tmp "files"
    Expand-Archive -Path (Join-Path $tmp $Asset) -DestinationPath $extract

    # 4. Dateien ersetzen (die laufende .bat nicht ueberschreiben)
    Write-Host "Installiere nach $InstallDir ..."
    Get-ChildItem -Path $extract | Where-Object { $_.Name -ne "Augustus-aktualisieren.bat" } | ForEach-Object {
        Copy-Item -Path $_.FullName -Destination $InstallDir -Recurse -Force
    }
    Set-Content -Path $Marker -Value $remoteId
} finally {
    Remove-Item -Path $tmp -Recurse -Force -ErrorAction SilentlyContinue
}

Write-Host ""
Write-Host "Fertig! Augustus ist aktualisiert (Version vom $remoteId)." -ForegroundColor Green
$answer = Read-Host "Augustus jetzt starten? [J/n]"
if ($answer -notmatch '^(n|nein)$') {
    Start-Process -FilePath (Join-Path $InstallDir "augustus.exe") -WorkingDirectory $InstallDir
}
