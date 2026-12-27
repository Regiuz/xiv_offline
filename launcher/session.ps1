param(
    [switch]$PatchClient,
    [switch]$Smoke,
    [switch]$Refresh,
    [switch]$BuildNavigation,
    [UInt64]$GmCharacterId,
    [ValidateSet('Enable','Disable')][string]$GmAccess
)
$ErrorActionPreference = 'Stop'
if($PatchClient -and $PSBoundParameters.Count -ne 1){throw 'Run the client update separately.'}
if($PSBoundParameters.ContainsKey('GmCharacterId') -or $PSBoundParameters.ContainsKey('GmAccess')){
    if(!$GmCharacterId -or !$GmAccess -or $Smoke -or $Refresh){
        throw 'Specify -GmCharacterId and -GmAccess Enable or Disable as a separate operation.'
    }
    $Refresh = $true
}
if($BuildNavigation -and ($Smoke -or $Refresh)){throw 'Build navigation as a separate operation.'}
$root = Split-Path $PSScriptRoot
$worldName = 'XIVOffline'
$bin = "$root\server\Sapphire\bin"
# Match build.cmd and the launcher's navigation check in a development checkout.
if([IO.File]::Exists("$root\build.cmd") -and [IO.File]::Exists("$root\local\use-release-server")){
    $bin = "$root\build\release-server\bin"
}
$db = "$root\runtime\mariadb"
$save = "$root\local"
$data = "$save\database"
$utf8 = New-Object Text.UTF8Encoding($false)
[IO.Directory]::CreateDirectory($save) | Out-Null
[IO.Directory]::CreateDirectory("$save\party") | Out-Null
$lock = [IO.File]::Open("$save\lock",'OpenOrCreate','ReadWrite','None')
$sessionGuard=[Threading.Mutex]::new($false,'Local\XIV_Offline_Session')
$maintenance=$null
if([Threading.Mutex]::TryOpenExisting('Local\XIV_Offline_Maintenance',[ref]$maintenance)){
    $maintenance.Dispose()
    $lock.Dispose()
    throw 'XIV Offline is updating. Try again once setup has closed.'
}
foreach($folder in 'log','navi','tmp','compiledscripts\cache'){
    [IO.Directory]::CreateDirectory("$bin\$folder") | Out-Null
}
function Write-Text($path,$value) { [IO.File]::WriteAllText($path,$value,$utf8) }
function Write-SessionLog([string]$message) {
    # A reader can temporarily lock the log. Diagnostics must never interrupt service shutdown.
    for($attempt = 0; $attempt -lt 5; $attempt++){
        try {
            [IO.File]::AppendAllText("$save\session.log", $message + [Environment]::NewLine, $utf8)
            return
        } catch [IO.IOException] {
            if($attempt -lt 4){Start-Sleep -Milliseconds 50}
        }
    }
    Write-Warning "Unable to append to session.log. $message"
}
function Status($message, [int]$percent = -1) {
    # Keep the first line human-readable. Only the worker for this Play attempt
    # can update its progress bar, even if a previous status file still exists.
    $message = $message -replace '[\r\n]+',' '
    Write-Text "$save\status.txt" "$message`n$PID $percent"
    Write-SessionLog "$(Get-Date -Format s) $message"
}
function Get-Port([int]$preferred, [int[]]$used) {
    # Try predictable loopback ports before asking Windows for a dynamic one.
    foreach($candidate in (@($preferred) + (44995..45004) + @(0))){
        if($candidate -in $used){continue}
        $l = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback,$candidate)
        $l.ExclusiveAddressUse = $true
        try {
            $l.Start()
            $selected = $l.LocalEndpoint.Port
            if($selected -notin $used){return $selected}
        } catch [Net.Sockets.SocketException] {
            if(!$candidate){throw}
        } finally { $l.Stop() }
    }
    throw 'No distinct local port available. Try again.'
}
function Start-Local($exe,$arguments='') {
    $name = [IO.Path]::GetFileNameWithoutExtension($exe)
    $opts = @{FilePath=$exe;WorkingDirectory=$bin;WindowStyle='Hidden';PassThru=$true
        RedirectStandardOutput="$save\$name.out"; RedirectStandardError="$save\$name.err"}
    if($arguments){$opts.ArgumentList=$arguments}
    $process = Start-Process @opts
    $process | Add-Member -NotePropertyName ServiceName -NotePropertyValue $name
    return $process
}
function Test-Child($child) {
    if($child.HasExited){throw "$($child.ServiceName) stopped unexpectedly. Check local/$($child.ServiceName).out and local/$($child.ServiceName).err."}
}
function Get-ListenerOwner([int]$port) {
    # One snapshot for address, listener and PID. The state name is localized.
    $rows = & "$env:SystemRoot\System32\netstat.exe" -ano -p tcp
    if($LASTEXITCODE){throw 'Cannot check local listeners with netstat.'}
    foreach($row in $rows){
        if($row -match "^\s*TCP\s+127\.0\.0\.1:$port\s+0\.0\.0\.0:0\s+.+?\s+(\d+)\s*$"){
            return [int]$Matches[1]
        }
    }
}
function Wait-Port($child,[int]$port) {
    $name = $child.ServiceName
    $log = if($name -eq 'mariadbd'){'database.log'}else{"$name.out"}
    Write-SessionLog "$(Get-Date -Format s) Waiting for $name (PID $($child.Id)) on 127.0.0.1:$port"
    $timer = [Diagnostics.Stopwatch]::StartNew()
    do {
        Test-Child $child
        $owner = Get-ListenerOwner $port
        if($owner -eq $child.Id){return}
        if($owner){throw "$name port $port is in use by PID $owner."}
        Start-Sleep -Milliseconds 200
    } while($timer.Elapsed.TotalSeconds -lt 60)
    Test-Child $child
    throw "$name did not listen on $port within 60s. See local/$log."
}
function Confirm-GameService($child, [int]$port) {
    # Sapphire's lobby and world both answer a keepalive without creating a
    # player session. This exercises the accept, receive and send handlers.
    $socket = [Net.Sockets.TcpClient]::new()
    try {
        $socket.ReceiveTimeout = 3000
        $socket.SendTimeout = 3000
        $connect = $socket.ConnectAsync([Net.IPAddress]::Loopback,$port)
        if(!$connect.Wait(3000)){throw 'Connection timed out'}
        $stream = $socket.GetStream()
        $sourcePort = $socket.Client.LocalEndPoint.Port
        $now = [DateTimeOffset]::UtcNow
        $id = [Guid]::NewGuid().ToByteArray()
        # CommonNetwork.h: 40-byte frame, 16-byte segment and 8-byte payload.
        $frame = [byte[]]::new(64)
        [BitConverter]::GetBytes(0xE2465DFF41A05252L).CopyTo($frame,0)
        [BitConverter]::GetBytes(0x75C4997B4D642A7FL).CopyTo($frame,8)
        [BitConverter]::GetBytes($now.ToUnixTimeMilliseconds()).CopyTo($frame,16)
        $frame[24] = $frame.Length
        if($child -eq $world){$frame[28] = 1}
        $frame[30] = 1
        $frame[32] = 1
        $frame[40] = 24
        $frame[52] = 7
        [Array]::Copy($id,0,$frame,56,4)
        [BitConverter]::GetBytes([uint32]$now.ToUnixTimeSeconds()).CopyTo($frame,60)
        $stream.Write($frame,0,$frame.Length)
        $reply = [IO.BinaryReader]::new($stream).ReadBytes($frame.Length)
        if($reply.Length -ne $frame.Length -or [BitConverter]::ToUInt32($reply,24) -ne $frame.Length -or
           [BitConverter]::ToUInt16($reply,30) -ne 1 -or [BitConverter]::ToUInt32($reply,40) -ne 24 -or
           [BitConverter]::ToUInt16($reply,52) -ne 8 -or
           [BitConverter]::ToUInt32($reply,56) -ne [BitConverter]::ToUInt32($frame,56)){
            throw 'Unexpected keepalive reply'
        }
        Write-SessionLog "$(Get-Date -Format s) $($child.ServiceName) answered on $port (probe from $sourcePort)"
    } finally { $socket.Dispose() }
}
function Confirm-Services {
    Wait-Port $world $zonePort
    Wait-Port $lobby $lobbyPort
    Wait-Port $api $apiPort
    Wait-Port $maria $port
    $service = 'API'
    $timer = [Diagnostics.Stopwatch]::StartNew()
    do {
        foreach($child in $maria,$api,$lobby,$world){Test-Child $child}
        try {
            $service = 'API'
            $body = @{sId=$login.sId;secret=$keys.secret} | ConvertTo-Json -Compress
            $request = @{Method='Post';Body=$body;ContentType='application/json';TimeoutSec=4}
            $uri = "http://127.0.0.1:$apiPort/sapphire-api/lobby"
            $session = Invoke-RestMethod -Uri "$uri/checkSession" @request
            if($session.result -ne $accountId){throw 'Local account session was not recognized'}
            $characters = Invoke-RestMethod -Uri "$uri/getCharacterList" @request
            if($characters.result -ne 'success'){throw 'Could not load character list'}
            $service = 'world'
            Confirm-GameService $world $zonePort
            $service = 'lobby'
            Confirm-GameService $lobby $lobbyPort
            foreach($child in $maria,$api,$lobby,$world){Test-Child $child}
            return
        } catch {
            Write-SessionLog "$(Get-Date -Format s) $service check failed: $($_.Exception.Message)"
            Status "Waiting for the $service to respond" 95
            Start-Sleep -Milliseconds 300
        }
    } while($timer.Elapsed.TotalSeconds -lt 15)
    throw "Sapphire $service did not respond correctly. See local/session.log."
}
function Invoke-Sql($query) {
    $env:MYSQL_PWD = $keys.root
    try {
        $rows = & "$db\bin\mariadb.exe" --no-defaults --protocol=tcp "--host=127.0.0.1" "-P$port" -uroot -B -N -e $query
        if($LASTEXITCODE){throw 'Database query failed'}
        $rows
    } finally { $env:MYSQL_PWD = $null }
}
function Invoke-Dbm($mode) {
    $m = Start-Local "$bin\dbm.exe" "--mode $mode"
    $m.WaitForExit()
    if($m.ExitCode){throw "Database $mode failed. See local/dbm.out"}
}
function Get-Secret { [guid]::NewGuid().ToString('N') }
function Get-LastOfflineProfile($profiles) {
    # A deleted character can leave both a client profile and a companion roster.
    [uint64]$highest = 0
    if(Test-Path -LiteralPath $profiles){
        foreach($folder in Get-ChildItem -LiteralPath $profiles -Directory -Force -Filter 'FFXIV_CHR0040FF14*'){
            if($folder.Name -match '^FFXIV_CHR(0040FF14[0-9A-F]{8})$'){
                $id = [Convert]::ToUInt64($Matches[1],16)
                if($id -gt $highest){$highest = $id}
            }
        }
    }
    foreach($file in Get-ChildItem -LiteralPath "$save\party" -File){
        if($file.Name -match '^(\d{17})(?:\.|-)'){
            $id = [uint64]$Matches[1]
            if($id -gt $highest -and $id.ToString('X16').StartsWith('0040FF14')){$highest = $id}
        }
    }
    return $highest
}
$ruleLimits = @{questxp=2000;killxp=2000;mapxp=2000;logxp=2000;craftxp=2000;gatherxp=2000;questgil=2000;killgil=9999;lootrolls=10
                fatexp=2000;fategil=2000;fateseals=2000;levexp=2000;levegil=2000;towncount=7;fieldcount=7}
$visitorFlags = @('greetings','visitorquests','visitorduties','visitorcombat','visitorpairs','visitorfates','visitorgrowth')
function Read-Settings {
    $s = @{client='F:\client3.3';clientexe='';dx='11';xp='100';language='1';opening='true';population='5';greetseconds='90'}
    foreach($key in $visitorFlags){$s[$key]='true'}
    $s.greetings='false'
    foreach($key in $ruleLimits.Keys){$s[$key]=$null}
    if(Test-Path "$save\settings.txt"){
        foreach($line in [IO.File]::ReadAllLines("$save\settings.txt")){
            $k,$v=$line -split '=',2
            if($s.ContainsKey($k)){$s[$k]=$v}
        }
    }
    if($s.dx -notin '9','11' -or $s.language -notmatch '^[0-3]$' -or $s.opening -notin 'true','false'){throw 'Invalid launcher settings'}
    foreach($key in $visitorFlags){
        if($s[$key] -cnotin 'true','false'){throw "Invalid visitor setting $key"}
    }
    if($s.greetseconds -notin '30','90','180','300'){throw 'Invalid greeting interval'}
    # Preserve the old shared population and quest rates when upgrading.
    foreach($key in 'towncount','fieldcount'){
        if($null -eq $s[$key]){$s[$key]=$s.population}
    }
    if($null -eq $s.questxp){$s.questxp=$s.xp}
    if($null -eq $s.questgil){$s.questgil='100'}
    if($null -eq $s.levexp){$s.levexp=$s.questxp}
    if($null -eq $s.levegil){$s.levegil=$s.questgil}
    foreach($key in $ruleLimits.Keys){
        if($null -eq $s[$key]){
            $s[$key] = switch($key){
                {$_ -in 'questxp','killxp','mapxp','logxp'} {$s.xp}
                'killgil' {'0'}
                'lootrolls' {'1'}
                default {'100'}
            }
        }
        if($s[$key] -notmatch '^[0-9]{1,4}$' -or [int]$s[$key] -gt $ruleLimits[$key]){throw "Invalid rule $key"}
    }
    $s
}
function Write-Config {
    $sqpack = "$game\sqpack".Replace('\','/')
    if($sqpack -match '[;\r\n]'){throw 'Unsupported client path'}
    Write-Text "$bin\config\global.ini" @"
[Database]
Host = 127.0.0.1
Port = $port
Database = sapphire
Username = xiv
Password = $($keys.app)
SyncThreads = 2
AsyncThreads = 2
[General]
ServerSecret = $($keys.secret)
DataPath = $sqpack
WorldID = 67
DefaultGMRank = 0
LogLevel = 2
LogFilter = 0
[Network]
ZoneHost = 127.0.0.1
ZonePort = $zonePort
LobbyHost = 127.0.0.1
LobbyPort = $lobbyPort
RestHost = 127.0.0.1
RestPort = $apiPort
"@
    Write-Text "$bin\config\api.ini" "[Network]`nListenIp = 127.0.0.1`nListenPort = $apiPort`n"
    Write-Text "$bin\config\lobby.ini" "[Lobby]`nWorldName = $worldName`nAllowNoSessionConnect = false`n[Network]`nListenIp = 127.0.0.1`nListenPort = $lobbyPort`n"
    $ini = [IO.File]::ReadAllText("$bin\config\world.ini.default")
    $ini = $ini.Replace('0.0.0.0','127.0.0.1').Replace('54992',"$zonePort").Replace('SkipOpening = true',"SkipOpening = $($settings.opening)").Replace('HotSwap = true','HotSwap = false')
    $ini = $ini -replace '(?m)^MotD = .*$', "WorldName = $worldName`nMotD = Welcome to $worldName."
    Write-Text "$bin\config\world.ini" $ini
}
function Start-Database {
    if(!(Test-Path "$data\mysql")){
        if(Test-Path $data){throw 'Incomplete database directory. Preserved for recovery.'}
        Status 'Creating your local database' 5
        $init = Start-Local "$db\bin\mariadb-install-db.exe" "--datadir=`"$data`" --password=$($keys.root)"
        $null=$init.Handle
        $init.WaitForExit()
        if($init.ExitCode -ne 0 -or ![IO.File]::Exists("$data\mysql\db.frm")){throw 'Database setup failed. See local/mariadb-install-db.err'}
    }
    Status 'Starting the local database' 10
    $script:maria = Start-Local "$db\bin\mariadbd.exe" "--no-defaults --basedir=`"$db`" --datadir=`"$data`" --port=$port --bind-address=127.0.0.1 --innodb-buffer-pool-size=128M --wait-timeout=86400 --log-error=`"$save\database.log`""
    Wait-Port $maria $port
    $actual = Invoke-Sql 'select @@datadir'
    if($actual.Replace('\\','\').TrimEnd('\') -ne $data){throw 'Unexpected database directory'}
    Invoke-Sql "CREATE DATABASE IF NOT EXISTS sapphire; CREATE USER IF NOT EXISTS 'xiv'@'localhost' IDENTIFIED BY '$($keys.app)'; GRANT ALL ON sapphire.* TO 'xiv'@'localhost';"
    $tables = Invoke-Sql "select count(*) from information_schema.tables where table_schema='sapphire'"
    if([int]$tables -eq 0){
        Status 'Installing Sapphire world data' 15
        Invoke-Dbm initialize
    } else {
        $done = @(Invoke-Sql 'SELECT MigrationName FROM sapphire.__Migration')
        $pending = Get-ChildItem "$bin\sql\migrations" -Filter '*.sql' | Where-Object {$_.Name -notin $done}
        if($pending){
            Status 'Backing up before migration' 15
            $backup = "$save\backup-$(Get-Date -Format yyyyMMdd-HHmmss).sql"
            $env:MYSQL_PWD=$keys.root
            try {
                & "$db\bin\mariadb-dump.exe" --no-defaults --protocol=tcp "--host=127.0.0.1" "-P$port" -uroot "--result-file=$backup" sapphire
                if($LASTEXITCODE){throw 'Backup failed. Migration cancelled.'}
            } finally { $env:MYSQL_PWD=$null }
            Status 'Updating world data' 18
            Invoke-Dbm migrate
        }
    }
}
function Start-World {
    Status "Loading $worldName" 40
    $script:world = Start-Local "$bin\server.exe"
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $stage = 40
    while(!$ready.WaitOne(200)){
        foreach($child in $maria,$api,$lobby,$world){Test-Child $child}
        if($timer.Elapsed.TotalSeconds -ge 120){throw 'World startup timed out. Check local/server.out.'}
        # Console milestones only refine the display. They never authorize launch.
        if($stage -lt 80){
            $log = Get-Content -LiteralPath "$save\server.out" -Raw -ErrorAction SilentlyContinue
            if($log -match 'TerritoryMgr: Setting up zones'){
                Status 'Loading zones and navigation' 80
                $stage = 80
            } elseif($stage -lt 70 -and $log -match 'InstanceObjectCache ready'){
                Status 'Loading actions and quests' 70
                $stage = 70
            } elseif($stage -lt 50 -and $log -match 'Setting up InstanceObjectCache'){
                Status 'Loading maps and objects' 50
                $stage = 50
            }
        }
    }
    # The world binds its port before finishing manager initialization.
    # Require the session-specific ready event above AND the owned listeners.
    Status 'Verifying local services' 95
    Confirm-Services
}
function Save-Characters {
    $rows = @(Invoke-Sql "SELECT c.CharacterId, c.Name, COALESCE(c.GMRank, 0) FROM sapphire.charainfo c JOIN sapphire.accounts a ON a.account_id=c.AccountId WHERE a.account_name='offline' AND c.CharacterId IS NOT NULL ORDER BY c.Name")
    $snapshot = "$save\characters.tsv"
    Write-Text "$snapshot.new" ($rows -join "`n")
    if([IO.File]::Exists($snapshot)){[IO.File]::Replace("$snapshot.new",$snapshot,[System.Management.Automation.Language.NullString]::Value)}
    else{[IO.File]::Move("$snapshot.new",$snapshot)}
}
function Update-CharacterList {
    if(!$refreshRequest.WaitOne(0)){return}
    try {
        Save-Characters
        $refreshDone.Set() | Out-Null
    } catch {
        # A failed refresh must never stop the game or its services.
        Write-SessionLog "Character refresh failed. $_"
        $refreshError.Set() | Out-Null
    }
}
if($PatchClient){
    try {
        $patchSignal = [Threading.EventWaitHandle]::new($false,'ManualReset',"Local\XIVOffline.$PID.patch")
        Status 'Checking game files' 0
        . "$PSScriptRoot\patch.ps1"
        $settings = Read-Settings
        $game = [IO.Path]::GetFullPath((Join-Path $settings.client 'game'))
        $navReceipt = "$save\navigation.tsv"
        Restore-ClientSwap $game
        $plan = Get-ClientPlan $game
        if(!$plan.Steps.Count){
            Status 'Client is up to date.'
            exit 20
        }
        $result = Invoke-ClientUpdate $game $plan
        Status $result
        exit 0
    } catch {
        Write-SessionLog "$_ $($_.ScriptStackTrace)"
        Status $_.Exception.Message
        exit 1
    } finally {
        if($patchSignal){$patchSignal.Dispose()}
        $lock.Dispose()
    }
}
$failed=$null
try {
    Write-SessionLog "Server directory $bin"
    if(![IO.File]::Exists("$bin\server.exe")){throw "Missing $bin\server.exe. Build the server before starting a session."}
    . "$PSScriptRoot\navigation.ps1"
    if($BuildNavigation){
        $navSignal = [Threading.EventWaitHandle]::new($false,'ManualReset',"Local\XIVOffline.$PID.navigation")
    }
    Status 'Checking game files' 0
    $settings = Read-Settings
    $game = Join-Path $settings.client 'game'
    . "$PSScriptRoot\patch.ps1"
    if((Get-ClientPlan $game).Steps.Count){throw 'Update this client in the launcher before starting a session.'}
    if($BuildNavigation){
        Build-Navigation
        return
    }
    if(!$Refresh -and !$Smoke){
        # Only Play needs an executable. Game data and the working directory stay under the selected client.
        if($settings.clientexe){
            $exe = $settings.clientexe
            if($exe -notmatch '^[A-Za-z]:[\\/]' -or [IO.Path]::GetExtension($exe) -ine '.exe' -or ![IO.File]::Exists($exe)){
                throw 'Invalid client executable. In Options, choose an existing local .exe or click Reset.'
            }
        } else {
            $exe = if($settings.dx -eq '11'){"$game\ffxiv_dx11.exe"}else{"$game\ffxiv.exe"}
            if(![IO.File]::Exists($exe)){throw 'Client executable not found. Check Graphics or choose a client executable in Options.'}
        }
        if(!(Test-NavigationReady)){throw 'Navigation required. Choose Options > Build navigation before playing.'}
    }
    if(!(Test-Path "$save\keys.json")){
        if(Test-Path $data){throw 'Missing database credentials. Existing world preserved.'}
        Write-Text "$save\keys.json" (@{root=Get-Secret;app=Get-Secret;secret=Get-Secret;account=Get-Secret} | ConvertTo-Json)
    }
    $keys = Get-Content "$save\keys.json" -Raw | ConvertFrom-Json
    $lobbyPort=Get-Port 54994
    $port=Get-Port 44990 $lobbyPort
    $apiPort=Get-Port 44991 @($port,$lobbyPort)
    $zonePort=Get-Port 44992 @($port,$apiPort,$lobbyPort)
    Write-SessionLog "$(Get-Date -Format s) Loopback ports: database=$port api=$apiPort lobby=$lobbyPort world=$zonePort"
    Write-Config
    Start-Database
    if($GmAccess){
        # The exclusive session lock keeps a logout save from undoing the rank change.
        $rank = if($GmAccess -eq 'Enable'){90}else{0}
        $owner = "FROM sapphire.charainfo c JOIN sapphire.accounts a ON a.account_id=c.AccountId WHERE a.account_name='offline' AND c.CharacterId=$GmCharacterId"
        if((Invoke-Sql "SELECT COUNT(*) $owner") -ne 1){throw 'Unknown offline character ID'}
        Invoke-Sql "UPDATE sapphire.charainfo c JOIN sapphire.accounts a ON a.account_id=c.AccountId SET c.GMRank=$rank WHERE a.account_name='offline' AND c.CharacterId=$GmCharacterId"
        if((Invoke-Sql "SELECT c.GMRank $owner") -ne $rank){throw 'Could not verify GM rank'}
        Write-Output "Character $GmCharacterId now has GM rank $rank."
    }
    Status 'Reading characters' 20
    Save-Characters
    if(!$Refresh){
        $env:XIV_OFFLINE_SESSION="Local\XIVOffline-$(Get-Secret)"
        $profiles = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'My Games\FINAL FANTASY XIV - A Realm Reborn'
        $env:XIV_OFFLINE_LAST_PROFILE = (Get-LastOfflineProfile $profiles).ToString()
        if($Smoke){
            . "$root\tests\smoke.ps1"
            Invoke-ServerTests
        }
        $env:XIV_OFFLINE_PALACE_DIR = Join-Path $save 'palace'
        foreach($key in $ruleLimits.Keys){
            [Environment]::SetEnvironmentVariable("XIV_OFFLINE_$($key.ToUpperInvariant())",$settings[$key])
        }
        foreach($key in $visitorFlags){
            [Environment]::SetEnvironmentVariable("XIV_OFFLINE_$($key.ToUpperInvariant())",$settings[$key])
        }
        $env:XIV_OFFLINE_GREETSECONDS=$settings.greetseconds
        # Sapphire's lobby still opens the wake event on character selection.
        # The world will already be initialized and its ready event signaled.
        foreach($name in 'wake','ready','stop','active'){
            Set-Variable -Name $name -Value ([Threading.EventWaitHandle]::new($false,'ManualReset',"$env:XIV_OFFLINE_SESSION.$name"))
        }
        Status 'Starting the Sapphire API' 25
        $api=Start-Local "$bin\api.exe"
        Wait-Port $api $apiPort
        Status 'Signing in locally' 30
        $endpoint = if((Invoke-Sql "SELECT count(*) FROM sapphire.accounts WHERE account_name='offline'") -eq '0'){'createAccount'}else{'login'}
        $payload=@{username='offline';pass=$keys.account}|ConvertTo-Json -Compress
        $login=Invoke-RestMethod -Uri "http://127.0.0.1:$apiPort/sapphire-api/lobby/$endpoint" -Method Post -Body $payload -ContentType 'application/json' -TimeoutSec 15
        if(!$login.sId -or $login.sId -notmatch '^[a-zA-Z0-9]+$'){throw 'Invalid local login response'}
        $accountId = [int](Invoke-Sql "SELECT account_id FROM sapphire.accounts WHERE account_name='offline'")
        if(!$accountId){throw 'Local account not found'}
        Status 'Starting the lobby' 35
        $lobby=Start-Local "$bin\lobby.exe"
        Wait-Port $lobby $lobbyPort
        Start-World
        # Only this session owns the running database and knows its loopback port.
        $refreshRequest = [Threading.EventWaitHandle]::new($false,'AutoReset',"Local\XIVOffline.$PID.refresh")
        $refreshDone = [Threading.EventWaitHandle]::new($false,'AutoReset',"Local\XIVOffline.$PID.done")
        $refreshError = [Threading.EventWaitHandle]::new($false,'AutoReset',"Local\XIVOffline.$PID.error")
        if($Smoke){
            Test-LocalSession
        } else {
            $params = @("DEV.TestSID=$($login.sId)",'DEV.UseSqPack=1','DEV.DataPathType=1')
            foreach($i in 1..8){$params += "DEV.LobbyHost0$i=127.0.0.1"; $params += "DEV.LobbyPort0$i=$lobbyPort"}
            $params += 'SYS.Region=3',"language=$($settings.language)",'version=1.0.0.0','DEV.MaxEntitledExpansionID=1','DEV.GMServerHost=127.0.0.1'
            Status 'Opening the game' 100
            $client=Start-Process -FilePath $exe -WorkingDirectory $game -ArgumentList $params -PassThru
            # The HUD inherits this session's channel and exits with this exact client.
            try {
                Start-Process -WindowStyle Hidden -FilePath "$root\XIV_OFFLINE.exe" -WorkingDirectory $root -ArgumentList @('--palace-hud', $client.Id)
            } catch {
                Write-SessionLog "Palace HUD unavailable. $($_.Exception.Message)"
            }
            $last=''
            while(!$client.WaitForExit(300)){
                foreach($child in $maria,$api,$lobby,$world){Test-Child $child}
                Update-CharacterList
                $state=if($active.WaitOne(0)){'active'}else{'asleep'}
                if(!$last -and $state -eq 'asleep'){
                    $client.Refresh()
                    if(!$client.MainWindowHandle){continue}
                }
                if($state -ne $last){Status "Lobby ready. World $state."; $last=$state}
            }
            Status 'Waiting for character save and logout'
            for($i=0;$i -lt 50 -and $active.WaitOne(0);$i++){Start-Sleep -Milliseconds 500}
            if($client.ExitCode){throw "Client exited with code $($client.ExitCode)"}
        }
    }
} catch {
    $failed=$_.Exception.Message
    Write-SessionLog "$_ $($_.ScriptStackTrace)"
} finally {
    foreach($signal in $refreshRequest,$refreshDone,$refreshError){if($signal){$signal.Dispose()}}
    if(!$BuildNavigation){Status 'Closing local services'}
    if($stop){$stop.Set() | Out-Null}
    if($world -and !$world.WaitForExit(15000)){$world.Kill(); $failed='World shutdown timed out. Check logs.'}
    foreach($child in $lobby,$api){if($child -and !$child.HasExited){$child.Kill();$child.WaitForExit()}}
    if($maria -and !$maria.HasExited){
        try {
            if((Get-ListenerOwner $port) -eq $maria.Id){
                try { Save-Characters } catch { Write-SessionLog "$_" }
                Invoke-Sql 'SHUTDOWN'
            }
        } catch { Write-SessionLog "$_" }
        if(!$maria.WaitForExit(20000)){
            if($failed){Write-SessionLog 'Database still running. Check local/database.log.'}
            else{$failed='Database still running. Check local/database.log.'}
        }
    }
    if($failed){Status $failed}
    elseif($BuildNavigation){Status 'Navigation verified. Ready to play.'}
    elseif($Refresh -or $Smoke){Status 'Offline.'}
    else{Status 'Offline. Ready to play.'}
    if($navSignal){$navSignal.Dispose()}
    $lock.Dispose()
}
if($failed){exit 1}
