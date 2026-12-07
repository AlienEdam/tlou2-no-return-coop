param([Parameter(Mandatory)][string]$Config, [string]$Python='python')
$ErrorActionPreference='Stop'
[Diagnostics.Process]::GetCurrentProcess().PriorityClass='Idle'
$root=(Get-Item -LiteralPath $PSScriptRoot).Parent.Parent.FullName
$configPath=(Get-Item -LiteralPath $Config).FullName
$c=Get-Content -Raw -Encoding UTF8 -LiteralPath $configPath | ConvertFrom-Json
New-Item -ItemType Directory -Force -Path $c.temp,$c.evidence | Out-Null
$env:TEMP=$c.temp
$env:TMP=$c.temp
Push-Location -LiteralPath $root
try {
    & $Python -I -B (Join-Path $PSScriptRoot 'guarded_build.py') $configPath (Get-Process -Id $PID).Path
    if($LASTEXITCODE){throw "Guarded build exited $LASTEXITCODE"}
} finally {Pop-Location}
