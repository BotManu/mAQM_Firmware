[CmdletBinding()]
param([string]$OpenOcd)

$ErrorActionPreference = 'Stop'
$plugins = 'C:\ST\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins'
$image = 'build/mAQM_Firmware.hex'
if ($OpenOcd) {
    $OpenOcd = (Get-Command $OpenOcd -CommandType Application).Source
}

Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    if (-not (Test-Path -LiteralPath $image -PathType Leaf)) {
        throw "Firmware image missing. Run build_firmware.ps1 first."
    }

    if ($OpenOcd) {
        # Keep the SWD rate low throughout programming, including reset.
        $commands = "adapter speed 240; stm32f4x.cpu configure -event reset-start {}; stm32f4x.cpu configure -event reset-init {}; program $image verify reset exit"
        & $OpenOcd -f interface/stlink-hla.cfg -c 'transport select hla_swd' -f target/stm32f4x.cfg -c $commands
    } else {
        $cube = Get-ChildItem $plugins -Directory -Filter '*cubeprogrammer.win32*' | Select-Object -First 1
        if (-not $cube) {
            throw "Cannot find STM32CubeProgrammer under $plugins."
        }
        & "$($cube.FullName)\tools\bin\STM32_Programmer_CLI.exe" -c port=SWD -w $image -v -rst
    }
    exit $LASTEXITCODE
} finally {
    Pop-Location
}
