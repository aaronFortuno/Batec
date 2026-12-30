param([int]$Runs = 0, [switch]$BenchmarkOnly)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$exe = Join-Path $root 'out\Batec.exe'
$dir = Join-Path $root 'build\media'
if (!(Test-Path "$dir\test.wav")) { & "$PSScriptRoot\media.ps1" }
$mp3 = (Get-ChildItem $dir -Filter '*curt.mp3' | Select-Object -First 1).FullName
$video = Join-Path $dir 'test.mp4'
$wav = Join-Path $dir 'test.wav'
$invalid = Join-Path $dir 'broken.mp3'
$log = Join-Path $root 'build\probe.log'

function Start-Probe([string]$Mode, [string[]]$Paths) {
    $arguments = '--' + $Mode + ' "' + ($Paths -join '" "') + '"'
    Start-Process -FilePath $exe -ArgumentList $arguments -WindowStyle Hidden -RedirectStandardOutput $log -PassThru
}
function Wait-Probe($Proc, [int]$Code) {
    if (!$Proc.WaitForExit(17000)) { $Proc.Kill(); throw 'Timeout' }
    $Proc.WaitForExit()
    if ($Proc.ExitCode -ne $Code) { Get-Content $log | Out-Host; throw "Unexpected exit code $($Proc.ExitCode)" }
    Get-Content $log -Raw
}
if (!$BenchmarkOnly) {
    foreach ($case in @(@($mp3,$video),@($video,$mp3),@($wav,$video))) {
        $p = Start-Probe 'check' $case
        $events = Wait-Probe $p 0
        foreach ($marker in 'progress','paused','seek-ok','loop-ok','eof','pass','ready video','ready audio') {
            if (!$events.Contains($marker)) { throw "Missing $marker from $events" }
        }
        Write-Host "PASS $([IO.Path]::GetExtension($case[0])) to $([IO.Path]::GetExtension($case[1]))"
    }
    $p = Start-Probe 'check' @($invalid)
    if ((Wait-Probe $p 3) -notmatch 'error') {throw 'Expected a decode error'}
    Write-Host 'PASS invalid media'
}
for ($i=1; $i -le $Runs; $i++) {
    foreach ($file in $mp3,$video) {
        $p=Start-Probe 'measure' @($file)
        $clock=[Diagnostics.Stopwatch]::StartNew()
        do {
            Start-Sleep -Milliseconds 100
            $lines=Get-Content $log -ErrorAction SilentlyContinue
        } until (($lines -match ' ready ') -or $p.HasExited -or $clock.ElapsedMilliseconds -gt 7000)
        if ($p.HasExited -or !($lines -match ' ready ')) { throw 'No playback' }
        Start-Sleep -Milliseconds 1100
        $p.Refresh()
        $cpu=$p.TotalProcessorTime.TotalMilliseconds
        $start=$clock.Elapsed.TotalMilliseconds
        Start-Sleep -Milliseconds 3500
        $p.Refresh()
        $seconds=($clock.Elapsed.TotalMilliseconds-$start)/1000
        $used=$p.TotalProcessorTime.TotalMilliseconds-$cpu
        $rss=$p.WorkingSet64
        $private=$p.PrivateMemorySize64
        $events=Wait-Probe $p 0
        if ($events -notmatch '(?m)^(\d+) ready (audio|video) ') {throw 'No timestamp'}
        [pscustomobject]@{
            Run=$i; Mode=$Matches[2]; ReadyMs=[int]$Matches[1]
            WorkingSetMiB=[Math]::Round($rss/1MB,1)
            PrivateCommitMiB=[Math]::Round($private/1MB,1)
            CpuPercent=[Math]::Round($used/(10*$seconds*[Environment]::ProcessorCount),3)
            CpuMsPerSecond=[Math]::Round($used/$seconds,1)
        }
    }
}
