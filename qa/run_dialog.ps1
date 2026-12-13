# Shared dialog run: both copies load a save; the host talks to Xardas (by default at 20 s, before
# the client joins: bots cannot open a dialog once a client is connected), the client joins, gets
# the running dialog announced, joins it ("joinDialogs") and should show and play the lines. qa\analyze_dialog.py reads both logs.
param([Parameter(Mandatory = $true)][string]$Root, [int]$SaveSlot = 2, [int]$Seconds = 120, [int]$ClientAway = 0, [int]$HostTalkAt = 20000, [string]$RewardMode = "all",
      [string]$Dll = (Join-Path $PSScriptRoot "..\Bin\GothicCoop.dll"))
$ErrorActionPreference = "Stop"

function Write-Config($dir, $role, $nick, $startAfter, $talks, $teleports, $join, $pokes = @()) {
    $cfg = [ordered]@{
        server = "127.0.0.1"; port = 1234; nickname = $nick; upnp = $false; storySync = $true; dialogJoin = "key"; rewardMode = $RewardMode
        playersDamageMultipler = 100; npcsDamageMultipler = 100
        toggleGameLogKey = "KEY_P"; toggleGameStatsKey = "KEY_O"
        startServerKey = "KEY_F1"; startConnectionKey = "KEY_F2"
        reinitPlayersKey = "KEY_F3"; revivePlayerKey = "KEY_F4"
        autotest = [ordered]@{ role = $role; allowMultiInstance = $true; startAfterMs = $startAfter; reportEveryMs = 1000
            loadSave = $SaveSlot; storyEveryMs = 5000; nearRadius = 3000; talks = $talks; teleports = $teleports; joinDialogs = $join; pokes = $pokes }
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
$away = @(, @(15000, $ClientAway, 0, 0, 0, 0))
Write-Config "$Root\G2A-1" "server" "Host" 3000 @(, @($HostTalkAt, "NONE_100_XARDAS", 3)) @() $false @(@(40000, "xp", "", 100), @(41000, "item", "ITMI_GOLD", 50), @(42000, "item", "ITPO_HEALTH_01", 2))
# (no $( ) around the teleport list: PowerShell would flatten the nested array)
if ($ClientAway -le 0) { $away = @() }
Write-Config "$Root\G2A-2" "client" "Friend" 8000 @() $away $true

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
python -I "$PSScriptRoot\analyze_dialog.py" "$Root\G2A-1\System\GothicCoopTest.log" "$Root\G2A-2\System\GothicCoopTest.log"
