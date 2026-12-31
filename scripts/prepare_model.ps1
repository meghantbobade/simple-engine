param([Parameter(Mandatory=$true)][string]$Source,
      [Parameter(Mandatory=$true)][string]$Output,
      [int]$MaxTexture=2048)
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "glb_tools.ps1")
try {
    $node = Initialize-GLBTools
    & $node (Join-Path $script:ToolRoot "prepare.mjs") $Source $Output --max-texture $MaxTexture
    exit $LASTEXITCODE
} catch {
    Write-Host "Preparation failed. $($_.Exception.Message)"
    exit 1
}
