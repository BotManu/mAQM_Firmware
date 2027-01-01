$ErrorActionPreference = 'Stop'
$plugins = 'C:\ST\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins'
$arm = Get-ChildItem $plugins -Directory -Filter '*gnu-tools-for-stm32*' | Select-Object -First 1
$make = Get-ChildItem $plugins -Directory -Filter '*.make.win32*' | Select-Object -First 1

if (-not $arm -or -not $make) {
    throw "Cannot find the Arm toolchain and Make under $plugins."
}

$originalPath = $env:Path
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    $env:Path = "$($arm.FullName)\tools\bin;$originalPath"
    & "$($make.FullName)\tools\bin\make.exe" -j4
    exit $LASTEXITCODE
} finally {
    $env:Path = $originalPath
    Pop-Location
}
