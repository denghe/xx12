param([Parameter(Mandatory)] [string]$OutputFile, [int]$Seconds=90)
# Reopen the wildcard query to include processes created since the last sample.
$until = [DateTime]::UtcNow.AddSeconds($Seconds)
$counters = @('\Processor(_Total)\% Processor Time', '\Memory\Available MBytes',
    '\GPU Adapter Memory(*)\Dedicated Usage', '\GPU Adapter Memory(*)\Shared Usage',
    '\GPU Engine(*engtype_3D)\Utilization Percentage')
while ([DateTime]::UtcNow -lt $until) {
    $sample = Get-Counter -Counter $counters -ErrorAction SilentlyContinue
    $games = @(Get-Process -Name robokill_gpt63* -ErrorAction SilentlyContinue)
    $engines = @{}
    $game3D = @{}
    $cpu = $free = $null
    $dedicated = $shared = 0
    foreach ($counter in $sample.CounterSamples) {
        $value = $counter.CookedValue
        if ($counter.Status -gt 1) { continue }
        if ($counter.InstanceName -match '^pid_(\d+)_(luid_.+_eng_\d+)_engtype_3d$') {
            $engine = $Matches[2]
            $engines[$engine] += $value
            if ($games.Id -contains [int]$Matches[1]) { $game3D[$engine] += $value }
        } elseif ($counter.Path -like '*processor time') { $cpu = $value }
        elseif ($counter.Path -like '*available mbytes') { $free = $value }
        elseif ($counter.Path -like '*dedicated usage') { $dedicated += $value }
        elseif ($counter.Path -like '*shared usage') { $shared += $value }
    }
    $busy = $engines.Keys | Sort-Object { $engines[$_] } -Descending | Select-Object -First 1
    [PSCustomObject]@{
        Time = [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
        Count = $games.Count
        CPU = $cpu
        FreeMiB = $free
        GameMiB = [math]::Round(($games | Measure-Object WorkingSet64 -Sum).Sum / 1MB)
        Engine = $busy
        'GPU3D' = $(if ($busy) { $engines[$busy] })
        'Game3D' = $(if ($busy) { [double]$game3D[$busy] })
        DedicatedMiB = [math]::Round($dedicated / 1MB)
        SharedMiB = [math]::Round($shared / 1MB)
        Pids = $games.Id -join ' '
    } | Export-Csv -LiteralPath $OutputFile -NoTypeInformation -Append
}
