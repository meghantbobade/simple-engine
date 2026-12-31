$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
$deps = Join-Path (Get-Location).Path '.deps'
New-Item -ItemType Directory -Force -Path $deps | Out-Null

function Get-VerifiedArchive([string]$Url, [string]$Path, [string]$Hash) {
    if (-not (Test-Path -LiteralPath $Path) -or
        (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash -ne $Hash) {
        Write-Host "Downloading $Url"
        Invoke-WebRequest -UseBasicParsing -Uri $Url -OutFile $Path
    }
    if ((Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash -ne $Hash) {
        throw "Checksum mismatch for $Path"
    }
}
$raylib = Join-Path $deps 'raylib/raylib-5.5_win64_mingw-w64'
if (-not (Test-Path -LiteralPath (Join-Path $raylib 'include/raylib.h')) -or
    -not (Test-Path -LiteralPath (Join-Path $raylib 'lib/libraylib.a'))) {
    $archive = Join-Path $deps 'raylib.zip'
    Get-VerifiedArchive 'https://github.com/raysan5/raylib/releases/download/5.5/raylib-5.5_win64_mingw-w64.zip' $archive 'FE8FEDA1B92FC02826E2D19C631D648FD0563B93B144893FE18140E9FE4FB6FD'
    Expand-Archive -LiteralPath $archive -DestinationPath (Join-Path $deps 'raylib') -Force
}
$localGcc = Join-Path $deps 'gcc/mingw64/bin/gcc.exe'
if (-not (Test-Path -LiteralPath $localGcc) -and -not (Get-Command gcc -ErrorAction SilentlyContinue)) {
    $archive = Join-Path $deps 'gcc.zip'
    $url = 'https://github.com/brechtsanders/winlibs_mingw/releases/download/16.2.0posix-23.1.3-14.0.0-ucrt-r3/winlibs-x86_64-posix-seh-gcc-16.2.0-mingw-w64ucrt-14.0.0-r3.zip'
    Get-VerifiedArchive $url $archive '3C69305081E4A647144339A936244FCF7D3D9E558319E1AD7BE2CD2886D4B6A1'
    $destination = Join-Path $deps 'gcc'
    New-Item -ItemType Directory -Force -Path $destination | Out-Null
    & tar -xf $archive -C $destination
    if ($LASTEXITCODE -ne 0) { throw 'Could not extract GCC. Windows tar is required.' }
}


