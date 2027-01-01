param(
    [ValidateSet('Check','Download','Apply','Restore','Library')][string]$Action='Check',
    [string]$Version, [int]$LauncherPid
)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot
$repo=[IO.File]::ReadAllText("$PSScriptRoot\repository.txt").Trim()
if($repo -cnotmatch '^[A-Za-z0-9][A-Za-z0-9-]*/[A-Za-z0-9_][A-Za-z0-9_.-]*$'){throw 'Invalid GitHub release repository.'}
$releaseApi="https://api.github.com/repos/$repo/releases/latest"
$headers=@{'User-Agent'='XIVHW-Offline-Launcher'; Accept='application/vnd.github+json'}
$pattern='^(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})\z'

function Read-Version([string]$value){
    if($value -cnotmatch $pattern){throw 'Invalid release version.'}
    $number=[version]$value
    if([Math]::Max($number.Major,[Math]::Max($number.Minor,$number.Build)) -gt 65535){throw 'Version outside Windows range.'}
    $number
}
function Get-OfferText([string]$body){
    if([string]::IsNullOrEmpty($body)){return}
    $lines=[Collections.Generic.List[string]]::new()
    foreach($raw in ($body -split '\r\n|\r|\n')){
        # Strip control and formatting characters, including bidi overrides.
        $line=($raw -replace '\s',' ' -replace '[\p{Cc}\p{Cf}]','').Trim()
        if(!$line){continue}
        $info=[Globalization.StringInfo]::new($line)
        if($info.LengthInTextElements -gt 96){$line=$info.SubstringByTextElements(0,96).TrimEnd()}
        if($line.Length -le 512){$lines.Add($line)}
        if($lines.Count -eq 3){break}
    }
    $lines
}
function Get-Offer($release,[version]$installed){
    if($release.draft -ne $false -or $release.prerelease -ne $false -or $release.tag_name -cnotmatch '^v'){return}
    $target=Read-Version ($release.tag_name.Substring(1))
    if($target -le $installed){return}
    foreach($name in @("XIV_Offline_Setup_$target.exe",'checksums.sha256','checksums.sha256.sig')){
        $items=@($release.assets | Where-Object { $_.name -ceq $name -and $_.state -eq 'uploaded' })
        if($items.Count -ne 1 -or $items[0].size -le 0){throw 'Release assets incomplete.'}
        if($name.EndsWith('.exe')){$bytes=[long]$items[0].size}
    }
    $offer="$target $bytes"
    $lines=@(Get-OfferText ([string]$release.body))
    if($lines.Count -gt 0){$offer+="`n"+($lines -join "`n")}
    $offer
}
function Get-TrustedHash($directory,$name,$publicKey){
    $list="$directory\checksums.sha256"
    $bytes=[IO.File]::ReadAllBytes($list)
    $signature=[IO.File]::ReadAllBytes("$list.sig")
    $rsa=[Security.Cryptography.RSACryptoServiceProvider]::new()
    try {
        $rsa.PersistKeyInCsp=$false
        $rsa.FromXmlString([IO.File]::ReadAllText($publicKey))
        if(!$rsa.VerifyData($bytes,'SHA256',$signature)){throw 'Invalid release signature.'}
    } finally { $rsa.Dispose() }
    $lines=@([Text.Encoding]::ASCII.GetString($bytes) -split '\r?\n' | Where-Object {
        $_ -cmatch ('^[a-f0-9]{64}  '+[regex]::Escape($name)+'$')
    })
    if($lines.Count -ne 1){throw 'Missing signed installer checksum.'}
    $lines[0].Substring(0,64)
}
function Confirm-Setup($directory,$name){
    $hash=Get-TrustedHash $directory $name "$PSScriptRoot\release-public.xml"
    if((Get-FileHash -LiteralPath "$directory\$name" -Algorithm SHA256).Hash -ne $hash){
        throw 'Installer checksum mismatch.'
    }
}
function Receive-Asset($name,$limit){
    $request=[Net.HttpWebRequest]::Create("https://github.com/$repo/releases/download/v$target/$name")
    $request.UserAgent=$headers['User-Agent']
    $request.Timeout=20000
    $request.ReadWriteTimeout=30000
    $response=$request.GetResponse()
    try {
        if($response.ResponseUri.Scheme -ne 'https' -or $response.ContentLength -gt $limit){throw 'Unexpected download.'}
        $stream=$response.GetResponseStream()
        $out=[IO.File]::Create("$directory\$name")
        try {
            $buffer=New-Object byte[] 131072
            while(($length=$stream.Read($buffer,0,$buffer.Length)) -gt 0){
                if($out.Length+$length -gt $limit){throw 'File too large.'}
                $out.Write($buffer,0,$length)
            }
        } finally { $out.Dispose() }
    } finally { $response.Dispose() }
}
if($Action -eq 'Library'){return}
try {
    $installed=Read-Version ([IO.File]::ReadAllText("$root\VERSION").Trim())
    [Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12
    if($Action -eq 'Check'){
        try { $release=Invoke-RestMethod $releaseApi -Headers $headers -TimeoutSec 10 }
        catch {
            if($_.Exception.Response.StatusCode -eq 404){exit 4}
            throw
        }
        $offer=Get-Offer $release $installed
        [IO.File]::WriteAllText("$root\local\offer-$PID.txt",[string]$offer)
        return
    }
    if($Action -ne 'Restore'){
        $target=Read-Version $Version
        if($target -le $installed){throw 'Upgrade version required.'}
        $directory="$root\updates\$target"
        $setup="XIV_Offline_Setup_$target.exe"
        if($Action -eq 'Download'){
            [IO.Directory]::CreateDirectory($directory) | Out-Null
            Receive-Asset 'checksums.sha256' 65536
            Receive-Asset 'checksums.sha256.sig' 4096
            $null=Get-TrustedHash $directory $setup "$PSScriptRoot\release-public.xml"
            Receive-Asset $setup 2147483648
            Confirm-Setup $directory $setup
            return
        }
    }
    if($LauncherPid -le 0){throw 'Missing launcher process.'}
    $launcher=Get-Process -Id $LauncherPid -ErrorAction SilentlyContinue
    if($launcher -and !$launcher.WaitForExit(30000)){throw 'Launcher still running.'}
    if($Action -eq 'Restore'){
        & "$PSScriptRoot\maintenance.ps1" -Root $root -Restore
    } else {
        Confirm-Setup $directory $setup
        $options='/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /DIR="'+$root+'"'
        if(!(Get-ChildItem -LiteralPath $root -Filter 'unins*.exe')){$options+=' /PORTABLE=1'}
        $process=Start-Process -FilePath "$directory\$setup" -WindowStyle Hidden -ArgumentList $options -Wait -PassThru
        if($process.ExitCode -ne 0){throw "Installer failed ($($process.ExitCode))."}
        if([IO.File]::ReadAllText("$root\VERSION").Trim() -ne "$target"){throw 'Upgrade did not complete.'}
        [IO.File]::Delete("$directory\$setup")
        [IO.File]::WriteAllText("$root\local\upgraded.txt","$target")
    }
    Start-Process -FilePath "$root\XIV_OFFLINE.exe" -WorkingDirectory $root
} catch {
    [IO.File]::WriteAllText("$root\local\update-error.txt",$_.Exception.Message)
    if($Action -in 'Apply','Restore'){
        Add-Type -AssemblyName System.Windows.Forms
        [Windows.Forms.MessageBox]::Show("$_ See local\update-error.txt. Run Restore.cmd for offline recovery.",'XIVHW Offline') | Out-Null
    }
    exit 1
}
