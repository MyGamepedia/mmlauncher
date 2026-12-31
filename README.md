# Metamod:Source Workshop Launcher

`mmlauncher.dll` (Windows) or `mmlauncher.so` (native Linux x86) lets a Black Mesa total conversion use a shared installation of
Metamod:Source from the Xenbase Steam Workshop item. Mod authors ship a small
launcher and a plugin descriptor. Xenbase maintainers can then update Metamod:Source
and SourceMod without requiring every mod author to republish their conversion.

The launcher loads Metamod:Source directly. It does not install SourceMod or
guarantee compatibility with future engine updates. The shared binaries must
support the current game build and the mod's directory layout.

## Install

**Players** — You normally don't need it, but if you want to play a total conversion
that uses Xenbase, subscribe to the Xenbase item from Steam Workshop for Black Mesa.

> **Only use the official or trusted Workshop item versions.** The launcher runs 
> native code from the first matching item in filesystem enumeration order.
> It does not check the publisher, pin an item ID, or verify a digital signature.
> Keep only one installed item that provides Xenbase. A broken descriptor or 
> DLL in the selected item stops startup even if another item contains a working 
> copy.

**Mod authors** — Either use the release build, or [build the launcher](#build) 
and merge the contents of `build\Release\addons` into your mod's `addons` directory.
Keep both files loose on disk in the following directory structure.

```text
<mod>/
├── gameinfo.txt
└── addons/
    ├── mmlauncher.dll
    ├── mmlauncher.so
    └── mmlauncher.vdf
```

The launcher recognizes these mod roots. Replace the placeholders with actual
directory names. Workshop item IDs must contain only digits.

```text
steamapps\common\Black Mesa\<mod>\
steamapps\workshop\content\362890\<item>\<mod>\
```

Open your total conversion Workshop page, use`Add/Remove Required Items` button,
and add the official Xenbase item version. To use Workshop loading, leave
`<mod>\addons\metamod.vdf` out of the total conversion. See [License](#license) 
before redistributing the launcher.

## How loading works

1. Black Mesa reads `mmlauncher.vdf` and queries the launcher's `CreateInterface`
   export for a Valve Server Plugin (VSP) interface.
2. If a local `<mod>\addons\metamod.vdf` file exists, the launcher declines all
   VSP requests. The engine handles that file independently. Even a broken local
   descriptor suppresses Workshop lookup.
3. Otherwise, the launcher scans numeric item directories in the same Steam
   library for the first regular file at the path below. It skips incomplete
   items and does not search mounted VPK archives.

   ```text
   steamapps\workshop\content\362890\<item>\xenbase\addons\metamod.vdf
   ```

4. The launcher loads the specified DLL and forwards requests named
   `ISERVERPLUGINCALLBACKS` followed by three digits to its factory. The engine
   can try `003`, then `002`, then `001`. Other interface families are ignored.
5. The engine calls `Load`, `Unload`, and other callbacks directly on the object
   returned by Metamod:Source. The launcher keeps the module loaded for the
   lifetime of the process. Restart the game after changing installations.

After handoff, check Metamod:Source and SourceMod logs for plugin discovery
problems. Success is expected, since Xenbase already provides the heavily 
modified versions of both SourceMod and MetaMod:Source.

## Xenbase descriptor

For Xenbase maintainers, this example of `xenbase\addons\metamod.vdf` selects
`xenbase\addons\metamod\bin\server.dll`.

```text
"Plugin"
{
    "file" "addons/metamod/bin/server"
}
```

- Save as UTF-8 with an optional BOM. The file must be 1–65,536 bytes.
- Use one `Plugin` block with exactly one nonempty `file` value directly inside it.
  Names are case-insensitive. Nested blocks are allowed up to 32 levels deep.
  A nested `file` does not select the DLL.
- Quoted strings, bare tokens and `//` comments are supported. Quote paths with spaces.
- Start the path with `addons/` or `addons\`. The base directory is `xenbase`.
  The launcher appends `.dll` on Windows and `.so` on Linux if the extension is omitted.
- Use ordinary files and directories throughout the item. Avoid symbolic links,
  junctions, absolute paths, empty components, `.`, `..`, and names ending in
  a space or period.

## Native Linux x86

For the Black Mesa **client**, put `-insecure` in Steam launch options before
starting the game. Fully restart after changing the options. Without it, a
normal secure Linux client can silently skip VSP loading before `dlopen`.
Use this mode for the mod and remove the option before playing on secure
servers. The dedicated server follows a separate path.

For a direct your mod test, substitute the absolute Workshop path on your system.

```text
-insecure -console -condebug -game "/home/blake/.local/share/Steam/steamapps/workshop/content/362890/3859985228/yourmod"
```

Look for `[mmlauncher] VSP request` and `[mmlauncher] Using MetaMod factory`.
Confirm successful initialization separately with `plugin_print` and
`meta version`. Check `yourmod/metamod-fatal.log` if the factory was found but
MetaMod did not start.

The Linux port (2026-12-23) uses the same extensionless VDFs as Windows.
Ship the two platform binaries alongside one descriptor for a combined item.
For a Linux-only installation, copy just the contents of `build/linux-x86/addons`
to the mod's `addons`. Preserve case and use regular files.

The launcher resolves its own loaded path with `dladdr` and `realpath`. The game
must first find and load the mod's VDF. To switch from the base game, start
it with `-insecure` and then run this example in the console.

```text
changegame "/home/blake/.steam/steam/steamapps/workshop/content/362890/3859985228/yourmod"
```

Both items must be in the same Steam library. The expected Xenbase file is
`<item>/xenbase/addons/metamod/bin/server.so`. This is the Metamod VSP loader.
Keep the game's `bms/bin/server.so` untouched. The backend
`metamod.2.bms.so` and SourceMod require separate Linux builds.

The first matching descriptor wins. Use only trusted Workshop items.
The loader checks path components for symlinks, uses an absolute path for
`dlopen`, and checks that the factory belongs to the selected object.
On failure it prints to stderr and calls the loaded libtier0 Error function if
available. A fatal startup error terminates the host.

### Cross-build on Windows

From PowerShell 7.3+ in the project root, install the compiler locally once
and build the launcher and optional test fixtures.

```powershell
python -m pip install --target build/zig15 --no-deps ziglang==0.15.2
.\build-linux.ps1 -Tests
```

Use `-Zig` to select an existing Zig executable. Omit `-Tests` for a launcher-only
build. To also test the local Metamod VSP loader, run
`.\build-linux.ps1 -Metamod ..\sourcemod-project\metamod-source`.
This produces a test loader outside the deployable addons directory.

### Build or test in Debian

For a native rebuild install `g++-multilib` and `make` on Debian amd64.
Run `make -f Makefile.linux test` from this directory. For previously
cross-built fixtures, run `sh tests/run-linux.sh` directly on an x86 Linux
system with 32-bit execution and i386 glibc (Debian amd64 package `libc6-i386`).
The script exercises the real VSP factory when `build/linux-x86/server.so`
is present. It uses a mock plugin for direct Load/Unload calls. It does not
start the game or initialize the Metamod backend.

## Troubleshooting

A console warning about an unavailable launcher interface can be normal when
a local `metamod.vdf` exists. Check whether the engine loaded that installation.

Fatal launcher messages start with `mmlauncher.dll:`. The launcher looks up
`Error` in the game's already loaded `tier0.dll`. If it cannot report the error
there or the call returns, it shows a Windows dialog and exits the game.
When reporting a problem, include the full message, path and Windows error code.

| Message fragment | Cause and next step |
| --- | --- |
| `Cannot locate the launcher DLL` or `Cannot determine the mod directory` | The launcher could not resolve its own path. Check the installation layout and any attached Windows error. |
| `Install mmlauncher.dll` or `Cannot locate the Black Mesa Workshop catalog` | The DLL is outside `addons` or the mod root is unrecognized. Compare the full path with the two supported layouts. |
| `Missing Xenbase from the Workshop catalog` | The catalog is missing or no eligible Xenbase directory was found. Check the subscription, library and download status. |
| `Cannot search`, `Cannot finish searching` or `Cannot access` | Windows could not enumerate the catalog or inspect a path. Check permissions and drive availability. |
| `Missing: addons\metamod.vdf` or `Invalid or redirected Xenbase` | An item has a Xenbase directory but no usable descriptor was found. Restore the loose descriptor and check for redirects. |
| `Failed to read`, `Incomplete read` or `Failed to determine the size` | The file could not be read reliably. Wait for updates to finish and check read access. |
| `Invalid addons\metamod.vdf size` | The descriptor is empty or exceeds 64 KiB. Check the file size in bytes. |
| `Invalid addons\metamod.vdf` or `Duplicate file key` | Check braces, quotes, encoding, embedded NULs and the single direct `file` key. Windows error 1113 can indicate invalid UTF-8 in the path. |
| `Invalid file path`, `Invalid path component`, `Expected a DLL` or `Invalid file or redirected path` | Check the path rules above. Each intermediate component must be a directory and the last must be a regular DLL. |
| `Missing: addons\…\server.dll` | The selected path or one of its parent directories is missing. Compare the descriptor with the installed files. |
| `Failed to load Xenbase. File:` | Windows found the target but could not load it. Error 193 can indicate a damaged or 64-bit DLL. For error 126, check for missing dependencies. Dependency lookup is restricted to the DLL directory and System32 for directory searches. |
| `Missing CreateInterface` | The DLL lacks the required export. Check that the descriptor points to the Metamod:Source plugin binary. |
| `The launcher cannot load itself` | The descriptor resolves to the launcher. Point it to the Metamod:Source DLL instead. |
| `Unexpected failure while loading Xenbase` | An unexpected exception occurred. Record the steps, game build, launcher version and selected item for a bug report. |

## Build

Open `mmlauncher.sln` in Visual Studio 2026 with Win32 C++ tools, MSVC v145
and Windows SDK 10.0.26100.0. Select **Release** or **Debug** and **Win32**.
Alternatively, run this command from the project root in Developer PowerShell.

```powershell
MSBuild.exe .\mmlauncher.sln /m /t:Build /p:Configuration=Release /p:Platform=Win32
```

Both configurations use C++17 and the static C runtime. The Release build
writes the runtime files to `build\Release\addons` and debugging symbols to
`build\Release\symbols\mmlauncher.pdb`. Building leaves the game and Workshop
directories untouched.

## Test without starting Black Mesa

After building, run the following in x86 Developer PowerShell. Replace
`123456` with the ID of your trusted Xenbase installation. For a Debug build,
append `-Configuration Debug`.

```powershell
.\tests\run.ps1 -Xenbase 'D:\Steam\steamapps\workshop\content\362890\123456\xenbase'
```

The suite copies `addons\metamod.vdf` and `addons\metamod\bin\server.dll`
from the supplied directory into a temporary tree under `build`. Separate
processes test both layouts, local precedence, error handling and ownership
of the returned interface. A test plugin exercises version fallback and direct
`Load` and `Unload` calls. The script removes the temporary tree afterwards.

## License

Copyright (C) 2026 MyGamepedia

Metamod:Source Workshop Launcher is free software under the
[GNU General Public License](LICENSE), version 3 or any later version
(`GPL-3.0-or-later`), with an [additional permission for Source Engine](EXCEPTION)
under section 7. The launcher comes without warranty.

The permission covers linking the launcher and its forks with independent
engine and game modules for Black Mesa and other Source games, including
runtime calls to `tier0.dll`. It grants no right to redistribute third-party
files. Check the licenses of any game, Metamod:Source or SourceMod files
you distribute separately.

For a downloadable binary release, include the copyright and warranty
notices, `LICENSE` and (if retained) `EXCEPTION`. Offer the complete
corresponding launcher source for that exact build, including build files,
at no extra charge alongside the binary. If hosted elsewhere, put clear
download instructions next to the binary as described in GPLv3 section 6(d).
For modified releases, identify the changes and their dates. Contributors
can explicitly extend the additional permission to their changes.
