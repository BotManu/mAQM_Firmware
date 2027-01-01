[CmdletBinding()]
param([switch]$BuildOnly, [string]$OpenOcd)

$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'build_firmware.ps1')
if ($LASTEXITCODE -ne 0 -or $BuildOnly) {
    exit $LASTEXITCODE
}

& (Join-Path $PSScriptRoot 'flash_firmware.ps1') -OpenOcd $OpenOcd
exit $LASTEXITCODE
