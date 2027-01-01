$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$source = 'build\up\browser-gamma-fix-0.9.2'
if (!(Test-Path build\up.zip)) {
    New-Item -Force -ItemType Directory build | Out-Null
    Invoke-WebRequest https://codeload.github.com/mrsaliericz/browser-gamma-fix/zip/refs/tags/v0.9.2 -OutFile build\up.zip
}
if ((Get-FileHash build\up.zip).Hash -ne 'D8178B3614670C05B288B1237E525DDFB4C30CC45EB961450F3878ED1E41E8C1') {throw 'Unexpected upstream archive'}
Expand-Archive build\up.zip build\up -Force
$python = 'build\packenv\Scripts\python.exe'
if (!(Test-Path $python)) { python -m venv build\packenv }
& $python -m pip install --disable-pip-version-check -q pyinstaller==6.22.3 capstone==5.0.6
if ($LASTEXITCODE) {throw 'Dependencies failed'}
& $python -m PyInstaller --noconfirm --log-level WARN --onefile --windowed --noupx --paths $source --collect-all capstone --add-data "$PSScriptRoot\$source\LICENSE;browser-gamma-fix" --specpath build --workpath build\work --distpath build chrome-companion.py
if ($LASTEXITCODE) {throw 'Packaging failed'}
