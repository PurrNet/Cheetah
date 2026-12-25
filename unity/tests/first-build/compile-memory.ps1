# Replay the Windows editor compile for generated task and event definitions, one file at a time.
# Pass the Physics test copy (after run.mjs --only build), a local purr install and a scratch folder.
param(
    [Parameter(Mandatory)] [string] $Project,
    [Parameter(Mandatory)] [string] $Install,
    [Parameter(Mandatory)] [string] $Work,
    [string] $Functions = 'task_Box3D_(StartAtTransform|StaticAtTransform|FollowTransform)|dispatch_EarlySpawned',
    [switch] $WithoutAssignmentTracking
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath $Install).Path.Replace('\','/')
$gen = (Resolve-Path -LiteralPath "$Project/Library/Purr/gen").Path.Replace('\','/')
$dir = (New-Item -ItemType Directory -Force -Path $Work).FullName
$clang = (Get-Command clang.exe).Source
& $clang --version | Select-Object -First 1
# Part numbers change when the compiler repartitions generated C. Ignore forward declarations.
$pattern = "void (?:purr_split_)*purr_(?:$Functions)\([^;\r\n]*\)\r?\n\{"
$files = Get-ChildItem -LiteralPath $gen -Filter '*.c' | Where-Object {
    [IO.File]::ReadAllText($_.FullName) -cmatch $pattern
}
if (!$files) { throw "No generated functions matched $Functions in $gen" }
foreach ($file in $files) {
    $out = Join-Path $dir $file.BaseName
    $flags = @('-c', $file.FullName, '-o', "$out.o", "-I$root/include", "-I$gen",
        '--target=x86_64-w64-windows-gnu', "--sysroot=$root/mingw/sysroot",
        '-std=c17', '-fno-fast-math', '-ffp-contract=off', '-w', '-O2', '-g', '-gcodeview',
        "-ftime-trace=$out.json", '-ftime-trace-granularity=10000')
    if ($WithoutAssignmentTracking) { $flags += @('-Xclang', '-fexperimental-assignment-tracking=disabled') }
    $arguments = $flags | ForEach-Object { '"' + $_ + '"' }
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $proc = Start-Process -FilePath $clang -ArgumentList $arguments -WindowStyle Hidden -PassThru -RedirectStandardError "$out.log"
    $peak = 0L
    $samples = @()
    while (!$proc.WaitForExit(50)) {
        $proc.Refresh()
        $peak = [Math]::Max($peak, $proc.PeakWorkingSet64)
        $samples += '{0},{1}' -f $clock.ElapsedMilliseconds, $proc.WorkingSet64
    }
    $clock.Stop()
    $proc.WaitForExit()
    if ($proc.ExitCode -ne 0) { throw (Get-Content -LiteralPath "$out.log" -Raw) }
    $proc.Dispose()
    @('ms,workingSetBytes') + $samples | Set-Content -LiteralPath "$out.csv"
    '{0}  {1} bytes  {2:N2} s  peak {3:N1} MiB' -f $file.Name, $file.Length, $clock.Elapsed.TotalSeconds, ($peak / 1MB)
    $events = (Get-Content -LiteralPath "$out.json" -Raw | ConvertFrom-Json).traceEvents
    $events | Where-Object { $_.name -in 'OptFunction','RunPass' } |
        Sort-Object dur -Descending | Select-Object -First 5 |
        ForEach-Object { '  {0:N0} ms  {1}' -f ($_.dur / 1000), $_.args.detail }
}
