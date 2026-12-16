param(
    [string] $Exe,
    [string] $Catalog,
    [switch] $Benchmark
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (!$Exe) { $Exe = Join-Path $root 'bin/Release/DocStorage.exe' }
if (!$Catalog) { $Catalog = Join-Path $root 'data/fhwa-fp24.csv' }
$exePath = (Resolve-Path -LiteralPath $Exe).Path
if (!$Benchmark) { $catalogPath = (Resolve-Path -LiteralPath $Catalog).Path }
$work = Join-Path ([System.IO.Path]::GetTempPath()) ('docstorage-check-' + [guid]::NewGuid().ToString('N'))
$scratch = Join-Path $work 'registry'
New-Item -ItemType Directory -Path $scratch -Force | Out-Null
$stdout = Join-Path $work 'out.log'
$stderr = Join-Path $work 'err.log'
$launch = @{
    FilePath = $exePath
    ArgumentList = if ($Benchmark) { '--benchmark "{0}"' -f $scratch }
                   else { '--self-test "{0}" "{1}"' -f $catalogPath, $scratch }
    WindowStyle = 'Hidden'
    PassThru = $true
    Wait = $true
    RedirectStandardOutput = $stdout
    RedirectStandardError = $stderr
}
$process = Start-Process @launch
Get-Content -LiteralPath $stdout
if ($process.ExitCode -ne 0) {
    $details = Get-Content -LiteralPath $stderr -Raw
    throw "Registry verification failed ($($process.ExitCode)). $details Logs: $work"
}
Write-Output "Registry verification passed. Logs and scratch files: $work"
