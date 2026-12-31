[CmdletBinding()]
param(
    [switch]$Tests,
    [string]$Metamod,
    [string]$Zig
)

$ErrorActionPreference = 'Stop'

if (-not $Zig) {
    $Zig = Join-Path $PSScriptRoot 'build\zig15\ziglang\zig.exe'
}

$previousCache = $env:ZIG_GLOBAL_CACHE_DIR
Push-Location $PSScriptRoot
try {
    $env:ZIG_GLOBAL_CACHE_DIR = "$PWD\build\zig-cache15"
    $out = 'build/linux-x86'
    New-Item -ItemType Directory -Force -Path "$out/addons" | Out-Null
    $flags = @('c++','-target','x86-linux-gnu.2.15','-std=c++17','-O2','-s','-D_FILE_OFFSET_BITS=64')
    $shared = @('-fPIC','-shared','-fvisibility=hidden','-Wl,--version-script=sourcecode/linux.map')
    & $Zig @flags @shared -o "$out/addons/mmlauncher.so" sourcecode/mmlauncher.cpp sourcecode/linux_loader.cpp sourcecode/vdfparser.cpp -ldl
    if ($LASTEXITCODE) { throw "Linux build failed $LASTEXITCODE" }
    Copy-Item sourcecode/mmlauncher.vdf -Destination "$out/addons"
    if ($Tests -or $Metamod) {
        & $Zig @flags tests/linux_host.cpp -o "$out/host" -ldl
        if ($LASTEXITCODE) { throw 'Host build failed' }
        & $Zig @flags -fPIC -shared -DTEST_PLUGIN tests/linux_host.cpp -o "$out/plugin.so"
        if ($LASTEXITCODE) { throw 'Fixture build failed' }
    }
    if ($Metamod) {
        # Only the VSP loader is needed for the ownership test.
        $defines = @('-DLINUX','-D_LINUX','-DPOSIX','-Dstricmp=strcasecmp','-D_stricmp=strcasecmp',
                     '-DLIB_PREFIX=""','-DLIB_SUFFIX=".so"')
        $sources = 'loader','serverplugin','gamedll','utility' | ForEach-Object { "$Metamod/loader/$_.cpp" }
        & $Zig @flags @shared @defines "-I$Metamod/core/sourcehook" @sources -o "$out/server.so" -ldl
        if ($LASTEXITCODE) { throw 'Metamod test loader build failed' }
    }
} finally {
    $env:ZIG_GLOBAL_CACHE_DIR = $previousCache
    Pop-Location
}
