param([string]$IdePath = 'C:\ST\STM32CubeIDE_2.2.0\STM32CubeIDE')
$ErrorActionPreference = 'Stop'
$projectRoot = $PSScriptRoot
$ide = Join-Path $IdePath 'stm32cubeidec.exe'
if (-not (Test-Path -LiteralPath $ide)) { throw "Cannot find STM32CubeIDE: $ide" }
& (Join-Path $projectRoot 'tools\configure_project.ps1')
$workspace = Join-Path (Split-Path -Parent $projectRoot) '_headless_workspace'
$log = Join-Path $projectRoot 'build.log'
& $ide --launcher.suppressErrors -nosplash -application org.eclipse.cdt.managedbuilder.core.headlessbuild -data $workspace -import $projectRoot -cleanBuild 'ENV_Station/Debug' *> $log
$exitCode = $LASTEXITCODE
Get-Content -LiteralPath $log -Tail 16
if ($exitCode -ne 0) { throw "Build failed ($exitCode). See $log" }
if (-not (Test-Path -LiteralPath (Join-Path $projectRoot 'Debug\ENV_Station.hex'))) { throw 'Build did not produce a HEX file.' }
Write-Host 'Ready: Debug\ENV_Station.elf / .hex / .bin'

