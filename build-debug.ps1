param(
    [string]$QtDir = "",
    [switch]$Run
)
& (Join-Path $PSScriptRoot "native\build-debug.ps1") @PSBoundParameters
exit $LASTEXITCODE
