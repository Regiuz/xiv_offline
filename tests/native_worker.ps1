# Windows developer check. Uses a synthetic client and save, no download or live services.
param([string]$LauncherDirectory=(Split-Path $PSScriptRoot))
$ErrorActionPreference='Stop'
$root=Join-Path ([IO.Path]::GetTempPath()) ("XIV worker " + [guid]::NewGuid())
$bin="$root\server\Sapphire\bin"
$client="$root\example client"
$worker="$root\launcher\XIV_worker.exe"
$encoding=New-Object Text.UTF8Encoding($false)
function Put-Text($file,$value){[IO.File]::WriteAllText($file,$value,$encoding)}
function Run-Worker([string]$params,[int]$code=0,[string]$message=''){
    $p=Start-Process -FilePath $worker -ArgumentList $params -WorkingDirectory $root -WindowStyle Hidden -PassThru
    if(!$p.WaitForExit(30000)){throw "Timeout running $params"}
    if($p.ExitCode -ne $code){throw "$params returned $($p.ExitCode) instead of $code"}
    if($message -and !(Select-String -Quiet -SimpleMatch $message "$root\local\status.txt")){throw "Missing $message"}
}
try{
    foreach($d in "$root\local","$root\launcher","$bin\tools","$client\game\sqpack\ffxiv","$client\game\sqpack\ex1"){
        [void][IO.Directory]::CreateDirectory($d)
    }
    Copy-Item "$LauncherDirectory\launcher\XIV_worker.exe" $worker
    Copy-Item "$PSScriptRoot\..\launcher\patches.json" "$root\launcher"
    $release=Get-Content "$root\launcher\patches.json" -Raw | ConvertFrom-Json
    Put-Text "$root\local\settings.txt" "client=$client"
    Put-Text "$client\game\ffxivgame.ver" '2016.02.31.0000.0000'
    Run-Worker 'session -PatchClient' 1 'Invalid version'
    Put-Text "$client\game\ffxivgame.ver" $release.game[-1].version
    Put-Text "$client\game\sqpack\ex1\ex1.ver" $release.ex1[-1].version
    Run-Worker 'session -PatchClient' 20 'Client is up to date.'
    # Simulate interruption between the two native directory moves.
    $id=[guid]::NewGuid().ToString('N')
    $work="$client\.xivoffline-$id"
    [void][IO.Directory]::CreateDirectory("$work\game")
    Put-Text "$work\native-swap" $id
    Put-Text "$client\.xivoffline-recovery" $id
    [IO.Directory]::Move("$client\game","$client\game.before-$id")
    Run-Worker 'session -PatchClient' 20 'Client is up to date.'
    if(Test-Path "$client\.xivoffline-recovery"){throw 'Recovery journal left active'}
    Put-Text "$root\local\settings.txt" "client=$client`nquestxp=2001"
    Run-Worker 'session -Refresh' 1 'Invalid rule'
    Put-Text "$root\local\settings.txt" "client=$client`nquestxp=325"
    [void][IO.Directory]::CreateDirectory("$root\local\database")
    Run-Worker 'session -Refresh' 1 'Missing database credentials'
    if(Test-Path "$root\local\keys.json"){throw 'Replaced existing world credentials'}
    Put-Text "$client\game\ffxiv_dx11.exe" ''
    Run-Worker 'session' 1 'Build navigation'
    # A bad benchmark must not enter the normal session or replace an existing save.
    Put-Text "$root\local\database\preserve" 'ordinary'
    $status = [IO.File]::ReadAllText("$root\local\status.txt")
    Run-Worker '--benchmark invalid --client retail' 1
    Run-Worker '--benchmark field --client both' 1
    Run-Worker '--benchmark-suite renderer --client retail' 1
    if([IO.File]::ReadAllText("$root\local\database\preserve") -ne 'ordinary' -or
       (Test-Path "$root\local\keys.json") -or [IO.File]::ReadAllText("$root\local\status.txt") -ne $status){
        throw 'Benchmark preflight touched the normal save or session.'
    }
    # Simulate one map shared by two territories and verify receipt invalidation.
    $source=@"
using System;
using System.IO;
class FakeExporter {
    public static int Main(string[] args){
        const string prefix="navi/map1/map1.";
        switch(args[2]){
        case "--list":
            Console.WriteLine("1\tzone\tworld/level/map1\tavailable");
            Console.WriteLine("2\tmap1\tworld/LEVEL/MAP1\tavailable");
            return 0;
        case "--verify":
            bool valid=File.Exists(prefix+"nav");
            if(valid) Console.WriteLine("map1\t3\t7");
            Console.WriteLine("Verified "+(valid?1:0)+" of 1 maps for test");
            return valid?0:1;
        case "map1":
            Directory.CreateDirectory("navi/map1");
            foreach(string ext in new[]{"nav","ground","navmesh_cache","visibility"})
                File.WriteAllText(prefix+ext,"fixture");
            return 0;
        default: return 2;
        }
    }
}
"@
    Add-Type -TypeDefinition $source -OutputType ConsoleApplication -OutputAssembly "$bin\tools\nav_export.exe"
    Run-Worker 'session -BuildNavigation' 0 'Navigation verified'
    Run-Worker 'session' 1 'Missing database credentials'
    Put-Text "$bin\navi\map1\map1.nav" 'changed size'
    Run-Worker 'session' 1 'Build navigation'
    # Only the detached helper can overwrite the installed worker during a restore.
    [void][IO.Directory]::CreateDirectory("$root\updates")
    Copy-Item $worker "$root\updates"
    $worker="$root\updates\XIV_worker.exe"
    Put-Text "$root\package.txt" "VERSION`nlauncher/XIV_worker.exe`npackage.txt`n"
    Put-Text "$root\VERSION" '1.2.3'
    Put-Text "$root\local\fixture" 'original'
    Run-Worker ('backup "'+$root+'" 1.2.2') 1
    $lock=[IO.File]::Open("$root\local\lock",'OpenOrCreate','ReadWrite','None')
    try{Run-Worker ('backup "'+$root+'" 1.2.4') 1}finally{$lock.Dispose()}
    Run-Worker ('backup "'+$root+'" 1.2.4')
    Put-Text "$root\VERSION" '1.2.4'
    Put-Text "$root\local\fixture" 'later'
    Run-Worker 'restore'
    if([IO.File]::ReadAllText("$root\VERSION") -ne '1.2.3' -or
       [IO.File]::ReadAllText("$root\local\fixture") -ne 'original' -or
       (Test-Path "$root\local\navigation.tsv")){throw 'Restore failed'}
    'Native preflight, settings, save protection, navigation, backup and restore checks passed.'
}finally{
    if((Split-Path $root) -eq [IO.Path]::GetTempPath().TrimEnd('\') -and (Split-Path $root -Leaf) -like 'XIV worker *'){
        Remove-Item -LiteralPath $root -Recurse -Force
    }
}
