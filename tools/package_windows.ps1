param([string]$Libraries = "$env:VCPKG_INSTALLATION_ROOT\installed\x64-windows-release\bin")

$ErrorActionPreference = "Stop"
Set-Location (Join-Path $PSScriptRoot "..")
$bin = "build\Release\bin"
$out = "dist\phirap-windows-x64"
$zip = "$out.zip"

Write-Host "Packing $zip"
if (Test-Path $out) { Remove-Item -Recurse -Force $out }
if (Test-Path $zip) { Remove-Item -Force $zip }
New-Item -ItemType Directory -Force -Path $out | Out-Null
Copy-Item "$bin\phirap.exe", "$bin\phirap-whatsapp.exe", "$bin\cacert.pem", "LICENSE" $out
Copy-Item "$Libraries\*.dll" $out

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$studio = & $vswhere -latest -products * -property installationPath
$runtime = Get-ChildItem "$studio\VC\Redist\MSVC\*\x64\Microsoft.VC*.CRT" -Directory | Sort-Object FullName | Select-Object -Last 1
if (-not $runtime) { throw "The Visual C++ runtime was not found." }
Copy-Item "$($runtime.FullName)\*.dll" $out

foreach ($name in "tdjson.dll", "libssl*.dll", "libcrypto*.dll", "libexpat.dll", "vcruntime140.dll") {
  if (-not (Test-Path "$out\$name")) { throw "$name is missing." }
}
Get-ChildItem $out | Format-Table Name, Length
Compress-Archive -Path $out -DestinationPath $zip
Get-Item $zip | Format-Table Name, Length
