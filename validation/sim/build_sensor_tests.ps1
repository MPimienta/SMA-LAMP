param(
    [Parameter(Mandatory = $true)][string]$OutputDirectory,
    [string]$Compiler = 'xc8-cc'
)

$ErrorActionPreference = 'Stop'
$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$sourceDirectory = Join-Path $repoRoot 'code/SMA-LAMP.X'
$buildDirectory = [System.IO.Path]::GetFullPath($OutputDirectory)
New-Item -ItemType Directory -Force -Path $buildDirectory | Out-Null

function Build-Firmware([string]$Name, [string[]]$Sources) {
    $target = Join-Path $buildDirectory ($Name + '.elf')
    $arguments = @('-mcpu=16F886', '-std=c99', '-O0', '-gdwarf-3', '-I.', '-o', $target) + $Sources
    $messages = & $Compiler @arguments 2>&1
    $compileExitCode = $LASTEXITCODE
    $messages | Out-File (Join-Path $buildDirectory ($Name + '_build.log')) -Encoding utf8
    $messages | ForEach-Object { Write-Host $_ }
    if ($compileExitCode -ne 0) { throw "Compilation failed: $Name ($compileExitCode)" }

    # A successful link alone is insufficient on the PIC's eight-level stack.
    $assembly = Get-Content (Join-Path $buildDirectory ($Name + '.s')) -Raw
    if ($assembly -match 'hardware stack exceeded') { throw "Hardware stack overflow: $Name" }
    $depths = [regex]::Matches($assembly, 'Estimated maximum stack depth (\d+)')
    if ($depths.Count -eq 0) { throw "Missing XC8 stack analysis: $Name" }
    $maximum = ($depths | ForEach-Object { [int]$_.Groups[1].Value } | Measure-Object -Maximum).Maximum
    if ($maximum -gt 8) { throw "Hardware stack depth $maximum exceeds eight: $Name" }
    Write-Host "$Name maximum stack depth: $maximum"
}

Push-Location $sourceDirectory
try {
    Build-Firmware 'SMA-LAMP' @(
        'sma_lamp.c', 'usart_manager.c', 'adc_manager.c', 'i2c_control.c',
        'i2c_sensors.c', 'sensor_values.c', 'sma_protocol.c', 'spi_manager.c',
        'pwm_manager.c', 'eeprom_manager.c'
    )
    # Separate executables: never add these main() functions to production.
    Build-Firmware 'sensors_smoke' @(
        '../../validation/sim/sensors_smoke.c', 'sensor_values.c',
        'i2c_sensors.c', 'sma_protocol.c'
    )
    Build-Firmware 'spi_smoke' @(
        '../../validation/sim/spi_smoke.c', 'spi_manager.c',
        'i2c_control.c', 'adc_manager.c'
    )
} finally {
    Pop-Location
}

foreach ($scriptName in @('sensors.stc', 'sensors_integration.stc', 'spi.stc')) {
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot $scriptName) -Destination $buildDirectory
}
Write-Host "Build files and simulation scripts: $buildDirectory"
