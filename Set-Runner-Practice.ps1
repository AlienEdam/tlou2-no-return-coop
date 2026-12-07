param(
    [Parameter(Mandatory)][string]$GameDirectory,
    [Parameter(Mandatory)][ValidateSet('On','Off')][string]$Mode
)
$ErrorActionPreference='Stop'
$game=(Resolve-Path -LiteralPath $GameDirectory).ProviderPath
$manifest=Get-Content -LiteralPath (Join-Path $PSScriptRoot 'MANIFEST.json') -Raw | ConvertFrom-Json
if($manifest.version -ne 'standalone-@VERSION@'){throw 'Use the @VERSION@ package.'}
$plugin=Join-Path $game 'NoReturnStandalone.asi'
try{$guard=[IO.File]::Open((Join-Path $game 'tlou-ii.exe'),'Open','ReadWrite','None')}
catch{throw 'Close the game on the selected PC before changing the practice profile.'}
try{
    $hash=[Security.Cryptography.SHA256]::Create()
    try{
        $stream=[IO.File]::OpenRead($plugin)
        try{$digest=[BitConverter]::ToString($hash.ComputeHash($stream)).Replace('-','')}
        finally{$stream.Dispose()}
    }finally{$hash.Dispose()}
    if($digest -ne $manifest.pluginSha256){throw 'Install the standalone build from this package first.'}
    $flag=Join-Path $game 'NoReturnStandalone.practice'
    $contents="gas-station-single-runner-v1"
    $exists=[IO.File]::Exists($flag)
    if($exists -and [IO.File]::ReadAllText($flag).TrimEnd([char[]]@(13,10)) -cnotin @($contents,"gas-station-single-runner-r13")){
        throw 'The existing practice file has unrecognized contents.'
    }
    if($Mode -eq 'On' -and !$exists){
        $stage=Join-Path $game ('.runner-practice-'+[guid]::NewGuid().ToString('N')+'.tmp')
        try{
            [IO.File]::WriteAllText($stage,$contents,[Text.UTF8Encoding]::new($false))
            [IO.File]::Move($stage,$flag)
        }finally{if([IO.File]::Exists($stage)){[IO.File]::Delete($stage)}}
    }
    if($Mode -eq 'Off' -and $exists){[IO.File]::Delete($flag)}
    if([IO.File]::Exists($flag) -ne ($Mode -eq 'On')){throw 'Practice profile readback failed'}
}finally{$guard.Dispose()}
Write-Output ("Gas Station runner practice "+$Mode+" in "+$game)
