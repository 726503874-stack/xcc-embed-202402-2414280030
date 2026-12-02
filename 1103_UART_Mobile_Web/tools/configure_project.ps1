$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$file = Join-Path $projectRoot '.cproject'
[xml]$project = [IO.File]::ReadAllText($file)
foreach ($config in $project.SelectNodes('//configuration')) {
    $config.SetAttribute('prebuildStep', 'powershell.exe -NoProfile -ExecutionPolicy Bypass -File "../tools/update_build_time.ps1"')
    $config.SetAttribute('postbuildStep', 'arm-none-eabi-objcopy -O ihex ENV_Station.elf ENV_Station.hex && arm-none-eabi-objcopy -O binary ENV_Station.elf ENV_Station.bin')
}
$project.Save($file)

