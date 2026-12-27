# Private material stays in the current user's Windows key container.
param([string]$Directory, [switch]$Initialize)
$ErrorActionPreference='Stop'
$public = Join-Path (Split-Path $PSScriptRoot) 'launcher\release-public.xml'
$csp = New-Object Security.Cryptography.CspParameters(24)
$csp.KeyContainerName='XIV Offline Release Signing v1'
if(!$Initialize){
    $csp.Flags=[Security.Cryptography.CspProviderFlags]::UseExistingKey
}
$key = [Security.Cryptography.RSACryptoServiceProvider]::new(3072,$csp)
try {
    if($Initialize){
        if(Test-Path -LiteralPath $public){throw 'A release public key already exists.'}
        [IO.File]::WriteAllText($public,$key.ToXmlString($false))
        return
    }
    if($key.ToXmlString($false) -cne [IO.File]::ReadAllText($public)){
        throw 'This Windows user does not own the pinned release key.'
    }
    $path=Join-Path $Directory 'checksums.sha256'
    $signature=$key.SignData([IO.File]::ReadAllBytes($path),'SHA256')
    [IO.File]::WriteAllBytes("$path.sig",$signature)
} finally { $key.Dispose() }
