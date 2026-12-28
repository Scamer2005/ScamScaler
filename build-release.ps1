param(
    [string]$QtDir = "",
    [switch]$BuildBootstrapper,
    [switch]$InstallTest,
    [switch]$Clean,
    [switch]$UseVcpkg
)
& (Join-Path $PSScriptRoot "native\build-release.ps1") @PSBoundParameters
exit $LASTEXITCODE
