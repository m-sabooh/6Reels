$ErrorActionPreference = 'Stop'
$hook = 'build\test-performance.log'
$launcher = 'build\test-intervals.log'
$close = [datetime]::Today.AddSeconds(10)
@(
    '[23:59:00.000] input: 6Reels has input now'
    '[23:59:05.000] 6Reels: perf1 partial=0 seconds=5.000 skipped=99'
    '[23:59:55.000] 6Reels: perf1 partial=0 seconds=5.000 skipped=2 capture_ms=10.4 age_max_ms=45.0'
    '[00:00:00.000] 6Reels: perf1 partial=0 seconds=5.000 skipped=1 capture_ms=12.4 age_max_ms=41.0'
    '[00:00:10.000] 6Reels: perf1 partial=1 seconds=1.000 skipped=99'
    '[00:00:10.000] 6Reels: viewer closed after 70000 ms (back key)'
    '[00:01:15.000] input: 6Reels has input now'
    '[00:01:30.000] 6Reels: viewer closed after 15000 ms (game lost focus)'
    '[00:02:50.000] 6Reels: viewer closed after 70000 ms (back key)'
    '[00:03:15.000] focus: another program is in front'
    '[00:04:00.000] end'
) | Set-Content -LiteralPath $hook
$intervals = foreach ($offset in 0,160) {
    foreach ($s in -60..65) {
        if ($s % 5) { continue }
        $time = $close.AddSeconds($offset+$s).ToUniversalTime().ToString('o')
        $frames = if ($s -le 0) { 120 } elseif ($s -eq 5) { 999 } else { 150 }
        "[stderr] $time  INFO larp_gpu::host: times between presents over $frames frames: shortest 15.0 ms, median 31.0, 95th percentile 50.2, 99th 60.0, longest 99.8; total interval 5000000 us"
    }
}
$intervals | Set-Content -LiteralPath $launcher
$rows = @(& .\Measure-6Reels.ps1 -HookLog $hook -LauncherLog $launcher)
if ($rows.Count -ne 2 -or $rows[0].DeltaFPS -ne -6 -or $rows[0].ClosedSeconds -ne 60 -or
    $rows[0].OpenSeconds -ne 60 -or $rows[0].OpenMeanWindowP95Ms -ne 50.2 -or
    $rows[0].PerfWindows -ne 2 -or $rows[0].capture_ms -ne 11.4 -or $rows[0].skipped -ne 3 -or
    $rows[0].age_max_ms -ne 45 -or $null -ne $rows[1].DeltaFPS -or $rows[1].ClosedSeconds -ne 20) {
    throw "Incorrect timing summary $($rows | ConvertTo-Json -Compress)"
}
Write-Host 'PASS: performance comparison, midnight, warmup, manual close and focus cutoff'
