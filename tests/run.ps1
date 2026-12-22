# Run from x86 Developer PowerShell after building the solution.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string] $Xenbase,
    [ValidateSet('Debug', 'Release')][string] $Configuration = 'Release'
)

$ErrorActionPreference = 'Stop'
$source = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot 'host.cpp')).Path
$fixture = (Resolve-Path -LiteralPath $Xenbase).Path
$fixtureDll = Join-Path $fixture 'addons\metamod\bin\server.dll'
$fixtureVdf = Join-Path $fixture 'addons\metamod.vdf'
$build = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\build')).Path
$package = Join-Path $build "$Configuration\addons"
$testRoot = Join-Path $build ('test-' + [guid]::NewGuid().ToString('N'))
$catalog = Join-Path $testRoot 'steamapps\workshop\content\362890'
$item = Join-Path $catalog '123456\xenbase'
$descriptor = Join-Path $item 'addons\metamod.vdf'
$library = Join-Path $item 'addons\metamod\bin\server.dll'
$mod = Join-Path $testRoot 'steamapps\common\Black Mesa\Мод 100%'
$workshopMod = Join-Path $catalog '3037744307\blackops'
$utf8 = [Text.UTF8Encoding]::new($false)

function Test-LauncherCase {
    param([string]$Name, [string]$Expected, [string]$Pattern, [string]$ModPath = $mod)
    $launcher = Join-Path $ModPath 'addons\mmlauncher.dll'
    $output = & .\host.exe $launcher $Expected | Out-String
    $code = $LASTEXITCODE
    $wanted = if ($Pattern) { 90 } else { 0 }
    if ($code -ne $wanted -or ($Pattern -and $output -notmatch $Pattern)) {
        throw "$Name failed (exit $code) $output"
    }
    Write-Output "PASS $Name"
}

function Set-TestDescriptor {
    param([string]$Text)
    [IO.File]::WriteAllText($descriptor, $Text, $utf8)
}

New-Item -ItemType Directory -Path $testRoot | Out-Null
Push-Location -LiteralPath $testRoot
try {
    & cl.exe /nologo /W4 /MT /EHsc /utf-8 /O2 /DTEST_TIER0 /LD $source /Fe:tier0.dll
    if ($LASTEXITCODE) { throw 'Test tier0 compilation failed' }
    Copy-Item -LiteralPath tier0.dll -Destination server.dll
    & cl.exe /nologo /W4 /MT /EHsc /utf-8 /O2 /DTEST_PLUGIN /LD $source /Fe:callbacks.dll
    if ($LASTEXITCODE) { throw 'Test plugin compilation failed' }
    & cl.exe /nologo /W4 /MT /EHsc /utf-8 /O2 $source /Fe:host.exe
    if ($LASTEXITCODE) { throw 'Test host compilation failed' }

    foreach ($target in @($mod, $workshopMod)) {
        New-Item -ItemType Directory -Path $target -Force | Out-Null
        Copy-Item -LiteralPath $package -Destination $target -Recurse
    }

    Test-LauncherCase 'Empty catalog' $library 'Missing Xenbase from the Workshop catalog'
    Copy-Item -LiteralPath $fixtureVdf -Destination (Join-Path $mod 'addons')
    Test-LauncherCase 'Local VDF without Xenbase' 'local'
    Remove-Item -LiteralPath (Join-Path $mod 'addons\metamod.vdf')

    New-Item -ItemType Directory -Path (Split-Path $library) -Force | Out-Null
    Test-LauncherCase 'Missing VDF' $library 'Missing: addons\\metamod.vdf'
    Copy-Item -LiteralPath $fixtureVdf -Destination $descriptor
    Test-LauncherCase 'Missing DLL' $library '(?s)Missing: addons\\metamod\\bin\\server.dll.*Windows Error 2:'
    [IO.File]::WriteAllBytes($library, [byte[]](1,2,3))
    Test-LauncherCase 'Invalid DLL' $library 'Windows Error 193:'
    Copy-Item -LiteralPath tier0.dll -Destination $library -Force
    Test-LauncherCase 'Missing export' $library '(?s)Missing CreateInterface.*Windows Error 127:'
    Copy-Item -LiteralPath $fixtureDll -Destination $library -Force
    Test-LauncherCase 'Local mod, Unicode path, percent sign' $library
    Test-LauncherCase 'Workshop mod' $library '' $workshopMod
    Copy-Item -LiteralPath callbacks.dll -Destination (Split-Path $library)
    Set-TestDescriptor 'Plugin { file "addons/metamod/bin/callbacks" }'
    Test-LauncherCase '003 -> 002 -> 001 and direct Load/Unload' 'callbacks'
    Copy-Item -LiteralPath $fixtureVdf -Destination $descriptor -Force

    # Broken and unrelated items must not shadow a valid descriptor.
    New-Item -ItemType Directory -Path (Join-Path $catalog '100\xenbase') -Force | Out-Null
    New-Item -ItemType Directory -Path (Join-Path $catalog '101\addons') -Force | Out-Null
    Copy-Item -LiteralPath $fixtureVdf -Destination (Join-Path $catalog '101\addons')
    Test-LauncherCase 'Skip incomplete or unrelated item' $library

    Set-TestDescriptor ([char]0xFEFF + '// test' + [Environment]::NewLine +
        'pLuGiN { info { file decoy } FiLe addons\metamod\bin\server.dll } // tail')
    Test-LauncherCase 'BOM, comments, bare tokens, nested block, explicit extension' $library
    $alternate = Join-Path $item 'addons\metamod\bin\модуль 1.dll'
    Copy-Item -LiteralPath $library -Destination $alternate
    Set-TestDescriptor 'Plugin { "file" "addons/metamod/bin/модуль 1" }'
    Test-LauncherCase 'Descriptor selects a different UTF-8 path' $alternate
    Set-TestDescriptor 'Plugin { file addons/metamod/bin/модуль }'
    Test-LauncherCase 'Bare non-ASCII value' $library 'Missing: addons'
    Set-TestDescriptor 'Plugin { file "addons/../server" }'
    Test-LauncherCase 'Traversal' $library 'Invalid path component'
    Set-TestDescriptor 'Plugin { file "C:\server.dll" }'
    Test-LauncherCase 'Absolute path' $library 'Invalid file path'
    Set-TestDescriptor 'Plugin { file "addons/metamod/bin/server.exe" }'
    Test-LauncherCase 'Non-DLL extension' $library 'Expected a DLL'
    Set-TestDescriptor 'Plugin { file "addons/metamod/bin/server" } Plugin {}'
    Test-LauncherCase 'Extra root' $library 'Invalid addons'
    [IO.File]::WriteAllBytes($descriptor, [byte[]]([Text.Encoding]::ASCII.GetBytes('Plugin { file "addons/') +
        @(255) + [Text.Encoding]::ASCII.GetBytes('" }')))
    Test-LauncherCase 'Invalid UTF-8' $library 'Windows Error 1113:'
    Set-TestDescriptor 'Plugin { file "addons/missing" file "addons/metamod/bin/server" }'
    Test-LauncherCase 'Ambiguous file key' $library 'Duplicate file key'
    Set-TestDescriptor 'Plugin { file "addons/metamod/bin/server"'
    Test-LauncherCase 'Truncated block' $library 'Invalid addons'
    Set-TestDescriptor 'Plugin { nested { file "addons/metamod/bin/server" } }'
    Test-LauncherCase 'Missing top-level key' $library 'Invalid addons'
    Set-TestDescriptor ('Plugin { file "addons/metamod/bin/server" }' + [char]0)
    Test-LauncherCase 'Embedded NUL' $library 'Invalid addons'
    Set-TestDescriptor ('X' * 65537)
    Test-LauncherCase 'Oversized descriptor' $library 'Invalid addons'
}
finally {
    Pop-Location
    $actual = Get-Item -LiteralPath $testRoot
    if ($actual.FullName -ne $testRoot -or $actual.Parent.FullName -ne $build -or
        $actual.Name -notmatch '^test-[0-9a-f]{32}$' -or ($actual.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'Unexpected test directory'
    }
    Remove-Item -LiteralPath $actual.FullName -Recurse -Force
}
