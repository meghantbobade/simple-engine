$ErrorActionPreference = "Stop"
# Batch launchers can inherit a PowerShell 7 module path when run from pwsh.
$env:PSModulePath = (Join-Path $PSHOME "Modules") + [IO.Path]::PathSeparator + $env:PSModulePath
$script:EngineRoot = Split-Path -Parent $PSScriptRoot
$script:ToolRoot = Join-Path $script:EngineRoot "tools/glb"

function Initialize-GLBTools {
    $node = (Get-Command node.exe -ErrorAction Stop).Source
    $version = & $node --version
    $parts = $version.TrimStart('v').Split('.')
    if ($LASTEXITCODE -ne 0 -or [int]$parts[0] -lt 20 -or
        ([int]$parts[0] -eq 20 -and [int]$parts[1] -lt 9)) {
        throw "GLB preparation requires Node.js 20.9 or newer."
    }
    if (!(Test-Path (Join-Path $script:ToolRoot "node_modules/@gltf-transform/core"))) {
        $npm = (Get-Command npm.cmd -ErrorAction Stop).Source
        Write-Host "Installing the pinned GLB preparation dependencies..."
        & $npm ci --prefix $script:ToolRoot | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "GLB dependency installation failed." }
    }
    return $node
}

function Save-WebGLB([string]$Url) {
    $uri = [Uri]$Url
    if ($uri.Scheme -ne "https") { throw "Use an HTTPS link to a GLB file." }
    Add-Type -AssemblyName System.Net.Http
    $cache = Join-Path $script:EngineRoot "build/web-models"
    New-Item -ItemType Directory -Force $cache | Out-Null
    $temp = Join-Path $cache ([Guid]::NewGuid().ToString("N") + ".tmp")
    $client = [Net.Http.HttpClient]::new()
    $response = $null; $inputStream = $null; $outputStream = $null
    try {
        Write-Host "Downloading GLB..."
        $response = $client.GetAsync($uri, [Net.Http.HttpCompletionOption]::ResponseHeadersRead).GetAwaiter().GetResult()
        $response.EnsureSuccessStatusCode() | Out-Null
        $limit = 256MB
        if ($response.Content.Headers.ContentLength -gt $limit) { throw "Download exceeds 256 MiB." }
        $inputStream = $response.Content.ReadAsStreamAsync().GetAwaiter().GetResult()
        $outputStream = [IO.File]::Create($temp)
        $buffer = New-Object byte[] 65536
        $total = 0L
        while (($count = $inputStream.Read($buffer, 0, $buffer.Length)) -gt 0) {
            $total += $count
            if ($total -gt $limit) { throw "Download exceeds 256 MiB." }
            $outputStream.Write($buffer, 0, $count)
        }
        $outputStream.Dispose(); $outputStream = $null
        $hash = (Get-FileHash -LiteralPath $temp -Algorithm SHA256).Hash
        $destination = Join-Path $cache "$hash.glb"
        if (!(Test-Path -LiteralPath $destination)) { Move-Item -LiteralPath $temp -Destination $destination }
        return $destination
    } finally {
        if ($outputStream) { $outputStream.Dispose() }
        if ($inputStream) { $inputStream.Dispose() }
        if ($response) { $response.Dispose() }
        $client.Dispose()
        if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp }
    }
}

function Get-PreparedGLB([string]$Source) {
    $sourcePath = (Resolve-Path -LiteralPath $Source).Path
    $node = Initialize-GLBTools
    $key = (Get-FileHash -LiteralPath $sourcePath -Algorithm SHA256).Hash
    foreach ($file in @("prepare.mjs", "package-lock.json")) {
        $key += (Get-FileHash -LiteralPath (Join-Path $script:ToolRoot $file) -Algorithm SHA256).Hash
    }
    # Include local external resources in the cache key when present.
    $stream = [IO.File]::OpenRead($sourcePath)
    $reader = [IO.BinaryReader]::new($stream)
    try {
        $header = $reader.ReadBytes(12)
        if ($header.Length -ne 12 -or [Text.Encoding]::ASCII.GetString($header,0,4) -ne "glTF") {
            throw "Expected a GLB file."
        }
        $jsonSize = $reader.ReadUInt32()
        $kind = [Text.Encoding]::ASCII.GetString($reader.ReadBytes(4))
        if ($kind -ne "JSON" -or $jsonSize -gt 67108864) { throw "Invalid GLB JSON chunk." }
        $json = [Text.Encoding]::UTF8.GetString($reader.ReadBytes([int]$jsonSize)) | ConvertFrom-Json
    } finally { $reader.Dispose(); $stream.Dispose() }
    foreach ($resource in @($json.images) + @($json.buffers)) {
        if (!$resource -or !$resource.uri -or $resource.uri.StartsWith("data:")) { continue }
        if ($resource.uri -match '^[a-zA-Z][a-zA-Z0-9+.-]*:') { throw "Remote resource URIs are unsupported." }
        $local = Join-Path (Split-Path -Parent $sourcePath) ([Uri]::UnescapeDataString($resource.uri))
        $key += (Get-FileHash -LiteralPath $local -Algorithm SHA256).Hash
    }
    $sha = [Security.Cryptography.SHA256]::Create()
    try { $hash = [BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($key))).Replace("-","") }
    finally { $sha.Dispose() }
    $cache = Join-Path $script:EngineRoot "build/glb-cache"
    New-Item -ItemType Directory -Force $cache | Out-Null
    $output = Join-Path $cache "$hash.glb"
    if (!(Test-Path -LiteralPath $output)) {
        $temp = Join-Path $cache ([Guid]::NewGuid().ToString("N") + ".glb")
        try {
            & $node (Join-Path $script:ToolRoot "prepare.mjs") $sourcePath $temp | Out-Host
            if ($LASTEXITCODE -ne 0) { throw "GLB preparation failed. See the message above." }
            Move-Item -LiteralPath $temp -Destination $output
        } finally {
            if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp }
        }
    }
    return $output
}
