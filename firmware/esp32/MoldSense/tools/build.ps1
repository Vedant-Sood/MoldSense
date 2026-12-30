param(
    [string]$ArduinoCli = 'arduino-cli',
    [string]$Fqbn = 'esp32:esp32:esp32',
    [int]$Jobs = 4,
    [string]$Python = 'python',
    [string]$ConfigFile = '',
    [switch]$Bsec
)
$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
# Default: raw HP-354 gas scans, no Bosch SDK needed. -Bsec selects the air-quality build.
if ($Bsec) {
    & $Python (Join-Path $PSScriptRoot 'setup_bsec.py') --check
    if ($LASTEXITCODE -ne 0) { throw 'Install the matching local BSEC SDK before compiling with -Bsec.' }
}
$CliArgs = @()
if ($ConfigFile) { $CliArgs += @('--config-file', (Resolve-Path -LiteralPath $ConfigFile).Path) }
$CliArgs += @('compile', '--fqbn', $Fqbn, '--jobs', $Jobs,
    '--libraries', (Join-Path $ProjectRoot 'vendor'),
    '--build-path', (Join-Path $ProjectRoot 'build/cache'),
    '--output-dir', (Join-Path $ProjectRoot 'build'))
if ($Bsec) { $CliArgs += @('--build-property', 'compiler.cpp.extra_flags=-DMOLDSENSE_USE_BSEC=1') }
$CliArgs += $ProjectRoot
& $ArduinoCli @CliArgs
if ($LASTEXITCODE -ne 0) { throw 'Firmware compilation failed.' }
# Compile only: no upload, erase, port opening or filesystem formatting.
