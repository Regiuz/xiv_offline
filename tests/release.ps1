$ErrorActionPreference='Stop'
. "$PSScriptRoot\..\launcher\updates.ps1" -Action Library
function Expect-Failure([scriptblock]$test){
    try { & $test } catch {return}
    throw 'Expected rejection'
}
foreach($bad in '1','1.2','1.2.3-beta','01.1.1','-1.0.1','65536.0.0','1.2.3/../bad'){
    Expect-Failure {Read-Version $bad}
}
$assets=@('checksums.sha256','checksums.sha256.sig','XIV_Offline_Setup_0.10.0.exe') | ForEach-Object {
    @{name=$_;size=123;state='uploaded'}
}
$release=@{tag_name='v0.10.0';draft=$false;prerelease=$false;assets=$assets}
if((Get-Offer $release '0.9.9') -ne '0.10.0 123'){throw 'Numeric version comparison failed.'}
foreach($v in '0.10.0','1.0.0'){if(Get-Offer $release $v){throw 'Offered an older or equal version.'}}
foreach($flag in 'draft','prerelease'){
    $release[$flag]=$true
    if(Get-Offer $release '0.9.9'){throw 'Offered a preview.'}
    $release[$flag]=$false
}
foreach($empty in '',"`r`n`n",([string][char]0+[char]7+[char]9)){
    $release.body=$empty
    if((Get-Offer $release '0.9.9') -ne '0.10.0 123'){throw 'Empty release body changed offer.'}
}
$release.body="First line`r`n`r`nSecond`rThird`nFourth`nFifth"
if((Get-Offer $release '0.9.9') -ne "0.10.0 123`nFirst line`nSecond`nThird"){throw 'Release body line selection failed.'}
$release.body=[string][char]0+'A'+[char]7+'B'+[char]9+'C'+[char]27+'D'
if((Get-Offer $release '0.9.9') -ne "0.10.0 123`nAB CD"){throw 'Release body control sanitization failed.'}
$release.body='Only on newer offers.'
foreach($v in '0.10.0','1.0.0'){if(Get-Offer $release $v){throw 'Attached release notes to a non-offer.'}}
$release.body='A'+[char]0x202E+'B'+[char]0x200B+'C'
if((Get-Offer $release '0.9.9') -cne "0.10.0 123`nABC"){throw 'Invisible formatting characters in offer.'}
$emoji=[char]::ConvertFromUtf32(0x1F600)
$accented='e'+[char]0x0301
$latin=([string][char]0xE9)*96
$release.body=('X'+$emoji*100)+"`n"+('a'+$accented*100)+"`n"+$latin
$offer=Get-Offer $release '0.9.9'
$expected="0.10.0 123`n"+('X'+$emoji*95)+"`n"+('a'+$accented*95)+"`n"+$latin
if($offer -ne $expected){throw 'Release body Unicode truncation failed.'}
$cut=($offer -split "`n")[1]
if([char]::IsHighSurrogate([char]$cut.Substring($cut.Length-1,1))){throw 'Release body split a surrogate pair.'}
$markup='<b>Ship & win</b> $(1+1) <script>alert("x")</script>'
$release.body=$markup
if((Get-Offer $release '0.9.9') -ne "0.10.0 123`n$markup"){throw 'Release body markup was interpreted.'}
$release.assets=$assets[0..1]
Expect-Failure {Get-Offer $release '0.9.9'}
$work=Join-Path $root "build\release-check-$([guid]::NewGuid())"
$null=[IO.Directory]::CreateDirectory($work)
try {
    $file='XIV_Offline_Setup_0.10.0.exe'
    [IO.File]::WriteAllText("$work\$file",'fixture')
    $hash=(Get-FileHash -LiteralPath "$work\$file").Hash.ToLowerInvariant()
    [IO.File]::WriteAllText("$work\checksums.sha256","$hash  $file")
    & "$root\tools\sign-release.ps1" -Directory $work
    Confirm-Setup $work $file
    [IO.File]::AppendAllText("$work\$file",'changed')
    Expect-Failure {Confirm-Setup $work $file}
    [IO.File]::AppendAllText("$work\checksums.sha256",'changed')
    Expect-Failure {Get-TrustedHash $work $file "$root\launcher\release-public.xml"}
    [IO.File]::WriteAllText("$work\package.txt","VERSION"+[Environment]::NewLine+"package.txt")
    [IO.File]::WriteAllText("$work\VERSION",'0.1.0')
    $null=[IO.Directory]::CreateDirectory("$work\local\party")
    [IO.File]::WriteAllText("$work\local\party\test",'saved')
    $lock=[IO.File]::Open("$work\local\lock",'OpenOrCreate','ReadWrite','None')
    try {Expect-Failure {& "$root\launcher\maintenance.ps1" -Root $work -Incoming 0.2.0}}
    finally {$lock.Dispose()}
    & "$root\launcher\maintenance.ps1" -Root $work -Incoming 0.2.0
    [IO.File]::WriteAllText("$work\VERSION",'0.2.0')
    [IO.File]::WriteAllText("$work\local\party\test",'later')
    [IO.File]::WriteAllText("$work\local\extra",'later')
    Expect-Failure {& "$root\launcher\maintenance.ps1" -Root $work -Incoming 0.1.0}
    & "$root\launcher\maintenance.ps1" -Root $work -Restore
    if([IO.File]::ReadAllText("$work\VERSION") -ne '0.1.0' -or
       [IO.File]::ReadAllText("$work\local\party\test") -ne 'saved' -or
       [IO.File]::Exists("$work\local\extra")){throw 'Restore failed.'}
    'Version, metadata, signature, tampering, lock, downgrade and restore checks passed.'
} finally {
    if((Split-Path $work) -eq "$root\build" -and (Split-Path $work -Leaf) -like 'release-check-*'){
        Remove-Item -LiteralPath $work -Recurse -Force
    }
}
