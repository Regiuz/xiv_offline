param([Parameter(Mandatory)][string]$Directory,[Parameter(Mandatory)][string]$Version)
$ErrorActionPreference='Stop'
$targetVersion=$Version
. "$PSScriptRoot\..\launcher\updates.ps1" -Action Library
$name="XIV_Offline_Setup_$targetVersion.exe"
Confirm-Setup $Directory $name
$folder=Join-Path $root "build\installer test $([guid]::NewGuid())"
$log=Join-Path $root 'build\installer-test.log'
function Install-Test {
    $options='/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /PORTABLE=1 /NOICONS /DIR="'+$folder+'" /LOG="'+$log+'"'
    $p=Start-Process -FilePath "$Directory\$name" -ArgumentList $options -WindowStyle Hidden -PassThru -Wait
    if($p.ExitCode){throw "Setup failed ($($p.ExitCode)). See $log."}
}
try {
    Install-Test
    $launcherInfo=(Get-Item -LiteralPath "$folder\XIV_OFFLINE.exe").VersionInfo
    if($launcherInfo.ProductVersion -ne $targetVersion){throw 'Launcher version mismatch.'}
    if($launcherInfo.ProductName -cne 'XIVHW Offline'){throw 'Launcher product name mismatch.'}
    if([IO.Directory]::Exists("$folder\local\database") -or [IO.File]::Exists("$folder\server\Sapphire\bin\xiv_offline_tests.exe")){
        throw 'Package contains developer or player data.'
    }
    $nav="$folder\server\Sapphire\bin\navi"
    $null=[IO.Directory]::CreateDirectory($nav)
    $null=[IO.Directory]::CreateDirectory("$folder\local\party")
    foreach($path in 'local\party\fixture','local\navigation.tsv','server\Sapphire\bin\navi\fixture'){
        [IO.File]::WriteAllText("$folder\$path",'original')
    }
    [IO.File]::WriteAllText("$folder\VERSION",'0.0.0')
    Install-Test
    if([IO.File]::ReadAllText("$folder\VERSION").Trim() -ne $targetVersion){throw 'Version not upgraded.'}
    foreach($path in 'local\party\fixture','local\navigation.tsv','server\Sapphire\bin\navi\fixture'){
        if([IO.File]::ReadAllText("$folder\$path") -ne 'original'){throw "Upgrade changed $path"}
    }
    [IO.File]::WriteAllText("$folder\local\party\fixture",'later')
    & "$folder\launcher\maintenance.ps1" -Root $folder -Restore
    if([IO.File]::ReadAllText("$folder\VERSION").Trim() -ne '0.0.0' -or
       [IO.File]::ReadAllText("$folder\local\party\fixture") -ne 'original'){throw 'Backup mismatch.'}
    'Isolated installer, upgrade, navigation preservation and recovery passed.'
} finally {
    if((Split-Path $folder) -eq "$root\build" -and (Split-Path $folder -Leaf) -like 'installer test *'){
        Remove-Item -LiteralPath $folder -Recurse -Force
    }
}
