<#
.SYNOPSIS
    Entfernt die temporäre Web-Preview-/Entwicklungs-Infrastruktur nach erfolgreicher
    Windows-Verifikation des nativen ScamScaler-Builds.
.DESCRIPTION
    Löscht ausschließlich Web-Dateien (src, server.ts, package.json, vite.config.ts etc.)
    im Repository-Stammordner. Der Ordner native\ sowie BUILDING.md bleiben vollständig erhalten.
    Standardmäßig wird nur eine Vorschau (Dry-Run) angezeigt. Zum Ausführen -Apply übergeben.
#>
[CmdletBinding()]
param(
    [switch]$Apply
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$RepoRoot = Split-Path $PSScriptRoot -Parent
$Targets = @(
    "src",
    "dist",
    "node_modules",
    "server.ts",
    "index.html",
    "package.json",
    "package-lock.json",
    "bun.lock",
    "vite.config.ts",
    "tsconfig.json",
    "metadata.json",
    ".env.example",
    ".playwright-cli"
)

Write-Host "ScamScaler Web-Preview Cleanup (Stammverzeichnis: $RepoRoot)" -ForegroundColor Cyan
Write-Host "Der native Ordner '$PSScriptRoot' wird NICHT berührt." -ForegroundColor Green
Write-Host ""

foreach ($t in $Targets) {
    $full = Join-Path $RepoRoot $t
    if (Test-Path $full) {
        if ($Apply) {
            Remove-Item -Path $full -Recurse -Force
            Write-Host "  [GELÖSCHT] $t" -ForegroundColor Yellow
        } else {
            Write-Host "  [DRY-RUN] Würde löschen: $t" -ForegroundColor Gray
        }
    }
}

if (-not $Apply) {
    Write-Host ""
    Write-Host "Nichts gelöscht. Führe das Skript nach erfolgreichem Windows-MSI-Test mit '-Apply' aus:" -ForegroundColor Cyan
    Write-Host "  powershell -ExecutionPolicy Bypass -File .\native\cleanup-web-preview.ps1 -Apply" -ForegroundColor White
}
