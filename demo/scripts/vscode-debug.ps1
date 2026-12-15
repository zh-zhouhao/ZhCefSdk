[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('001_jsapi_demo', '002_bidirectional_demo')]
    [string]$Target
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$demoRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$repositoryRoot = (Resolve-Path -LiteralPath (Join-Path $demoRoot '..')).Path
$sdkRoot = Join-Path $repositoryRoot 'cef-sdk'
$sdkPackageRoot = Join-Path $sdkRoot 'out\package\cef-sdk'

function Invoke-CMake {
    param(
        [Parameter(Mandatory = $true)]
        [string]$WorkingDirectory,

        [Parameter(Mandatory = $true)]
        [string[]]$Arguments
    )

    Push-Location -LiteralPath $WorkingDirectory
    try {
        Write-Host "cmake $($Arguments -join ' ')" -ForegroundColor Cyan
        & cmake @Arguments
        if ($LASTEXITCODE -ne 0) {
            throw "CMake failed with exit code $LASTEXITCODE."
        }
    }
    finally {
        Pop-Location
    }
}

if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    throw 'CMake was not found in PATH. Install CMake 3.25 or later and restart VS Code.'
}

$requiredSdkArtifacts = @(
    (Join-Path $sdkPackageRoot 'share\cef_sdk\cef_sdkConfig.cmake'),
    (Join-Path $sdkPackageRoot 'debug\lib\cef_sdk.lib'),
    (Join-Path $sdkPackageRoot 'debug\bin\cef_sdk.dll')
)
$missingSdkArtifacts = @($requiredSdkArtifacts | Where-Object { -not (Test-Path -LiteralPath $_) })

if ($missingSdkArtifacts.Count -gt 0) {
    Write-Host 'The cef-sdk package is incomplete; building it first...' -ForegroundColor Yellow
    Invoke-CMake -WorkingDirectory $sdkRoot -Arguments @(
        '--workflow', '--preset', 'package-all'
    )
}

# Reconfigure on every F5 so CMakeLists.txt and newly added source files are picked up.
Invoke-CMake -WorkingDirectory $demoRoot -Arguments @(
    '--preset', 'windows-x64'
)
Invoke-CMake -WorkingDirectory $demoRoot -Arguments @(
    '--build', '--preset', 'debug', '--target', $Target, '--parallel'
)

$program = Join-Path $demoRoot "out\build\windows-x64\bin\Debug\$Target\$Target.exe"
if (-not (Test-Path -LiteralPath $program -PathType Leaf)) {
    throw "The build completed but the executable was not found: $program"
}

Write-Host "Debug executable is ready: $program" -ForegroundColor Green
