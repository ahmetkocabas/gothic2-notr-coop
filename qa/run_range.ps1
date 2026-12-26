# How far apart can the players be? Both copies load a save, the host stays at the tower,
# the client hops to points 73 m, 130 m, 195 m and 320 m away (spots from a human session).
# -Range 0 keeps the defaults (45 m); otherwise broadcastDistance and the engine's spawn
# ranges are set to that many cm on both copies; -Broadcast sets broadcastDistance separately;
# -SpawnAround turns on spawnAroundPlayers (the host spawns NPCs around every player). qa\analyze_range.py reads the logs.
param([Parameter(Mandatory = $true)][string]$Root, [int]$Range = 0, [int]$Broadcast = 0, [switch]$SpawnAround, [int]$SaveSlot = 2, [int]$Seconds = 175,
      [string]$Dll = (Join-Path $PSScriptRoot "..\Bin\GothicCoop.dll"))
$ErrorActionPreference = "Stop"
$hops = @(
    @(40000, 24922, 3368, -21047, 0, 1),    # next to Cavalorn, 73 m
    @(70000, 17951, 3362, -21080, 0, 1),    # bandits on the path, 130 m
    @(100000, 11299, 1837, -21317, 0, 1),   # bloodflies, 195 m
    @(130000, 9682, 400, -1628, 0, 1)       # city market, 320 m
)

function Write-Config($dir, $role, $nick, $startAfter, $teleports) {
    $cfg = [ordered]@{
        server = "127.0.0.1"; port = 1234; nickname = $nick; upnp = $false; storySync = $true
        playersDamageMultipler = 100; npcsDamageMultipler = 100
        toggleGameLogKey = "KEY_P"; toggleGameStatsKey = "KEY_O"
        startServerKey = "KEY_F1"; startConnectionKey = "KEY_F2"
        reinitPlayersKey = "KEY_F3"; revivePlayerKey = "KEY_F4"
        autotest = [ordered]@{ role = $role; allowMultiInstance = $true; startAfterMs = $startAfter; reportEveryMs = 1000
            loadSave = $SaveSlot; nearRadius = 3000; teleports = $teleports }
    }
    $cfg.spawnAroundPlayers = [bool]$SpawnAround   # on by default in the plugin
    if ($Range -gt 0) {
        $cfg.broadcastDistance = $(if ($Broadcast -gt 0) { $Broadcast } else { $Range })
        $cfg.spawnInsertRange = $Range
        $cfg.spawnRemoveRange = [int]($Range * 1.1)
    }
    [IO.File]::WriteAllText("$dir\System\GothicCoopConfig.json", ($cfg | ConvertTo-Json -Depth 6))
}

if (Test-Path "$Root\running_pids.txt") {
    foreach ($id in Get-Content "$Root\running_pids.txt") {
        $old = Get-Process -Id ([int]$id) -ErrorAction SilentlyContinue
        if ($old -and $old.Path -like "$Root\*") { Stop-Process -Id $old.Id -Force; $old.WaitForExit(10000) | Out-Null }
    }
}
foreach ($n in 1, 2) {
    $sys = "$Root\G2A-$n\System"
    Copy-Item $Dll "$sys\Autorun\GothicCoop.dll" -Force
    Remove-Item "$sys\GothicCoopTest.log", "$sys\GothicCoopStory.json" -ErrorAction SilentlyContinue
}
Write-Config "$Root\G2A-1" "server" "Host" 3000 @()
Write-Config "$Root\G2A-2" "client" "Friend" 8000 $hops

$procs = @()
$procs += Start-Process "$Root\G2A-1\System\Gothic2.exe" -ArgumentList "-nomenu" -WorkingDirectory "$Root\G2A-1\System" -PassThru
Start-Sleep 12
$procs += Start-Process "$Root\G2A-2\System\Gothic2.exe" -ArgumentList "-nomenu" -WorkingDirectory "$Root\G2A-2\System" -PassThru
$procs | ForEach-Object { $_.Id } | Set-Content "$Root\running_pids.txt"
$deadline = (Get-Date).AddSeconds($Seconds)
while ((Get-Date) -lt $deadline -and -not ($procs | Where-Object { $_.HasExited })) { Start-Sleep 2 }
$i = 0
foreach ($p in $procs) {
    $i++; $p.Refresh()
    if ($p.HasExited) { "copy $i exited early, code $($p.ExitCode)" }
    else { Stop-Process -Id $p.Id -Force; $p.WaitForExit(10000) | Out-Null }
}
python -I "$PSScriptRoot\analyze_range.py" "$Root\G2A-1\System\GothicCoopTest.log" "$Root\G2A-2\System\GothicCoopTest.log"
