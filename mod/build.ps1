# Builds the mod into dist\<game version>: Emulator, Recomp and Luma3DS.
param(
    [string]$DevkitArm = 'C:\devkitPro\devkitARM'
)
$ErrorActionPreference = 'Stop'
$modProfile = [IO.File]::ReadAllText((Join-Path $PSScriptRoot '..\mod.json')) | ConvertFrom-Json
$dist = Join-Path $PSScriptRoot "dist\$($modProfile.gameVersion)"
# Each build starts from an empty folder.
if (Test-Path -LiteralPath $dist) { Remove-Item -LiteralPath $dist -Recurse -Force }
foreach ($platform in 'citra', 'luma') {
    python "$PSScriptRoot\tools\build.py" --devkitarm $DevkitArm --platform $platform --dist $dist `
        --build (Join-Path $PSScriptRoot 'build')
    if ($LASTEXITCODE -ne 0) { throw 'La compilation a echoue.' }
}
