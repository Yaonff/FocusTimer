param(
    [string]$Compiler = 'gcc',
    [string]$OutputDirectory = (Join-Path $env:TEMP 'timer-learning-host-tests')
)
$ErrorActionPreference = 'Stop'
$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$compilerPath = (Get-Command $Compiler -ErrorAction Stop).Source
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
$isMsvc = [IO.Path]::GetFileNameWithoutExtension($compilerPath) -ieq 'cl'
$commonIncludes = @(
    (Join-Path $PSScriptRoot 'stubs'),
    (Join-Path $projectRoot 'components\app_bus\include')
)

function Build-AndRun {
    param([string]$Name, [string[]]$Includes, [string[]]$Sources,
          [string[]]$RunArguments = @())
    $executable = Join-Path $OutputDirectory ($Name + '.exe')
    if ($isMsvc) {
        $arguments = @('/nologo', '/utf-8', '/std:c11', '/W3', '/WX', '/D_CRT_SECURE_NO_WARNINGS')
        $arguments += ($commonIncludes + $Includes | ForEach-Object { '/I' + $_ })
        $arguments += $Sources
        $arguments += @(('/Fo' + $OutputDirectory.Replace('\', '/') + '/'),
                        ('/Fe' + $executable))
    } else {
        $arguments = @('-std=c11', '-Wall', '-Wextra', '-Werror')
        $arguments += ($commonIncludes + $Includes | ForEach-Object { '-I' + $_ })
        $arguments += $Sources
        $arguments += @('-o', $executable)
    }
    & $compilerPath @arguments
    if ($LASTEXITCODE -ne 0) { throw "$Name compilation failed." }
    & $executable @RunArguments
    if ($LASTEXITCODE -ne 0) { throw "$Name failed." }
}

Build-AndRun -Name 'input_tests' -Includes @(
    (Join-Path $projectRoot 'components\input_service\include'),
    (Join-Path $projectRoot 'components\input_service')
) -Sources @(
    (Join-Path $PSScriptRoot 'host_queue.c'),
    (Join-Path $PSScriptRoot 'test_input.c'),
    (Join-Path $projectRoot 'components\app_bus\app_bus.c'),
    (Join-Path $projectRoot 'components\input_service\input_delivery.c'),
    (Join-Path $projectRoot 'components\input_service\input_health.c'),
    (Join-Path $projectRoot 'components\input_service\orientation.c')
)

Build-AndRun -Name 'timer_model_tests' -Includes @(
    (Join-Path $projectRoot 'components\app_core'),
    (Join-Path $projectRoot 'components\input_service\include')
) -Sources @(
    (Join-Path $PSScriptRoot 'test_timer_model.c'),
    (Join-Path $projectRoot 'components\app_core\timer_model.c'),
    (Join-Path $projectRoot 'components\input_service\orientation.c')
)

Build-AndRun -Name 'timer_ui_tests' -Includes @(
    (Join-Path $projectRoot 'components\display_service'),
    (Join-Path $projectRoot 'components\lcd_panel\include')
) -Sources @(
    (Join-Path $PSScriptRoot 'test_timer_ui.c'),
    (Join-Path $projectRoot 'components\display_service\timer_ui.c')
) -RunArguments @($OutputDirectory)

Build-AndRun -Name 'ble_protocol_tests' -Includes @(
    (Join-Path $projectRoot 'components\ble_service'),
    (Join-Path $projectRoot 'components\focus_stats\include')
) -Sources @(
    (Join-Path $PSScriptRoot 'test_ble_protocol.c'),
    (Join-Path $projectRoot 'components\ble_service\focus_protocol.c'),
    (Join-Path $projectRoot 'components\focus_stats\focus_record.c')
)

Build-AndRun -Name 'focus_stats_tests' -Includes @(
    (Join-Path $projectRoot 'components\focus_stats\include')
) -Sources @(
    (Join-Path $PSScriptRoot 'test_focus_stats.c'),
    (Join-Path $PSScriptRoot 'host_queue.c'),
    (Join-Path $projectRoot 'components\focus_stats\focus_stats.c'),
    (Join-Path $projectRoot 'components\focus_stats\focus_record.c')
) -RunArguments @('fresh')
foreach ($scenario in @('restore', 'migration', 'retry', 'corrupt')) {
    & (Join-Path $OutputDirectory 'focus_stats_tests.exe') $scenario
    if ($LASTEXITCODE -ne 0) { throw "focus_stats_tests $scenario failed." }
}

Build-AndRun -Name 'chain_tests' -Includes @(
    (Join-Path $projectRoot 'components\app_core\include'),
    (Join-Path $projectRoot 'components\ble_service\include'),
    (Join-Path $projectRoot 'components\ble_service'),
    (Join-Path $projectRoot 'components\buzzer_service\include'),
    (Join-Path $projectRoot 'components\display_service\include'),
    (Join-Path $projectRoot 'components\focus_stats\include'),
    (Join-Path $projectRoot 'components\input_service\include')
) -Sources @(
    (Join-Path $PSScriptRoot 'test_chain.c'),
    (Join-Path $PSScriptRoot 'host_queue.c'),
    (Join-Path $projectRoot 'components\app_bus\app_bus.c'),
    (Join-Path $projectRoot 'components\app_core\app_core.c'),
    (Join-Path $projectRoot 'components\app_core\timer_model.c'),
    (Join-Path $projectRoot 'components\input_service\orientation.c'),
    (Join-Path $projectRoot 'components\focus_stats\focus_record.c'),
    (Join-Path $projectRoot 'components\ble_service\focus_protocol.c')
)
