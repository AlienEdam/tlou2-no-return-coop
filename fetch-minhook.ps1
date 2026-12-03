# Downloads the unmodified MinHook v1.3.4 files into src/third_party/minhook.
# src/hook.c and include/MinHook.h are already in the repository: they carry this project's changes and are kept.
$ErrorActionPreference = 'Stop'
$commit = 'c3fcafdc10146beb5919319d0683e44e3c30d537'   # tag v1.3.4
$temp = Join-Path ([IO.Path]::GetTempPath()) ('minhook-' + [guid]::NewGuid().ToString('N'))
git -c advice.detachedHead=false clone --quiet --depth 1 --branch v1.3.4 https://github.com/TsudaKageyu/minhook.git $temp
if ($LASTEXITCODE) { throw 'git clone failed.' }
$head = (git -C $temp rev-parse HEAD).Trim()
if ($head -ne $commit) { throw "Unexpected MinHook commit $head" }
$target = Join-Path $PSScriptRoot 'src\third_party\minhook'
$files = 'LICENSE.txt', 'src\buffer.c', 'src\buffer.h', 'src\trampoline.h', 'src\hde\hde32.h', 'src\hde\hde64.c', 'src\hde\hde64.h', 'src\hde\pstdint.h', 'src\hde\table64.h'
foreach ($file in $files) {
    $to = Join-Path $target $file
    New-Item -ItemType Directory -Force -Path (Split-Path $to) | Out-Null
    Copy-Item -LiteralPath (Join-Path $temp $file) -Destination $to -Force
}
Remove-Item -LiteralPath $temp -Recurse -Force
'MinHook v1.3.4 is in place.'
