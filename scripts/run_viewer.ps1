param([Parameter(Mandatory=$true)][string]$Model, [string]$Backend="r3d", [switch]$Capture)
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "glb_tools.ps1")
try {
    if ($Model.StartsWith("https://", [StringComparison]::OrdinalIgnoreCase)) {
        $Model = Save-WebGLB $Model
    }
    $prepared = Get-PreparedGLB $Model
    Set-Location -LiteralPath $script:EngineRoot
    $viewer = Join-Path $script:EngineRoot "build/bin/$Backend/model_viewer.exe"
    if ($Capture) { & $viewer $prepared --capture } else { & $viewer $prepared }
    exit $LASTEXITCODE
} catch {
    Write-Host "Viewer failed. $($_.Exception.Message)"
    exit 1
}
