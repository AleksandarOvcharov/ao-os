# Builds AO OS and starts it in QEMU. With a second, empty disk: .\run.ps1 run-disk
param([ValidateSet('run', 'run-disk')][string]$Target = 'run')

$env:Path += ";$env:ProgramFiles\Git\usr\bin;C:\MinGW\bin;$env:ProgramFiles\qemu"     # the Makefile needs sh, awk and cp too
foreach ($tool in 'mingw32-make', 'sh', 'x86_64-elf-gcc', 'nasm', 'qemu-system-x86_64') {
    if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) { throw "$tool was not found. See documentation/BUILD.md." }
}
mingw32-make -C $PSScriptRoot -j $env:NUMBER_OF_PROCESSORS $Target
exit $LASTEXITCODE
