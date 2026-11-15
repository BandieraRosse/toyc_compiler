param([switch]$SkipTools)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (-not $SkipTools) { & "$PSScriptRoot/Build.ps1"; if (-not $?) { throw 'Tool build failed' } }
Push-Location $root
try {
    $out = Join-Path $root 'build-windows/userland'
    foreach ($dir in @('bin','sdk/lib','source')) { New-Item -ItemType Directory -Force "$out/$dir" | Out-Null }
    $toyc = Join-Path $root 'build-windows/toyc.exe'
    $toyld = Join-Path $root 'build-windows/toyld.exe'
    & $toyc platform/windows/user_runtime.c -o "$out/sdk/lib/runtime.o"
    if ($LASTEXITCODE -ne 0) { throw 'User runtime compilation failed' }
    foreach ($file in Get-ChildItem -LiteralPath "$root/app/userland" -Filter '*.c') {
        $obj = Join-Path $out ($file.BaseName + '.o')
        & $toyc $file.FullName -o $obj
        if ($LASTEXITCODE -ne 0) { throw "Toyc failed: $($file.Name)" }
        & $toyld --pe "$out/sdk/lib/runtime.o" $obj -o "$out/bin/$($file.BaseName).exe"
        if ($LASTEXITCODE -ne 0) { throw "toyld failed: $($file.Name)" }
    }
    foreach ($tool in @('toyc','toyas','toyld','toyar','toypp')) { Copy-Item -LiteralPath "$root/build-windows/$tool.exe" -Destination "$out/bin/$tool.exe" }
    foreach ($dir in @('compiler','include','platform','app/userland')) {
        $destination = Join-Path "$out/source" $dir
        New-Item -ItemType Directory -Force -Path $destination | Out-Null
        Copy-Item -Path "$root/$dir/*" -Destination $destination -Recurse -Force
    }
    Write-Host "Userland built at $out (ordinary C programs, Toyc PE/SysV target)"
} finally { Pop-Location }
