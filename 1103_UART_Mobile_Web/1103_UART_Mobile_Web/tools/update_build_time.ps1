$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$zone = [TimeZoneInfo]::FindSystemTimeZoneById('China Standard Time')
$now = [TimeZoneInfo]::ConvertTimeFromUtc([DateTime]::UtcNow, $zone)
if ($now.Year -lt 2000 -or $now.Year -gt 2099) { throw 'Clock protocol supports 2000-2099 only.' }
$weekday = ([int]$now.DayOfWeek + 6) % 7 + 1
$lines = @(
    '// Generated before each build from actual UTC+08:00 time.',
    '// Reset loads this timestamp; use pc_set_time.py after flashing for accurate sync.',
    '#ifndef BUILD_TIME_H',
    '#define BUILD_TIME_H',
    "#define BUILD_YEAR $($now.Year)",
    "#define BUILD_MONTH $($now.Month)",
    "#define BUILD_DAY $($now.Day)",
    "#define BUILD_WEEKDAY $weekday",
    "#define BUILD_HOUR $($now.Hour)",
    "#define BUILD_MINUTE $($now.Minute)",
    "#define BUILD_SECOND $($now.Second)",
    ('#define BUILD_STAMP "' + $now.ToString('yyyy-MM-dd HH:mm:ss') + ' UTC+08:00"'),
    '#endif'
)
[IO.File]::WriteAllLines((Join-Path $projectRoot 'Core\Inc\build_time.h'), $lines, [Text.Encoding]::ASCII)
Write-Host ('Firmware initial time: ' + $now.ToString('yyyy-MM-dd HH:mm:ss') + ' UTC+08:00')

