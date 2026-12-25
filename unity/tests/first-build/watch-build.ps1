# Windows PowerShell. Run from the Unity project root before Play or Build Now.
# Read only the progress log and fixed output timestamps. Never print project paths or diagnostics.
param([string] $Project = '.', [ValidateRange(1,3600)] [int] $Seconds = 600)
$ErrorActionPreference = 'Stop'
if (!(Test-Path -LiteralPath (Join-Path $Project 'ProjectSettings/ProjectVersion.txt'))) {
    throw 'Run this in the Unity project root, or pass its folder with -Project.'
}
$folder = Join-Path (Resolve-Path -LiteralPath $Project).Path 'Library/Purr'
# v0.23.0 groups the entire Unity bake and compiler under one label.
# Use the same checkpoints for newer builds. Generated C may be reused on edits.
$markers = [ordered]@{
    'Unity.purr' = 'Unity source written after asset expansion'
    'UnityProject.purr' = 'project settings written'
    'gen/game.h' = 'generated game header written'
    'gen/game.c' = 'generated game C written'
    'gen/game_plumbing.c' = 'generated support C written'
}
$clock = [Diagnostics.Stopwatch]::StartNew()
$seen = @{}
$active = @{}
$lastEnd = $null
$start = [DateTime]::UtcNow
'Waiting for Cheetah. Start Play or Build Now. Ctrl+C stops this monitor.'
try {
    while ($clock.Elapsed.TotalSeconds -lt $Seconds) {
        if ([IO.Directory]::Exists($folder)) {
            foreach ($path in [IO.Directory]::EnumerateFiles($folder, 'build-*.log')) {
                if ($seen.ContainsKey($path) -or [IO.Path]::GetFileName($path) -notmatch '^build-[0-9a-f]{32}\.log$') { continue }
                try {
                    $created = [IO.File]::GetCreationTimeUtc($path)
                    if ($created -lt $start -or [IO.File]::Exists($path + '.done')) { continue }
                    $stream = [IO.File]::Open($path, 'Open', 'Read', [IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete)
                } catch [IO.IOException] { continue }
                $seen[$path] = $true
                $active[$path] = @{ Number = $seen.Count; Reader = [IO.StreamReader]::new($stream)
                    Created = $created; Rest = ''; Stage = ''; Warnings = 0; Files = 0; Written = @{} }
                "Build $($seen.Count) started"
            }
        }
        foreach ($path in @($active.Keys)) {
            $log = $active[$path]
            $ended = [IO.File]::Exists($path + '.done') -or ![IO.File]::Exists($path)
            # Use the file's write time, independent of the sampling interval.
            # A normal completion bounds the last sample before a possible retry.
            if ($log.Stage -match '^compiling (Purr code and assets|Unity |Purr sources)') {
                $until = if ([IO.File]::Exists($path + '.done')) { [IO.File]::GetLastWriteTimeUtc($path + '.done') } else { [DateTime]::UtcNow }
                foreach ($name in $markers.Keys) {
                    if ($log.Written.ContainsKey($name)) { continue }
                    try { $when = [IO.File]::GetLastWriteTimeUtc([IO.Path]::Combine($folder, $name)) }
                    catch [IO.IOException] { continue }
                    catch [UnauthorizedAccessException] { continue }
                    if ($when -le $log.Created -or $when -gt $until) { continue }
                    $log.Written[$name] = $true
                    '  #{0} +{1:N2}s  {2}' -f $log.Number, ($when - $log.Created).TotalSeconds, $markers[$name]
                }
            }
            $lines = ($log.Rest + $log.Reader.ReadToEnd()) -split "\n"
            $log.Rest = $lines[-1]
            $elapsed = ([DateTime]::UtcNow - $log.Created).TotalSeconds
            for ($i = 0; $i -lt $lines.Count - 1; $i++) {
                # purr's own words of the build, one JSON object a line
                try { $said = ConvertFrom-Json $lines[$i] } catch { continue }
                if ($said.event -eq 'message' -and $said.severity -eq 'warning') { $log.Warnings++ }
                if ($said.event -ne 'progress') { continue }
                $label = $said.step
                if ($label -eq 'compiling C/C++') { $log.Files = [int]$said.done }
                if ($label -and $label -ne $log.Stage) {
                    $log.Stage = $label
                    '  #{0} +{1:N2}s  {2}' -f $log.Number, $elapsed, $label
                }
            }
            if ($ended) {
                '  #{0} +{1:N2}s  finished (compiled {2}, warnings {3})' -f $log.Number, $elapsed, $log.Files, $log.Warnings
                $log.Reader.Dispose()
                $active.Remove($path)
                $lastEnd = $clock.Elapsed.TotalSeconds
            }
        }
        if ($null -ne $lastEnd -and !$active.Count -and $clock.Elapsed.TotalSeconds - $lastEnd -ge 8) { break }
        Start-Sleep -Milliseconds 100
    }
    if (!$seen.Count) { 'No new Cheetah build observed.' }
    if ($active.Count) { 'Monitor timed out. The build was left running.' }
} finally {
    foreach ($log in $active.Values) { $log.Reader.Dispose() }
}
