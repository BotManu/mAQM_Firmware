Set-Location C:\mini_AQM_SW\Firmware\mAQM_Firmware

$plugins = 'C:\ST\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins'
$arm = Get-ChildItem $plugins -Directory -Filter '*gnu-tools-for-stm32*' | Select-Object -First 1
$make = Get-ChildItem $plugins -Directory -Filter '*.make.win32*' | Select-Object -First 1

$env:Path = "$($arm.FullName)\tools\bin;$env:Path"

$cube = Get-ChildItem $plugins -Directory -Filter '*cubeprogrammer.win32*' | Select-Object -First 1
$programmer = "$($cube.FullName)\tools\bin\STM32_Programmer_CLI.exe"

& $programmer -l st-link
& $programmer -c port=SWD -w .\build\mAQM_Firmware.hex -v -rst