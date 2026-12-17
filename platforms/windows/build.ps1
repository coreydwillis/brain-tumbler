# Builds platforms/windows/out/Psychonauts_Launcher_<version>_Windows.zip
$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

$product = Get-Content "..\shared\product.json" -Raw | ConvertFrom-Json
$version = $product.version
$outDir = "out\PsychonautsLauncher"

if (Test-Path "out") { Remove-Item -Recurse -Force "out" }
dotnet publish PsychonautsLauncher.csproj -c Release -r win-x64 --self-contained false -o $outDir

Copy-Item -Recurse "..\..\psychonauts_launcher" "$outDir\core\psychonauts_launcher"
Compress-Archive -Path "$outDir\*" -DestinationPath "out\Psychonauts_Launcher_${version}_Windows.zip" -Force
Get-Item "out\*.zip"
