param([string]$Ktx2="")
$ErrorActionPreference="Stop"
. (Join-Path $PSScriptRoot "glb_tools.ps1")
try {
    $node=Initialize-GLBTools
    $argsList=@((Join-Path $script:ToolRoot "test.mjs"), (Join-Path $script:EngineRoot "build/glb-tests"))
    if ($Ktx2) { $argsList+=(Resolve-Path -LiteralPath $Ktx2).Path }
    & $node @argsList
    exit $LASTEXITCODE
} catch {
    Write-Host "GLB tests failed. $($_.Exception.Message)"
    exit 1
}
