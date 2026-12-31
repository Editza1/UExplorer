$ErrorActionPreference = "Stop"
$msvc = "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\MSVC\14.44.35207"
$sdkInc = "C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0"
$sdkLib = "C:\Program Files (x86)\Windows Kits\10\Lib\10.0.26100.0"
$env:INCLUDE = "$msvc\include;$sdkInc\ucrt;$sdkInc\um;$sdkInc\shared"
$env:LIB = "$msvc\lib\x64;$sdkLib\ucrt\x64;$sdkLib\um\x64"
$hl = $PSScriptRoot
$mainDir = Split-Path (Split-Path $hl -Parent) -Parent
$priv = Join-Path $mainDir "UnrealPlugin\UExplorer\Source\UExplorer\Private"
$pub = Join-Path $mainDir "UnrealPlugin\UExplorer\Source\UExplorer\Public"
$objDir = Join-Path $env:TEMP "uexplorer_verify_obj\"
New-Item -ItemType Directory -Force -Path $objDir | Out-Null
$sources = @("$hl\VerifyMain.cpp", "$priv\UExplorerShaderTranslator.cpp", "$priv\UExplorerShaderReport.cpp")
& "$msvc\bin\Hostx64\x64\cl.exe" /nologo /EHsc /std:c++20 /O2 /DUEXPLORER_HEADLESS=1 /DWITH_EDITOR=1 /I"$hl" /I"$pub" /Fe:"$hl\verify_translator.exe" /Fo:"$objDir" @sources
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Write-Host "BUILD_OK: $hl\verify_translator.exe"
