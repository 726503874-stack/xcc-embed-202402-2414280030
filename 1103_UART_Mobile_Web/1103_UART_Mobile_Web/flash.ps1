param([string]$IdePath = 'C:\ST\STM32CubeIDE_2.2.0\STM32CubeIDE')
$ErrorActionPreference = 'Stop'
$plugins = Join-Path $IdePath 'plugins'
$openocd = Get-ChildItem -LiteralPath $plugins -Directory -Filter 'com.st.stm32cube.ide.mcu.externaltools.openocd.win32_*' |
    Sort-Object Name -Descending | Select-Object -First 1
if (-not $openocd) { throw 'CubeIDE OpenOCD installation was not found.' }
$exe = Join-Path $openocd.FullName 'tools\bin\openocd.exe'
$debugPlugin = Get-ChildItem -LiteralPath $plugins -Directory -Filter 'com.st.stm32cube.ide.mcu.debug.openocd_*' |
    Sort-Object Name -Descending | Select-Object -First 1
if (-not $debugPlugin) { throw 'CubeIDE OpenOCD target scripts were not found.' }
$scripts = Join-Path $debugPlugin.FullName 'resources\openocd\st_scripts'
if (-not (Test-Path -LiteralPath (Join-Path $scripts 'target\stm32f4x.cfg'))) { throw 'STM32F4 target script was not found.' }
$elf = (Join-Path $PSScriptRoot 'Debug\ENV_Station.elf').Replace('\','/')
if (-not (Test-Path -LiteralPath $elf)) { throw 'Build the project first with build.ps1 or CubeIDE.' }
& $exe -s $scripts -f (Join-Path $PSScriptRoot 'cmsis-dap-fixed.cfg') -c "program {$elf} verify reset exit"
if ($LASTEXITCODE -ne 0) { throw 'Flash failed. Check USB data cable, power and CMSIS-DAP connection.' }

