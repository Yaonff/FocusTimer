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
          [string[]]$RunArguments = @(), [string[]]$Defines = @())
    $executable = Join-Path $OutputDirectory ($Name + '.exe')
    if ($isMsvc) {
        $arguments = @('/nologo', '/utf-8', '/std:c11', '/W3', '/WX', '/D_CRT_SECURE_NO_WARNINGS')
        $arguments += ($Defines | ForEach-Object { '/D' + $_ })
        $arguments += ($commonIncludes + $Includes | ForEach-Object { '/I' + $_ })
        $arguments += $Sources
        $arguments += @(('/Fo' + $OutputDirectory.Replace('\', '/') + '/'),
                        ('/Fe' + $executable))
    } else {
        $arguments = @('-std=c11', '-Wall', '-Wextra', '-Werror')
        $arguments += ($Defines | ForEach-Object { '-D' + $_ })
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

$pauseIncludes = @(
    (Join-Path $projectRoot 'components\app_core'),
    (Join-Path $projectRoot 'components\input_service\include')
)
$pauseSources = @(
    (Join-Path $PSScriptRoot 'test_timer_pause.c'),
    (Join-Path $projectRoot 'components\app_core\timer_model.c'),
    (Join-Path $projectRoot 'components\input_service\orientation.c')
)
Build-AndRun -Name 'pause_both_z_tests' -Includes $pauseIncludes -Sources $pauseSources
Build-AndRun -Name 'pause_swapped_z_tests' -Includes $pauseIncludes -Sources $pauseSources `
    -Defines @('TIMER_SCREEN_UP_ORIENTATION=ORIENTATION_Z_NEG',
               'TIMER_SCREEN_DOWN_ORIENTATION=ORIENTATION_Z_POS')
Build-AndRun -Name 'pause_custom_axes_tests' -Includes $pauseIncludes -Sources $pauseSources `
    -Defines @('TIMER_TOP_ORIENTATION=ORIENTATION_Z_POS',
               'TIMER_RIGHT_ORIENTATION=ORIENTATION_Y_POS',
               'TIMER_BOTTOM_ORIENTATION=ORIENTATION_Z_NEG',
               'TIMER_LEFT_ORIENTATION=ORIENTATION_Y_NEG',
               'TIMER_SCREEN_UP_ORIENTATION=ORIENTATION_X_POS',
               'TIMER_SCREEN_DOWN_ORIENTATION=ORIENTATION_X_NEG')
Build-AndRun -Name 'unbound_screen_tests' -Includes $pauseIncludes -Sources @(
    (Join-Path $PSScriptRoot 'test_timer_model.c'),
    (Join-Path $projectRoot 'components\app_core\timer_model.c'),
    (Join-Path $projectRoot 'components\input_service\orientation.c')
) -Defines @('TIMER_SCREEN_UP_ORIENTATION=ORIENTATION_UNKNOWN',
             'TIMER_SCREEN_DOWN_ORIENTATION=ORIENTATION_UNKNOWN')
foreach ($invalid in @(
    'TIMER_SCREEN_DOWN_ORIENTATION=ORIENTATION_Y_POS',
    'TIMER_SCREEN_UP_ORIENTATION=ORIENTATION_Z_NEG',
    'TIMER_RIGHT_ORIENTATION=ORIENTATION_Y_POS',
    'TIMER_TOP_MINUTES=100'
)) {
    Build-AndRun -Name 'invalid_config_tests' -Includes @() -Sources @(
        (Join-Path $PSScriptRoot 'test_timer_config.c')
    ) -Defines @($invalid)
}

Build-AndRun -Name 'timer_ui_tests' -Includes @(
    (Join-Path $projectRoot 'components\display_service'),
    (Join-Path $projectRoot 'components\lcd_panel\include')
) -Sources @(
    (Join-Path $PSScriptRoot 'test_timer_ui.c'),
    (Join-Path $projectRoot 'components\display_service\timer_ui.c')
) -RunArguments @($OutputDirectory)

Build-AndRun -Name 'display_renderer_tests' -Includes @(
    (Join-Path $projectRoot 'components\display_service'),
    (Join-Path $projectRoot 'components\lcd_panel\include')
) -Sources @(
    (Join-Path $PSScriptRoot 'test_display_renderer.c'),
    (Join-Path $projectRoot 'components\display_service\display_renderer.c')
)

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

# Use the tracked board configuration rather than a second hand-maintained pin map.
$boardConfigHeader = Join-Path $OutputDirectory 'sdkconfig.h'
$boardDefines = Get-Content -LiteralPath (Join-Path $projectRoot 'sdkconfig') | ForEach-Object {
    if ($_ -match '^(CONFIG_[A-Z0-9_]+)=(.+)$') {
        $value = if ($Matches[2] -eq 'y') { '1' } else { $Matches[2] }
        '#define ' + $Matches[1] + ' ' + $value
    }
}
[IO.File]::WriteAllLines($boardConfigHeader, [string[]]$boardDefines, [Text.UTF8Encoding]::new($false))
$hardwareIncludes = @(
    $OutputDirectory,
    (Join-Path $PSScriptRoot 'hardware_stubs'),
    (Join-Path $projectRoot 'components\board\include'),
    (Join-Path $projectRoot 'components\lcd_panel\include')
)
Build-AndRun -Name 'board_tests' -Includes $hardwareIncludes -Sources @(
    (Join-Path $PSScriptRoot 'test_board.c'),
    (Join-Path $projectRoot 'components\board\board_current.c')
)
Build-AndRun -Name 'sc7a20h_tests' -Includes ($hardwareIncludes + @(
    (Join-Path $projectRoot 'components\sc7a20h\include'),
    (Join-Path $projectRoot 'components\app_core'),
    (Join-Path $projectRoot 'components\input_service\include')
)) -Sources @(
    (Join-Path $PSScriptRoot 'test_sc7a20h.c'),
    (Join-Path $projectRoot 'components\sc7a20h\sc7a20h.c'),
    (Join-Path $projectRoot 'components\app_core\timer_model.c'),
    (Join-Path $projectRoot 'components\input_service\orientation.c')
)
Build-AndRun -Name 'buzzer_tests' -Includes ($hardwareIncludes + @(
    (Join-Path $projectRoot 'components\buzzer_service\include')
)) -Sources @(
    (Join-Path $PSScriptRoot 'test_buzzer.c'),
    (Join-Path $PSScriptRoot 'host_queue.c'),
    (Join-Path $projectRoot 'components\board\board_current.c'),
    (Join-Path $projectRoot 'components\buzzer_service\buzzer_service.c')
) -RunArguments @('ok')
foreach ($scenario in @('queue-fail', 'task-fail')) {
    & (Join-Path $OutputDirectory 'buzzer_tests.exe') $scenario
    if ($LASTEXITCODE -ne 0) { throw "buzzer_tests $scenario failed." }
}
Build-AndRun -Name 'lcd_power_tests' -Includes $hardwareIncludes -Sources @(
    (Join-Path $PSScriptRoot 'test_lcd_power.c'),
    (Join-Path $projectRoot 'components\board\board_current.c'),
    (Join-Path $projectRoot 'components\lcd_panel\lcd_panel.c')
) -RunArguments @('ok')
foreach ($scenario in @('spi-fail', 'pwm-fail', 'power-fail')) {
    & (Join-Path $OutputDirectory 'lcd_power_tests.exe') $scenario
    if ($LASTEXITCODE -ne 0) { throw "lcd_power_tests $scenario failed." }
}

$chainIncludes = @(
    (Join-Path $projectRoot 'components\app_core\include'),
    (Join-Path $projectRoot 'components\ble_service\include'),
    (Join-Path $projectRoot 'components\ble_service'),
    (Join-Path $projectRoot 'components\buzzer_service\include'),
    (Join-Path $projectRoot 'components\display_service\include'),
    (Join-Path $projectRoot 'components\focus_stats\include'),
    (Join-Path $projectRoot 'components\input_service\include')
)
$chainSources = @(
    (Join-Path $PSScriptRoot 'test_chain.c'),
    (Join-Path $PSScriptRoot 'host_queue.c'),
    (Join-Path $projectRoot 'components\app_bus\app_bus.c'),
    (Join-Path $projectRoot 'components\app_core\app_core.c'),
    (Join-Path $projectRoot 'components\app_core\timer_model.c'),
    (Join-Path $projectRoot 'components\input_service\orientation.c'),
    (Join-Path $projectRoot 'components\focus_stats\focus_record.c'),
    (Join-Path $projectRoot 'components\ble_service\focus_protocol.c')
)
Build-AndRun -Name 'chain_tests' -Includes $chainIncludes -Sources $chainSources `
    -Defines @('HOST_CAPTURE_LOGS')
Build-AndRun -Name 'unbound_chain_tests' -Includes $chainIncludes -Sources $chainSources `
    -Defines @('HOST_CAPTURE_LOGS', 'TIMER_SCREEN_UP_ORIENTATION=ORIENTATION_UNKNOWN',
               'TIMER_SCREEN_DOWN_ORIENTATION=ORIENTATION_UNKNOWN')
