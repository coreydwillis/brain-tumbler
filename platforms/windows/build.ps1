# Builds platforms/windows/out/Psychonauts_Launcher_<version>_Windows.zip
$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

$product = Get-Content "..\shared\product.json" -Raw | ConvertFrom-Json
$version = $product.version
$outDir = "out\PsychonautsLauncher"

if (Test-Path "out") { Remove-Item -Recurse -Force "out" }
dotnet publish PsychonautsLauncher.csproj -c Release -r win-x64 --self-contained false -o $outDir

# Build 32-bit Windows Direct3D 9 graphics enhancer proxy (psygraphics_d3d9.dll)
$proxySrc = (Resolve-Path "..\..\native\windows\d3d9_proxy.cpp").Path
$proxyDef = (Resolve-Path "..\..\native\windows\d3d9_proxy.def").Path
$nativeOutDir = Join-Path (Resolve-Path $outDir).Path "native"
New-Item -ItemType Directory -Force -Path $nativeOutDir | Out-Null
$proxyDll = Join-Path $nativeOutDir "psygraphics_d3d9.dll"

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vcvars = $null
if (Test-Path $vswhere) {
    $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if ($vsPath) {
        $cand = Join-Path $vsPath "VC\Auxiliary\Build\vcvars32.bat"
        if (Test-Path $cand) { $vcvars = $cand }
    }
}

if ($vcvars) {
    $cmd = "`"$vcvars`" && cl /nologo /O2 /MT /LD /EHsc `"$proxySrc`" /Fe:`"$proxyDll`" /link /DEF:`"$proxyDef`" user32.lib kernel32.lib"
    cmd.exe /c $cmd
    if ($LASTEXITCODE -ne 0 -or !(Test-Path $proxyDll)) {
        throw "Failed to compile psygraphics_d3d9.dll (exit $LASTEXITCODE)"
    }
    # Remove intermediate .obj/.lib/.exp files
    Remove-Item -Force -ErrorAction SilentlyContinue "d3d9_proxy.obj", (Join-Path $nativeOutDir "psygraphics_d3d9.lib"), (Join-Path $nativeOutDir "psygraphics_d3d9.exp")
} else {
    Write-Warning "MSVC x86 toolset not found; skipping psygraphics_d3d9.dll build."
}

Compress-Archive -Path "$outDir\*" -DestinationPath "out\Psychonauts_Launcher_${version}_Windows.zip" -Force
Get-Item "out\*.zip"
