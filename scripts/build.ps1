param([ValidateSet("r3d","raylib")][string]$Backend="r3d", [ValidateSet("box3d","legacy")][string]$Physics="box3d", [switch]$LibOnly)
$ErrorActionPreference="Stop"
Set-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
$root=(Get-Location).Path
# MinGW's generated makefiles split compiler commands when the workspace path
# contains spaces. Reuse an existing SUBST drive for the parent, or make one.
if ($root.Contains(' ')) {
    $parent=Split-Path -Parent $root
    $leaf=Split-Path -Leaf $root
    $drive=$null
    foreach ($line in (& cmd.exe /c subst)) {
        if ($line -match '^([A-Z]):\\: => (.+)$' -and
            [string]::Equals($matches[2].TrimEnd('\\'),$parent.TrimEnd('\\'),[StringComparison]::OrdinalIgnoreCase)) {
            $drive=$matches[1]
            break
        }
    }
    if (!$drive) {
        $used=@((Get-PSDrive -PSProvider FileSystem).Name)
        foreach ($candidate in @('Z','Y','W','V','U','T','S','R','Q','P','O','N','M','L','K','J','I','H','G','F','E')) {
            if ($candidate -notin $used) { $drive=$candidate; break }
        }
        if (!$drive) { throw "No free drive letter is available for a temporary workspace alias." }
        & subst.exe "$drive`:" $parent
        if ($LASTEXITCODE -ne 0) { throw "Could not create a no-space workspace alias." }
    }
    $root="$drive`:\$leaf"
    Set-Location -LiteralPath $root
}
$deps=Join-Path $root ".deps"
function Test-CMakeCacheLocation([string]$buildDir) {
    $cache=Join-Path $buildDir "CMakeCache.txt"
    if (!(Test-Path -LiteralPath $cache)) { return $false }
    $line=(Select-String -LiteralPath $cache -Pattern '^CMAKE_CACHEFILE_DIR:INTERNAL=' | Select-Object -First 1).Line
    if (!$line) { return $false }
    $stored=$line.Substring('CMAKE_CACHEFILE_DIR:INTERNAL='.Length).Replace('/','\').TrimEnd('\')
    $expected=[System.IO.Path]::GetFullPath($buildDir).Replace('/','\').TrimEnd('\')
    return [string]::Equals($stored,$expected,[System.StringComparison]::OrdinalIgnoreCase)
}
$toolbin=Join-Path $deps "gcc/mingw64/bin"
$cc=Join-Path $toolbin "gcc.exe"
$ar=Join-Path $toolbin "ar.exe"
$ray=Join-Path $deps "raylib/raylib-5.5_win64_mingw-w64"
if (!(Test-Path $cc) -or !(Test-Path (Join-Path $ray "include/raylib.h"))) {
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "scripts/setup.ps1")
    if ($LASTEXITCODE -ne 0) { throw "Dependency setup failed." }
}
$env:PATH="$toolbin;$env:PATH"
$include=@("-Iinclude","-I$ray/include")
if ($Physics -eq "box3d") {
    $cmake=Join-Path $toolbin "cmake.exe"
    if (!(Test-Path $cmake)) { $cmake=(Get-Command cmake -ErrorAction Stop).Source }
    $bb=Join-Path $root "build/box3d-native"
    New-Item -ItemType Directory -Force (Join-Path $root "build") | Out-Null
    if (!(Test-CMakeCacheLocation $bb)) {
        $fresh=@(); if (Test-Path "$bb/CMakeCache.txt") { $fresh=@('--fresh') }
        & $cmake @fresh -S vendor/box3d-0.1.0 -B $bb -G "MinGW Makefiles" "-DCMAKE_C_COMPILER=$cc" "-DCMAKE_CXX_COMPILER=$toolbin/g++.exe" "-DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY" "-DCMAKE_BUILD_TYPE=Release" "-DBUILD_SHARED_LIBS=OFF" "-DBOX3D_SAMPLES=OFF" "-DBOX3D_UNIT_TESTS=OFF" "-DBOX3D_DOCS=OFF" *> "$root/build/box3d-config.log"
        if ($LASTEXITCODE -ne 0) { Get-Content "$root/build/box3d-config.log" -Tail 35; throw "Box3D configuration failed." }
    }
    & $cmake --build $bb --target box3d --parallel 4 *> "$root/build/box3d-build.log"
    if ($LASTEXITCODE -ne 0) { Get-Content "$root/build/box3d-build.log" -Tail 45; throw "Box3D build failed." }
    $include+=@("-Ivendor/box3d-0.1.0/include","-DSE_PHYSICS_BOX3D")
    $physicsSource="physics_box3d"
} else { $physicsSource="physics" }
if ($Backend -eq "r3d") {
    $cmake=Join-Path $toolbin "cmake.exe"
    if (!(Test-Path $cmake)) { $cmake=(Get-Command cmake -ErrorAction Stop).Source }
    $python=(Get-Command python -ErrorAction Stop).Source
    $b=Join-Path $root "build/r3d"
    if (!(Test-CMakeCacheLocation $b)) {
        $fresh=@(); if (Test-Path "$b/CMakeCache.txt") { $fresh=@('--fresh') }
        & $cmake @fresh -S vendor/r3d-0.10.0 -B $b -G "MinGW Makefiles" "-DCMAKE_C_COMPILER=$cc" "-DCMAKE_CXX_COMPILER=$toolbin/g++.exe" "-DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY" "-Draylib_DIR=$root/cmake" "-DPYTHON_EXECUTABLE=$python" "-DR3D_SUPPORT_ASSIMP=ON" "-DR3D_ASSIMP_VENDORED=ON" "-DR3D_BUILD_EXAMPLES=OFF" "-DBUILD_SHARED_LIBS=OFF" "-DR3D_SHADOW_MAP_DIRECTIONAL_SIZE=1024" "-DR3D_SHADOW_MAP_SPOT_SIZE=512" "-DR3D_SHADOW_MAP_OMNI_SIZE=512"
        if ($LASTEXITCODE -ne 0) { throw "R3D configuration failed." }
    }
    & $cmake --build $b --parallel 4
    if ($LASTEXITCODE -ne 0) { throw "R3D build failed." }
    $include += "-Ivendor/r3d-0.10.0/include"
}
$variant=$Backend
if ($Physics -eq "legacy") { $variant="$Backend-legacy" }
$obj="build/obj/$variant"; $lib="build/lib/$variant"; $bin="build/bin/$variant"
New-Item -ItemType Directory -Force $obj,$lib,$bin | Out-Null
$objects=@()
$sources=@("world",$physicsSource,"character","scene","component","glb","inspect","agent","animation_object","animation_human","animation_human_skeleton","render_$Backend")
if ($Backend -eq "r3d") { $sources += "animation_human_r3d" }
foreach ($s in $sources) {
    $o="$obj/$s.o"
    & $cc -std=c11 -Wall -Wextra -O2 @include -c "src/$s.c" -o $o
    if ($LASTEXITCODE -ne 0) { throw "Compilation failed: $s" }
    $objects += $o
}
$cxx=Join-Path $toolbin "g++.exe"
$worldOwnerObject="$obj/engine_world.o"
& $cxx -std=c++17 -Wall -Wextra -O2 @include -c "src/engine_world.cpp" -o $worldOwnerObject
if ($LASTEXITCODE -ne 0) { throw "Compilation failed: engine_world.cpp" }
$objects += $worldOwnerObject
& $ar rcs "$lib/libse3.a" @objects
if ($LASTEXITCODE -ne 0) { throw "Archive failed." }
Write-Host "Built SE 5.20 engine library ($Backend / $Physics)."
if ($LibOnly) { exit 0 }
$links=@("-L$lib","-lse3")
if ($Physics -eq "box3d") { $links+=@("-Lbuild/box3d-native/src","-lbox3d") }
if ($Backend -eq "r3d") {
    $links+=@("-Lbuild/r3d/lib","-lr3d")
    if (Test-Path "build/r3d/lib/libassimp.a") { $links+=@("-lassimp","-lzlibstatic","-lstdc++") }
}
$links+=@("-L$ray/lib","-lraylib","-lopengl32","-lgdi32","-lwinmm","-lstdc++","-static")
$targets=@{
    "examples/demo.c"="se3_demo"; "tests/test.c"="se3_test"; "tests/asset_test.c"="asset_test";
    "examples/showcase.c"="se3_showcase"; "examples/fps_courtyard.c"="fps_courtyard";
    "examples/physics_lab.c"="physics_lab"; "examples/render_lab.c"="render_lab";
    "examples/asset_lab.c"="asset_lab"; "examples/render_gallery.c"="render_gallery"; "examples/render_explorer.c"="render_explorer";
    "examples/quickstart.c"="quickstart"; "examples/render_benchmark.c"="render_benchmark";
    "examples/model_viewer.c"="model_viewer"; "tests/render_parity.c"="render_parity"
    "tests/physics_integration.c"="physics_integration"; "tests/physics_quality.c"="physics_quality"; "tests/inspect_test.c"="inspect_test"; "examples/physics_benchmark.c"="physics_benchmark"
    "examples/physics_showcase.c"="physics_showcase"; "tests/animation_test.c"="animation_test"; "tests/human_skeleton_test.c"="human_skeleton_test"; "tests/retarget_test.c"="retarget_test"; "examples/human_animation.c"="human_animation"; "examples/animation_preview.c"="animation_preview"; "examples/run_glb_animation.c"="run_glb_animation"; "examples/animation_engine_showcase.c"="animation_engine_showcase"; "examples/se_editor.c"="se_editor"; "examples/ibl_probe_showcase.c"="ibl_probe_showcase"
}
if ($Backend -eq "raylib") {
    foreach ($r3dOnly in @("tests/retarget_test.c","examples/human_animation.c","examples/animation_preview.c","examples/run_glb_animation.c","examples/animation_engine_showcase.c")) {
        $targets.Remove($r3dOnly)
    }
}
foreach ($source in $targets.Keys) {
    & $cc "-specs=scripts/windows.specs" -std=c11 -Wall -Wextra -O2 @include $source @links -o "$bin/$($targets[$source]).exe"
    if ($LASTEXITCODE -ne 0) { throw "Link failed: $source" }
}
Write-Host "Executables: $bin"

