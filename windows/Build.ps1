param(
    [string]$Compiler = 'C:\msys64\mingw64\bin\gcc.exe'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$previousPath = $env:PATH
$env:PATH = (Split-Path -Parent $Compiler) + ';' + $env:PATH
Push-Location $root
try {
    if (-not (Test-Path -LiteralPath $Compiler)) { throw "Compiler not found: $Compiler" }
    $output = Join-Path $root 'build-windows'
    New-Item -ItemType Directory -Force -Path $output | Out-Null
    $sources = @{
        toyc = @('toyc','lex','parse','preproc','cgen','cgen_expr','cgen_asm','cgen_float_hack','elf_write')
        toyas = @('toyas','elf_write')
        toyld = @('toyld')
        toyar = @('toyar')
        toypp = @('toypp','preproc')
    }
    $units = @($sources.Values | ForEach-Object { $_ } | Sort-Object -Unique) + 'toyc_rt'
    foreach ($unit in $units) {
        $flags = @('-std=c99','-O1','-g','-ffreestanding','-fno-builtin','-fno-stack-protector',
            '-Wall','-Wextra','-Iinclude','-Icompiler','-c',"compiler/$unit.c",'-o',"$output/$unit.o")
        if ($unit -eq 'parse') { $flags += @('-include','toyc.h') }
        & $Compiler @flags
        if ($LASTEXITCODE -ne 0) { throw "Compilation failed: $unit" }
    }
    foreach ($tool in @('toyc','toyas','toyld','toyar','toypp')) {
        $objects = @($sources[$tool] | ForEach-Object { "$output/$_.o" }) + "$output/toyc_rt.o"
        & $Compiler -nostdlib '-Wl,--entry,toyc_windows_start' '-Wl,--subsystem,console' '-Wl,--stack,16777216' -o "$output/$tool.exe" @objects -lkernel32 -lshell32 -lgcc
        if ($LASTEXITCODE -ne 0) { throw "Link failed: $tool" }
        Write-Host "Built $tool.exe (Windows host; Linux ELF target)"
    }
} finally { Pop-Location; $env:PATH = $previousPath }
