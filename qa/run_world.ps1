# World state runs. Default: the goblin case: both copies load a save; the client goes to Cavalorn's spot
# first (its own game spawns the monsters there), the host arrives later and kills the goblins
# there the way another NPC would. qa\analyze_world.py checks that the client's goblins die too
# and that client-only extra copies are removed. spawnAroundPlayers is off unless -SpawnAround: with it
# the host already has the goblins when the client arrives, and Cavalorn kills them before the host comes.
param([Parameter(Mandatory = $true)][string]$Root, [int]$SaveSlot = 2, [int]$Seconds = 140, [string]$Kind = "YGOBBO_GREEN", [int]$KillAt = 95000, [switch]$ExtraOnClient, [switch]$Mobs, [switch]$SpawnAround,
      [string]$Dll = (Join-Path $PSScriptRoot "..\Bin\GothicCoop.dll"))
$ErrorActionPreference = "Stop"
$cavalorn = @(24922, 3368, -21047)

function Write-Config($dir, $role, $nick, $startAfter, $teleports, $pokes) {
    $cfg = [ordered]@{
        server = "127.0.0.1"; port = 1234; nickname = $nick; upnp = $false; storySync = $true; spawnAroundPlayers = [bool]$SpawnAround
        playersDamageMultipler = 100; npcsDamageMultipler = 100
        toggleGameLogKey = "KEY_P"; toggleGameStatsKey = "KEY_O"
        startServerKey = "KEY_F1"; startConnectionKey = "KEY_F2"
        reinitPlayersKey = "KEY_F3"; revivePlayerKey = "KEY_F4"
        autotest = [ordered]@{ role = $role; allowMultiInstance = $true; startAfterMs = $startAfter; reportEveryMs = 1000
            loadSave = $SaveSlot; nearRadius = 3000; teleports = $teleports; pokes = $pokes }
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
$hostTp = @(, @(70000, ($cavalorn[0] + 200), $cavalorn[1], $cavalorn[2], 0, 1))
$clientTp = @(, @(40000, $cavalorn[0], $cavalorn[1], $cavalorn[2], 0, 1))
$kill = @(, @($KillAt, "kill", $Kind, 0))
if ($Mobs) {
    # -Mobs: both go to the city market; the host takes from a chest, toggles a door, unlocks one;
    # then the client takes from a chest
    $market = @(8360, 330, -2800)   # next to a chest near the market (chest:413:14:-140)
    $hostTp = @(, @(30000, $market[0], $market[1], $market[2], 0, 1))
    $clientTp = @(, @(30000, ($market[0] + 150), $market[1], $market[2], 0, 1))
    $kill = @(@(45000, "chestTake", "", 0), @(50000, "doorToggle", "", 0), @(55000, "unlock", "", 0))
}
Write-Config "$Root\G2A-1" "server" "Host" 3000 $hostTp $kill
$extra = if ($Mobs) { @(@(70000, "chestTake", "", 0), @(71000, "doorToggle", "", 0)) } elseif ($ExtraOnClient) { @(@(50000, "spawn", $Kind, 0), @(51000, "spawn", $Kind, 0)) } else { @() }
Write-Config "$Root\G2A-2" "client" "Friend" 8000 $clientTp $extra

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
if ($Mobs) { python -I "$PSScriptRoot\analyze_mobs.py" "$Root\G2A-1\System\GothicCoopTest.log" "$Root\G2A-2\System\GothicCoopTest.log"; return }
python -I "$PSScriptRoot\analyze_world.py" "$Root\G2A-1\System\GothicCoopTest.log" "$Root\G2A-2\System\GothicCoopTest.log" $Kind
