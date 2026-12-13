# Publishes UExplorer.Host (CUE4Parse + UExplorer exporter) into this plugin so the editor can load it in-process.
# Usage (from anywhere):  powershell -ExecutionPolicy Bypass -File Build-UExplorerHost.ps1 -RepoRoot "C:\path\to\UExplorer repo"
param(
    [Parameter(Mandatory = $true)][string]$RepoRoot,
    [string]$Configuration = "Release"
)
$ErrorActionPreference = "Stop"
$pluginDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$outDir = Join-Path $pluginDir "Binaries\ThirdParty\UExplorerHost"
$proj = Join-Path $RepoRoot "Main\UExplorer.Host\UExplorer.Host.csproj"
if (-not (Test-Path $proj)) { throw "UExplorer.Host.csproj not found at $proj" }
# the editor locks the loaded assemblies: close Unreal before re-publishing
dotnet publish $proj -c $Configuration -o $outDir
if ($LASTEXITCODE -ne 0) { throw "dotnet publish failed" }
Write-Host "UExplorer.Host published to $outDir"
