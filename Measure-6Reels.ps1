# Compare the last minute of viewing with the following minute on the phone.
# Read only numeric timings. Never export raw log lines.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$HookLog,
    [string]$LauncherLog = (Join-Path $env:APPDATA 'app.skuza.vodka\logs\launcher.log')
)
$ErrorActionPreference = 'Stop'
$culture = [Globalization.CultureInfo]::InvariantCulture
$hook = Get-Item -LiteralPath $HookLog
$lines = @(Get-Content -LiteralPath $hook.FullName)
$day = $hook.LastWriteTime.Date
$next = $hook.LastWriteTime
$until = $null
$samples = @()
$pairs = @()
# Hook times are local with no date. Walk backwards to handle midnight.
for ($i = $lines.Count-1; $i -ge 0; --$i) {
    if ($lines[$i] -notmatch '^\[(\d\d:\d\d:\d\d\.\d{3})\] (.*)$') { continue }
    $message = $Matches[2]
    $local = $day + [timespan]::Parse($Matches[1],$culture)
    if (($local-$next).TotalHours -gt 12) {
        $day = $day.AddDays(-1)
        $local = $local.AddDays(-1)
    }
    $next = $local
    $time = $local.ToUniversalTime()
    if (!$until) { $until = $time }
    if ($message -match '^(input: 6Reels has input|focus: another program|6Reels: (viewer|probe) closed)') {
        if ($message -match '^6Reels: viewer closed after (\d+) ms \(back key\)') {
            $pairs += [pscustomobject]@{
                Start = $time.AddMilliseconds(-[long]$Matches[1]).AddSeconds(5)
                Close = $time
                Until = $until
            }
        }
        $until = $time
    }
    if ($message -match '^6Reels: perf1 partial=0 ') {
        $sample = @{Time=$time}
        foreach ($m in [regex]::Matches($message,'([a-z_]+)=(-?\d+(?:\.\d+)?)')) {
            $sample[$m.Groups[1].Value] = [double]::Parse($m.Groups[2].Value,$culture)
        }
        $samples += $sample
    }
}
if (!$pairs.Count) { throw 'No manual viewer close in this log. Use R after playback.' }
$frames = @()
if (Test-Path -LiteralPath $LauncherLog) {
    $frames = @(foreach ($line in [IO.File]::ReadLines((Get-Item -LiteralPath $LauncherLog).FullName)) {
        if ($line -match '(\d{4}-\d\d-\d\dT[\d:.]+Z)\s+INFO\s+larp_gpu::host: times between presents over (\d+) frames: .*?95th percentile ([\d.]+), .*?longest ([\d.]+); .*total interval (\d+) us') {
            $end = [datetimeoffset]::Parse($Matches[1],$culture).UtcDateTime
            $seconds = [double]$Matches[5]/1e6
            if ($seconds -le 0 -or $Matches[2] -eq '0') { continue }
            [pscustomobject]@{Start=$end.AddSeconds(-$seconds); End=$end; Seconds=$seconds
                CountFrames=[int]$Matches[2]; P95=[double]$Matches[3]; Peak=[double]$Matches[4]}
        }
    })
}
if (!$frames.Count) { Write-Warning 'No launcher frame intervals. Only viewer counters are available.' }

function Get-FrameRateSummary($from,$to) {
    $rows = @($frames | Where-Object { $_.Start -ge $from -and $_.End -le $to })
    if (!$rows.Count) { return }
    $duration = ($rows.Seconds | Measure-Object -Sum).Sum
    $count = ($rows.CountFrames | Measure-Object -Sum).Sum
    [pscustomobject]@{
        Seconds = [math]::Round($duration,2)
        FPS = [math]::Round($count/$duration,2)
        MeanMs = [math]::Round(1000*$duration/$count,2)
        MeanWindowP95Ms = [math]::Round(($rows.P95 | Measure-Object -Average).Average,2)
        WorstMs = ($rows.Peak | Measure-Object -Maximum).Maximum
    }
}

$round = 0
foreach ($pair in ($pairs | Sort-Object Close)) {
    $from = $pair.Close.AddSeconds(-60)
    if ($from -lt $pair.Start) { $from = $pair.Start }
    $to = $pair.Close.AddSeconds(65)
    if ($to -gt $pair.Until) { $to = $pair.Until }
    $open = Get-FrameRateSummary $from $pair.Close
    $closed = Get-FrameRateSummary $pair.Close.AddSeconds(5) $to
    $windows = @($samples | Where-Object { $_.Time -le $pair.Close -and $_.Time.AddSeconds(-$_.seconds) -ge $from })
    $result = [ordered]@{Round=++$round; OpenFPS=$open.FPS; ClosedFPS=$closed.FPS; DeltaFPS=$null
        OpenSeconds=$open.Seconds; ClosedSeconds=$closed.Seconds; OpenMs=$open.MeanMs; ClosedMs=$closed.MeanMs
        OpenMeanWindowP95Ms=$open.MeanWindowP95Ms; ClosedMeanWindowP95Ms=$closed.MeanWindowP95Ms
        OpenWorstMs=$open.WorstMs; ClosedWorstMs=$closed.WorstMs; PerfWindows=$windows.Count}
    if ($open.Seconds -ge 45 -and $closed.Seconds -ge 45) {
        $result.DeltaFPS = [math]::Round($open.FPS-$closed.FPS,2)
    }
    foreach ($key in ('ticks_s sent_s uploads_s skipped read_busy write_busy checks_s captures_s check_ms capture_ms wait_ms fit_ms publish_ms ' +
        'copy_ms layer_ms age_ms age_max_ms gap_max_ms tick_ms tick_max_ms host_cpu viewer_cpu peak_commit_mib').Split(' ')) {
        $values = @($windows | ForEach-Object { if ($_.ContainsKey($key) -and $_[$key] -ge 0) { $_[$key] } })
        $result[$key] = $null
        if (!$values.Count) { continue }
        $stat = $values | Measure-Object -Average -Maximum -Sum
        $result[$key] = if ($key -match '_max_|^peak_') { $stat.Maximum }
            elseif ($key -match 'busy|skipped') { $stat.Sum }
            else { [math]::Round($stat.Average,3) }
    }
    [pscustomobject]$result
}
