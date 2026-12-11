param(
    [string] $Compiler = 'g++',
    [string] $OutDir
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (!$OutDir) { $OutDir = Join-Path $root 'bin/Release' }
$compilerPath = (Get-Command $Compiler -CommandType Application).Source
$target = & $compilerPath -dumpmachine
if ($LASTEXITCODE -ne 0 -or $target -notlike 'x86_64-w64-mingw32*') {
    throw 'The Windows x64 build requires a MinGW-w64 x86_64 compiler.'
}
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$out = Join-Path (Resolve-Path $OutDir).Path 'DocStorage.exe'
$options = @('-std=c++17', '-O2', '-s', '-static', '-mwindows',
    (Join-Path $root 'main.cpp'), '-o', $out, '-lcomctl32', '-lcomdlg32', '-lgdi32', '-lshell32')
& $compilerPath @options
if ($LASTEXITCODE -ne 0) { throw "MinGW build failed ($LASTEXITCODE)." }
Write-Output $out
