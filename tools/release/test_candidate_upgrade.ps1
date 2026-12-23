# Offline hash admission only. No installer invocation, game paths or file staging.
param([Parameter(Mandatory)][string]$Package,[Parameter(Mandatory)][string[]]$Previous)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
function Read-CandidateManifest([string]$Path) {
    $zip=[IO.Compression.ZipFile]::OpenRead($Path)
    try {
        $reader=[IO.StreamReader]::new($zip.GetEntry('MANIFEST.json').Open())
        try {$record=$reader.ReadToEnd() | ConvertFrom-Json} finally {$reader.Dispose()}
        $pluginName=if($zip.GetEntry('NoReturnCoop.asi')){'NoReturnCoop.asi'}else{'NoReturnStandalone.asi'}
        foreach($entry in @{$pluginName=$record.pluginSha256;'NoReturnFreezeCapture-r206.exe'=$record.freezeHelperSha256;'loader/winmm.dll'=$record.loaderSha256}.GetEnumerator()){
            $stream=$zip.GetEntry($entry.Key).Open()
            try {$actual=(Get-FileHash -InputStream $stream -Algorithm SHA256).Hash.ToLowerInvariant()} finally {$stream.Dispose()}
            if($actual -cne $entry.Value){throw "Archive fingerprint mismatch $($entry.Key)"}
        }
        return $record
    } finally {$zip.Dispose()}
}
$manifest=Read-CandidateManifest $Package
# Use the repository's admission rules only. The archive supplies data, never code.
$source=[IO.File]::ReadAllText((Join-Path $PSScriptRoot '..\..\Install-Coop.ps1'))
$start=$source.IndexOf('    $files=@(')
$end=$source.IndexOf('    $created=@()',$start)
if($start -lt 0 -or $end -le $start){throw 'Admission section missing'}
$rules=$source.Substring($start,$end-$start)
# In-memory file identities stand in for both sides of the hash comparisons.
$rules=$rules.Replace('[IO.File]::Exists($active)','$true').Replace('[IO.File]::Exists($loaderPath)','$true')
$rules=$rules.Replace('[IO.File]::Exists($dest)','$true').Replace('Test-Path -LiteralPath $active -PathType Leaf','$true')
$rules=$rules.Replace('Test-Path -LiteralPath $dest','$true').Replace('$PSScriptRoot','$packageRoot')
if($rules -match 'Move-Item|Copy-Item|Remove-Item|Set-Content|Start-Process|\[IO.File\]::'){throw 'Unexpected disk operation'}
$admission=[scriptblock]::Create($rules)
function Test-CandidateAdmission($Old,[string]$Plugin,[string]$Helper) {
    $ExpectedPluginSha256=$null
    $game=Join-Path $PSScriptRoot 'fixture-old'
    $packageRoot=Join-Path $PSScriptRoot 'fixture-new'
    $active=Join-Path $game 'NoReturnCoop.asi'
    function FileHash([string]$Path){
        if($Path.StartsWith($packageRoot)){return $item.Hash}
        switch([IO.Path]::GetFileName($Path)){
            'NoReturnCoop.asi' {return $Plugin}
            'NoReturnFreezeCapture-r206.exe' {return $Helper}
            'winmm.dll' {return $Old.loaderSha256}
            default {throw 'Unexpected file check'}
        }
    }
    . $admission
    if($ExpectedPluginSha256 -cne $Plugin -or $pending.Count){throw 'Upgrade not selected'}
    foreach($item in $files){
        if($item.Defaults -and $upgrades.Dest -contains (Join-Path $game $item.Name)){throw 'Settings overwritten'}
        if($item.Name -eq 'NoReturnCoop.asi' -and $Plugin -cne $item.Hash -and $upgrades.Previous -cnotcontains $Plugin){throw 'Plugin replacement missing'}
        if($item.Name -eq 'NoReturnFreezeCapture-r206.exe' -and $Helper -cne $item.Hash -and $upgrades.Previous -cnotcontains $Helper){throw 'Helper replacement missing'}
    }
}
foreach($path in $Previous){
    $old=Read-CandidateManifest $path
    if($old.version -cne $manifest.version -or $old.pluginSha256 -ceq $manifest.pluginSha256){throw 'Expected earlier candidate'}
    Test-CandidateAdmission $old $old.pluginSha256 $old.freezeHelperSha256
    foreach($unknown in 'plugin','helper'){
        $plugin=$old.pluginSha256
        $helper=$old.freezeHelperSha256
        if($unknown -eq 'plugin'){$plugin='0'*64}else{$helper='0'*64}
        try {Test-CandidateAdmission $old $plugin $helper;throw 'Unknown file was accepted'}
        catch {if($_.Exception.Message -notlike 'Another file already occupies *'){throw}}
    }
    Write-Output "PASS candidate upgrade admission and unknown-file rejection $($old.sourceCommit)"
}
