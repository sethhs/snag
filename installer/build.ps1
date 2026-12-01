$here = $PSScriptRoot
$root = Split-Path $here
$bin = Join-Path $here "stage\bin"
New-Item -ItemType Directory -Force $bin | Out-Null

if (-not (Test-Path "$root\engine\node_modules")) { Push-Location "$root\engine"; npm ci; Pop-Location }
if (-not (Test-Path "$bin\yt-dlp.exe")) { Invoke-WebRequest -UseBasicParsing "https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe" -OutFile "$bin\yt-dlp.exe" }
if (-not (Test-Path "$bin\node.exe")) { Copy-Item (Get-Command node).Source $bin }
if (-not (Test-Path "$bin\ffmpeg.exe")) { Copy-Item (Get-Command ffmpeg).Source $bin }

$iscc = @("$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe", "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $iscc) { Write-Error "Inno Setup 6 not found (winget install JRSoftware.InnoSetup)"; exit 1 }
& $iscc /Q (Join-Path $here "snag.iss")
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Get-ChildItem (Join-Path $here "Output") | Select-Object Name, @{ n = "MB"; e = { [math]::Round($_.Length / 1MB, 1) } }
