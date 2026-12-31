# Builds the Windows release of Fixly - Ticket Management:
#   dist\Fixly-Ticket-Management-<version>-windows-x64-setup.exe
#   dist\SHA256SUMS-<version>-windows.txt
# Needs: Qt 6 for MinGW with its MinGW, CMake and Ninja tools, and Inno Setup 6.
#   powershell -ExecutionPolicy Bypass -File packaging\make-windows-release.ps1
param(
    [string]$QtDir   = "C:\Qt\6.11.3\mingw_64",
    [string]$QtTools = "C:\Qt\Tools",
    [string]$MinGW   = "mingw1310_64",
    [string]$Iscc    = ""
)
$ErrorActionPreference = "Stop"
$Root  = Split-Path -Parent $PSScriptRoot
$Build = Join-Path $Root "build-release"
$Dist  = Join-Path $Root "dist"
$Stage = Join-Path $Build "stage"

function Invoke-Tool([string]$Exe, [string[]]$Arguments) {
    & $Exe @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Exe failed with exit code $LASTEXITCODE" }
}

$found = Select-String -Path (Join-Path $Root "CMakeLists.txt") -Pattern '^project\(FixlyTicketManagement VERSION ([0-9.]+)'
if (-not $found) { throw "No version found in CMakeLists.txt" }
$Version = $found.Matches[0].Groups[1].Value

if (-not $Iscc) {
    $Iscc = @("$env:ProgramFiles\Inno Setup 6\ISCC.exe", "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
              "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
    if (-not $Iscc) { throw "Inno Setup 6 not found. Pass -Iscc <path to ISCC.exe>." }
}
$env:PATH = "$QtDir\bin;$QtTools\$MinGW\bin;$QtTools\CMake_64\bin;$QtTools\Ninja;$env:PATH"

Invoke-Tool cmake @("-S", $Root, "-B", $Build, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_PREFIX_PATH=$QtDir", "-DFIXLY_BUILD_TESTS=ON")
Invoke-Tool cmake @("--build", $Build)
$TestData = Join-Path $Build "test-data"
if (Test-Path $TestData) { Remove-Item -Recurse -Force $TestData }
Invoke-Tool ctest @("--test-dir", $Build, "--output-on-failure")

if (Test-Path $Stage) { Remove-Item -Recurse -Force $Stage }
New-Item -ItemType Directory -Force $Stage, $Dist | Out-Null
Copy-Item (Join-Path $Build "bin\fixly.exe") $Stage
Copy-Item (Join-Path $Root "LICENSE") (Join-Path $Stage "LICENSE.txt")
Invoke-Tool strip @((Join-Path $Stage "fixly.exe"))
Invoke-Tool windeployqt @("--release", "--compiler-runtime", "--no-translations", "--no-opengl-sw", "--no-system-d3d-compiler", (Join-Path $Stage "fixly.exe"))
# Fixly only uses SQLite; the other database drivers need client libraries it doesn't ship.
Get-ChildItem (Join-Path $Stage "sqldrivers") -Filter *.dll | Where-Object { $_.Name -ne "qsqlite.dll" } | Remove-Item -Force

Invoke-Tool $Iscc @("/Qp", "/DAppVersion=$Version", "/DSourceDir=$Stage", "/DOutputDir=$Dist", (Join-Path $PSScriptRoot "fixly-ticket-management.iss"))

$Setup = "Fixly-Ticket-Management-$Version-windows-x64-setup.exe"
$Hash = (Get-FileHash -Algorithm SHA256 (Join-Path $Dist $Setup)).Hash.ToLower()
[IO.File]::WriteAllText((Join-Path $Dist "SHA256SUMS-$Version-windows.txt"), "$Hash  $Setup`n")
Write-Host "Done: $(Join-Path $Dist $Setup)"
