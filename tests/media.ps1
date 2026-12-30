$ErrorActionPreference='Stop'
$root = Split-Path $PSScriptRoot
$ff = Join-Path $root 'build\deps\ffmpeg.exe'
$dir = Join-Path $root 'build\media'
New-Item -ItemType Directory -Force $dir | Out-Null
if (!(Test-Path $ff)) { throw 'Run tools\dependencies.ps1 -Tests first' }
$path = Join-Path $dir ('Batec - '+[char]0xC0+'udio curt.mp3')
& $ff -nostdin -loglevel error -y -f lavfi -i 'sine=frequency=435:sample_rate=44100:duration=25' -af 'tremolo=f=0.35:d=1,afade=in:d=0.3,afade=out:st=22:d=3' -ac 2 -metadata 'title=Prova de so' -metadata 'artist=Batec' $path
if ($LASTEXITCODE) {throw 'Failed to generate MP3'}
& $ff -nostdin -loglevel error -y -f lavfi -i 'testsrc2=size=1280x720:rate=25:duration=15' -f lavfi -i 'anullsrc=r=48000:cl=stereo' -t 15 -c:v h264_mf -b:v 2500k -c:a aac (Join-Path $dir 'test.mp4')
if ($LASTEXITCODE) {throw 'Failed to generate H.264 with Windows Media Foundation'}
& $ff -nostdin -loglevel error -y -i $path -t 4 -c:a pcm_s16le (Join-Path $dir 'test.wav')
if ($LASTEXITCODE) {throw 'Failed to generate WAV'}
[IO.File]::WriteAllText((Join-Path $dir 'broken.mp3'),'Invalid fixture')
