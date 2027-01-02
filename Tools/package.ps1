# Makes Saved\Package\SkyCombat.zip, the version to give to players. Close the editor first.
#   powershell -ExecutionPolicy Bypass -File Tools\package.ps1 [-Engine <folder of UE_5.9>]
param([string]$Engine = "$env:USERPROFILE\Epic Games\UE_5.9")
$R = Split-Path $PSScriptRoot
$uat = "$Engine\Engine\Build\BatchFiles\RunUAT.bat"
Set-Location $R
New-Item -ItemType Directory Saved\Package -Force | Out-Null
Remove-Item Saved\Package\Windows, Saved\Package\dist, Saved\Package\SkyCombat.zip -Recurse -Force -ErrorAction SilentlyContinue
& $uat BuildCookRun "-project=$R\SkyCombat.uproject" -noP4 -utf8output -platform=Win64 -clientconfig=Shipping -build -cook "-map=/Game/Maps/SkyTest" -stage -pak -prereqs -nodebuginfo -archive "-archivedirectory=$R\Saved\Package" -unattended | Out-File "$R\Saved\Package\uat.log" -Encoding utf8
if ($LASTEXITCODE -ne 0) { "Failed, see Saved\Package\uat.log"; exit 1 }
New-Item -ItemType Directory Saved\Package\dist | Out-Null
Move-Item Saved\Package\Windows Saved\Package\dist\SkyCombat
$D = "$R\Saved\Package\dist\SkyCombat"
Remove-Item "$D\Manifest_*.txt", "$D\Engine\Extras\GPUDumpViewer", "$D\Engine\Extras\Redist\en-us\vc_redist.arm64.exe", "$D\Engine\Binaries\ThirdParty\Vulkan" -Recurse -Force -ErrorAction SilentlyContinue
Get-ChildItem $D -Recurse -Include *.pdb, d3d12SDKLayers.dll | Remove-Item -Force
Copy-Item Tools\package_readme.txt "$D\README.txt"
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::CreateFromDirectory($D, "$R\Saved\Package\SkyCombat.zip", 'Optimal', $true)
"zip {0:N0} MB" -f ((Get-Item Saved\Package\SkyCombat.zip).Length/1MB)
