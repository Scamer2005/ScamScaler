<#
.SYNOPSIS
    Fetches official upstream human-made open-source dependencies for ScamScaler:
      - chiaki-ng (libchiaki, AGPL-3.0) for native PS5 Remote Play
      - AMD FidelityFX FSR 1.0 headers (MIT) for official EASU/RCAS upscaling
      - rife-ncnn-vulkan model weights (MIT) for Vulkan Frame Generation
.USAGE
    powershell -ExecutionPolicy Bypass -File .\native\scripts\fetch-third-party.ps1
#>

[CmdletBinding()]
param(
    [switch]$SkipChiaki,
    [switch]$SkipFsr1,
    [switch]$SkipRife
)

$ErrorActionPreference = "Stop"
$NativeRoot = Resolve-Path (Join-Path $PSScriptRoot "..")
$ThirdParty = Join-Path $NativeRoot "third_party"
$ModelsDir  = Join-Path $NativeRoot "resources\models"

New-Item -ItemType Directory -Force -Path $ThirdParty | Out-Null
New-Item -ItemType Directory -Force -Path $ModelsDir  | Out-Null

function Assert-Tool($name) {
    if (-not (Get-Command $name -ErrorAction SilentlyContinue)) {
        throw "Required tool '$name' was not found in PATH."
    }
}

# 1. chiaki-ng (libchiaki, AGPL-3.0)
if (-not $SkipChiaki) {
    $chiakiDir = Join-Path $ThirdParty "chiaki-ng"
    if (Test-Path (Join-Path $chiakiDir "CMakeLists.txt")) {
        Write-Host "[OK] chiaki-ng already present: $chiakiDir" -ForegroundColor Green
    } else {
        Assert-Tool "git"
        Write-Host "[1/3] Cloning chiaki-ng (official PS5 Remote Play library)..." -ForegroundColor Cyan
        git clone --depth 1 --recurse-submodules --shallow-submodules https://github.com/chiaki-ng/chiaki-ng.git $chiakiDir
        Write-Host "[OK] chiaki-ng cloned." -ForegroundColor Green
    }
    $patchScript = Join-Path $PSScriptRoot "patch-chiaki-msvc.ps1"
    if (Test-Path $patchScript) {
        & $patchScript -ChiakiDir $chiakiDir
    }
}

# 2. AMD FidelityFX FSR 1.0 (official MIT headers)
if (-not $SkipFsr1) {
    $fsrDir = Join-Path $ThirdParty "fsr1"
    New-Item -ItemType Directory -Force -Path $fsrDir | Out-Null
    $baseUrl = "https://raw.githubusercontent.com/GPUOpen-Effects/FidelityFX-FSR/master/ffx-fsr"
    foreach ($f in @("ffx_a.h", "ffx_fsr1.h")) {
        $dst = Join-Path $fsrDir $f
        if (Test-Path $dst) {
            Write-Host "[OK] FSR 1.0 header already present: $f" -ForegroundColor Green
        } else {
            Write-Host "[2/3] Downloading official AMD FidelityFX header: $f..." -ForegroundColor Cyan
            Invoke-WebRequest -Uri "$baseUrl/$f" -OutFile $dst -UseBasicParsing
            Write-Host "[OK] Downloaded $f" -ForegroundColor Green
        }
    }
}

# 3. rife-ncnn-vulkan (official release bundle with rife-v4.6 weights)
if (-not $SkipRife) {
    $rifeOut = Join-Path $ModelsDir "rife-v4.6"
    if (Test-Path (Join-Path $rifeOut "flownet.bin")) {
        Write-Host "[OK] rife-v4.6 model already present: $rifeOut" -ForegroundColor Green
    } else {
        Write-Host "[3/3] Checking latest official rife-ncnn-vulkan release..." -ForegroundColor Cyan
        $rel = Invoke-RestMethod -Uri "https://api.github.com/repos/nihui/rife-ncnn-vulkan/releases/latest" -Headers @{ "User-Agent" = "ScamScaler-Setup" }
        $asset = $rel.assets | Where-Object { $_.name -match "windows\.zip$" } | Select-Object -First 1
        if (-not $asset) {
            throw "No Windows release zip found in nihui/rife-ncnn-vulkan."
        }
        $zipPath = Join-Path $env:TEMP $asset.name
        $tmpDir  = Join-Path $env:TEMP "scamscaler_rife_extract"
        if (Test-Path $tmpDir) { Remove-Item -Recurse -Force $tmpDir }
        Invoke-WebRequest -Uri $asset.browser_download_url -OutFile $zipPath -UseBasicParsing
        Expand-Archive -Path $zipPath -DestinationPath $tmpDir -Force
        $foundModel = Get-ChildItem -Path $tmpDir -Recurse -Directory -Filter "rife-v4.6" | Select-Object -First 1
        if (-not $foundModel) {
            $foundModel = Get-ChildItem -Path $tmpDir -Recurse -Directory -Filter "rife*" | Select-Object -First 1
        }
        if ($foundModel) {
            Copy-Item -Path $foundModel.FullName -Destination $rifeOut -Recurse -Force
            Write-Host "[OK] Installed model weights to $rifeOut" -ForegroundColor Green
        } else {
            Write-Host "[WARN] Model folder not found inside archive. Check $tmpDir manually." -ForegroundColor Yellow
        }
        Remove-Item -Force -ErrorAction SilentlyContinue $zipPath
        Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $tmpDir
    }
}

Write-Host ""
Write-Host "Done. Rebuild ScamScaler with:" -ForegroundColor Green
Write-Host "  powershell -ExecutionPolicy Bypass -File .\native\build-release.ps1 -UseVcpkg" -ForegroundColor White
