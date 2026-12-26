# Write update.txt for a release. Upload it together with that exact
# NoReturnCoop.asi to the GitHub release tagged with the same revision.
param(
    [Parameter(Mandatory)][string]$Plugin,
    [Parameter(Mandatory)][ValidatePattern('^r[1-9][0-9]*$')][string]$Revision,
    [Parameter(Mandatory)][ValidatePattern('^[A-Za-z0-9. -]{1,24}$')][string]$Name,
    [Parameter(Mandatory)][string]$Output,
    [string]$Header=(Join-Path $PSScriptRoot '..\..\src\update_key.hpp'),
    [string]$Subject='No Return Co-op updates'
)
$ErrorActionPreference='Stop'
$data=[IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $Plugin))
if(-not [Text.Encoding]::ASCII.GetString($data).Contains('"build":"standalone-'+$Revision+'"')){throw "This plugin is not $Revision."}
$cert=@(Get-ChildItem Cert:\CurrentUser\My | Where-Object {$_.Subject -eq "CN=$Subject" -and $_.HasPrivateKey})
if($cert.Count -ne 1){throw 'The update key is not in this Windows account. Import the backup file first.'}
$key=[Security.Cryptography.X509Certificates.ECDsaCertificateExtensions]::GetECDsaPrivateKey($cert[0])
$point=$key.ExportParameters($false).Q
$ours=(@($point.X)+@($point.Y)|ForEach-Object{'{0:x2}' -f $_}) -join ''
$block=[regex]::Match([IO.File]::ReadAllText($Header),'PublicKey\{([^}]*)\};').Groups[1].Value
$built=([regex]::Matches($block,'0x([0-9a-f]{2})')|ForEach-Object{$_.Groups[1].Value}) -join ''
if($ours -cne $built){throw 'The key in this Windows account is not the one that the mod trusts.'}
$sha=[Security.Cryptography.SHA256]::Create()
$hash=($sha.ComputeHash($data)|ForEach-Object{'{0:x2}' -f $_}) -join ''
$body="no-return-coop-update 1`nversion=$Revision`nname=$Name`nsize=$($data.Length)`nsha256=$hash`n"
$signature=($key.SignHash($sha.ComputeHash([Text.Encoding]::ASCII.GetBytes($body)))|ForEach-Object{'{0:x2}' -f $_}) -join ''
[IO.File]::WriteAllText($Output,$body+"signature=$signature`n",(New-Object Text.ASCIIEncoding))
Write-Output "Signed $Revision ($Name), $($data.Length) bytes: $Output"
