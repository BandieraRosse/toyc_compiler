param([switch]$SkipSeedBuild, [string]$SeedDirectory)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (-not $SkipSeedBuild) { & "$PSScriptRoot/Build.ps1"; if (-not $?) { throw 'Seed build failed' } }
$utf8 = New-Object System.Text.UTF8Encoding($false)
$groups = [ordered]@{
    toyc = @('toyc','lex','parse','preproc','cgen','cgen_expr','cgen_asm','cgen_float_hack','elf_write')
    toyas = @('toyas','elf_write')
    toyld = @('toyld')
    toyar = @('toyar')
    toypp = @('toypp','preproc')
}
Push-Location $root
try {
    $out = Join-Path $root 'build-windows/selfhost'
    $wrappers = Join-Path $out 'sources'
    New-Item -ItemType Directory -Force $wrappers | Out-Null
    $units = @($groups.Values | ForEach-Object { $_ } | Sort-Object -Unique)
    foreach ($unit in $units) {
        $header = "#define _WIN32 1`n#define __TOYC_TARGET__ 1`n"
        if ($unit -eq 'parse') { $header += "#include `"../../../compiler/toyc.h`"`n" }
        [IO.File]::WriteAllText("$wrappers/$unit.c", $header + "#include `"../../../compiler/$unit.c`"`n", $utf8)
    }
    if (-not $SeedDirectory) { $SeedDirectory = Join-Path $root 'build-windows' }
    $compiler = Join-Path $SeedDirectory 'toyc.exe'
    $linker = Join-Path $SeedDirectory 'toyld.exe'
    foreach ($stage in @('stage1','stage2','stage3')) {
        $dir = Join-Path $out $stage
        New-Item -ItemType Directory -Force $dir | Out-Null
        & $compiler platform/windows/user_runtime.c -o "$dir/runtime.o"
        if ($LASTEXITCODE -ne 0) { throw "$stage runtime failed" }
        foreach ($unit in $units) {
            & $compiler "$wrappers/$unit.c" -Icompiler -Iinclude -o "$dir/$unit.o"
            if ($LASTEXITCODE -ne 0) { throw "$stage compilation failed: $unit" }
        }
        foreach ($tool in $groups.Keys) {
            $objects = @($groups[$tool] | ForEach-Object { "$dir/$_.o" })
            & $linker --pe "$dir/runtime.o" @objects -o "$dir/$tool.exe"
            if ($LASTEXITCODE -ne 0) { throw "$stage link failed: $tool" }
        }
        $compiler = "$dir/toyc.exe"
        $linker = "$dir/toyld.exe"
    }
    foreach ($tool in $groups.Keys) {
        $a = (Get-FileHash "$out/stage2/$tool.exe" -Algorithm SHA256).Hash
        $b = (Get-FileHash "$out/stage3/$tool.exe" -Algorithm SHA256).Hash
        if ($a -ne $b) { throw "Self-host convergence failed: $tool" }
        Write-Host "Self-host converged: $tool.exe $b"
    }
} finally { Pop-Location }
