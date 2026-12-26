# Create the key that signs updates. The project owner runs this once.
# The private key stays in this Windows account. A password-protected backup is
# written to the chosen file. Losing both means that installed copies of the
# mod can no longer be updated from inside the game.
param(
    [Parameter(Mandatory)][string]$Backup,
    [string]$Header=(Join-Path $PSScriptRoot '..\..\src\update_key.hpp'),
    [string]$Subject='No Return Co-op updates',
    [securestring]$Password
)
$ErrorActionPreference='Stop'
if(Test-Path -LiteralPath $Backup){throw "This file already exists: $Backup"}
if(-not(Test-Path -LiteralPath $Header)){throw "Missing $Header"}
if(@(Get-ChildItem Cert:\CurrentUser\My | Where-Object Subject -eq "CN=$Subject").Count){throw 'An update key already exists in this Windows account.'}
if(-not $Password){
    $Password=Read-Host 'Choose a password for the backup file' -AsSecureString
    $again=Read-Host 'Type it again' -AsSecureString
    $plain={param($s)(New-Object Net.NetworkCredential('',$s)).Password}
    if((& $plain $Password) -cne (& $plain $again)){throw 'The passwords differ. Nothing was created.'}
    if((& $plain $Password).Length -lt 8){throw 'Use at least 8 characters. Nothing was created.'}
}
$cert=New-SelfSignedCertificate -Subject "CN=$Subject" -Type Custom -KeyUsage DigitalSignature -KeyAlgorithm ECDSA_nistP256 `
    -CurveExport CurveName -KeyExportPolicy Exportable -CertStoreLocation Cert:\CurrentUser\My -NotAfter (Get-Date).AddYears(50)
try{
    [void](Export-PfxCertificate -Cert $cert -FilePath $Backup -Password $Password -CryptoAlgorithmOption AES256_SHA256)
    $point=[Security.Cryptography.X509Certificates.ECDsaCertificateExtensions]::GetECDsaPublicKey($cert).ExportParameters($false).Q
    $bytes=@($point.X)+@($point.Y)
    if($bytes.Count -ne 64){throw 'Unexpected key size'}
    $rows=for($i=0;$i -lt 64;$i+=16){'    '+(($bytes[$i..($i+15)]|ForEach-Object{'0x{0:x2}' -f $_}) -join ',')}
    $text=[IO.File]::ReadAllText($Header)
    $next=[regex]::Replace($text,'PublicKey\{[^}]*\};',"PublicKey{`n"+($rows -join ",`n")+"};")
    if($next -ceq $text){throw 'The key line was not found in the header.'}
    [IO.File]::WriteAllText($Header,$next)
}catch{
    Remove-Item "Cert:\CurrentUser\My\$($cert.Thumbprint)" -DeleteKey
    throw
}
Write-Output "Update key created. Backup: $Backup"
Write-Output 'Copy the backup to a safe place outside this PC. Never share it or its password.'
