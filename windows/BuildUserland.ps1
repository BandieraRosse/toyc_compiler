param([switch]$SkipTools, [switch]$SeedTools)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (-not $SkipTools) { & "$PSScriptRoot/Build.ps1"; if (-not $?) { throw 'Tool build failed' } }
if (-not $SeedTools) { & "$PSScriptRoot/SelfHost.ps1" -SkipSeedBuild; if (-not $?) { throw 'Self-host build failed' } }
Push-Location $root
try {
    $out = Join-Path $root 'build-windows/userland'
    foreach ($dir in @('bin','sdk/lib','source')) { New-Item -ItemType Directory -Force "$out/$dir" | Out-Null }
    $tools = Join-Path $root 'build-windows/selfhost/stage3'
    if ($SeedTools) { $tools = Join-Path $root 'build-windows' }
    $toyc = Join-Path $tools 'toyc.exe'
    $toyld = Join-Path $tools 'toyld.exe'
    & $toyc platform/windows/user_runtime.c -o "$out/sdk/lib/runtime.o"
    if ($LASTEXITCODE -ne 0) { throw 'User runtime compilation failed' }
    foreach ($file in Get-ChildItem -LiteralPath "$root/app/userland" -Filter '*.c') {
        $obj = Join-Path $out ($file.BaseName + '.o')
        & $toyc $file.FullName -o $obj
        if ($LASTEXITCODE -ne 0) { throw "Toyc failed: $($file.Name)" }
        & $toyld --pe "$out/sdk/lib/runtime.o" $obj -o "$out/bin/$($file.BaseName).exe"
        if ($LASTEXITCODE -ne 0) { throw "toyld failed: $($file.Name)" }
    }
    foreach ($tool in @('toyc','toyas','toyld','toyar','toypp')) { Copy-Item -LiteralPath "$tools/$tool.exe" -Destination "$out/bin/$tool.exe" }
    foreach ($dir in @('compiler','include','platform','app/userland','windows','docs')) {
        $destination = Join-Path "$out/source" $dir
        New-Item -ItemType Directory -Force -Path $destination | Out-Null
        Copy-Item -Path "$root/$dir/*" -Destination $destination -Recurse -Force
    }
    foreach ($file in @('LICENSE','README.md','README_en.md','Makefile')) {
        Copy-Item -LiteralPath "$root/$file" -Destination "$out/source/$file" -Force
    }
    Copy-Item -LiteralPath "$root/LICENSE" -Destination "$out/LICENSE" -Force
    $revision = & git -C $root rev-parse HEAD
    if ($LASTEXITCODE -ne 0) { throw 'Cannot identify toolchain revision' }
    $status = @(& git -C $root status --porcelain)
    if ($LASTEXITCODE -ne 0) { throw 'Cannot identify toolchain worktree state' }
    $kind = 'toyc-selfhost-stage3'
    if ($SeedTools) { $kind = 'gcc-seed' }
    $manifest = @{compiler_commit=$revision;working_tree_modified=($status.Count -gt 0);
        tool_build=$kind;target='windows-x64-toy';prototype=1;
        compiler_sha256=(Get-FileHash -Algorithm SHA256 "$out/bin/toyc.exe").Hash} | ConvertTo-Json
    [IO.File]::WriteAllText("$out/toolchain.json",$manifest + "`n",[Text.UTF8Encoding]::new($false))
    Write-Host "Userland built at $out (ordinary C programs, Toyc PE/SysV target)"
} finally { Pop-Location }
