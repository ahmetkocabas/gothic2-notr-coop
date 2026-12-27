# What dialogs do to NPCs, guild, fights and spawns, for both players (saved game, chapter 1).
# The bots run the game's own dialog functions ("info" pokes). The friend, far from the host: Lares
# guides it to the farm, it joins the militia, Rosi follows it, Moe attacks it. The host: Bartok
# starts the hunt (three new wolves). -Off turns npcShare off (how it was before).
# qa\analyze_npc.py reads both logs.
param([Parameter(Mandatory = $true)][string]$Root, [int]$SaveSlot = 2, [int]$CoopSlot = 6, [int]$Seconds = 122, [switch]$Off, [switch]$FightOnly,
      [string]$Dll = (Join-Path $PSScriptRoot "..\Bin\GothicCoop.dll"))
$ErrorActionPreference = "Stop"

function Write-Config($dir, $role, $nick, $startAfter, $teleports, $pokes) {
    $cfg = [ordered]@{
        server = "127.0.0.1"; port = 1234; nickname = $nick; upnp = $false; storySync = $true; sharedSaves = $true; timeShare = $true
        playersDamageMultipler = 100; npcsDamageMultipler = 100
        toggleGameLogKey = "KEY_P"; toggleGameStatsKey = "KEY_O"
        startServerKey = "KEY_F1"; startConnectionKey = "KEY_F2"
        reinitPlayersKey = "KEY_F3"; revivePlayerKey = "KEY_F4"
        autotest = [ordered]@{ role = $role; allowMultiInstance = $true; startAfterMs = $startAfter; reportEveryMs = 1000
            loadSave = $SaveSlot; nearRadius = 3000; storyEveryMs = 3000; teleports = $teleports; pokes = $pokes }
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
$watch = @("VLK_449_LARES-1", "BAU_936_ROSI-1", "VLK_432_MOE-1", "VLK_440_BARTOK-1", "PAL_203_LOTHAR-1")
Write-Config "$Root\G2A-1" "server" "Host" 3000 @(, @(20000, 100, 0, 0)) @(, @(80000, "info", "DIA_BARTOK_HUNTNOW_INFO|VLK_440_BARTOK", 0))
# the friend walks out of Rosi's house step by step (a jump behind a wall sends her through another door)
$walk = @(@(12000, 100, 0, 0), @(45000, 57647, 2060, -1733, 0, 1), @(49000, 58127, 2150, -2177, 0, 1), @(53000, 58453, 2160, -3106, 0, 1), @(56000, 58677, 2060, -3719, 0, 1), @(92000, 1190, -60, -1357, 0, 1))
$f = @(@(14000, "goto", "VLK_449_LARES", 150), @(18000, "info", "DIA_LARES_GONOW_ONAR|VLK_449_LARES", 0))
foreach ($t in 21, 24, 27, 30, 33) { $f += , @(($t * 1000), "goto", "VLK_449_LARES", 150) }
$f += , @(36000, "info", "DIA_ANDRE_JOIN_YES|MIL_311_ANDRE", 0)
$f += @(@(39000, "goto", "BAU_936_ROSI", 150), @(42000, "goto", "BAU_936_ROSI", 150))
$f += , @(43000, "info", "DIA_ROSI_HILFE_INFO|BAU_936_ROSI", 0)
$f += @(@(61000, "goto", "VLK_432_MOE", 200), @(64000, "goto", "VLK_432_MOE", 200))
$f += , @(82000, "info", "DIA_MOE_HALLO_PRUEGEL|VLK_432_MOE", 0)
if ($FightOnly) {
    $Seconds = 66
    # after the attack began: to the open spot where Moe stood
    $walk = @(@(12000, 100, 0, 0), @(36000, 1190, -60, -1357, 0, 1))
    $f = @(@(14000, "goto", "VLK_432_MOE", 200), @(28000, "info", "DIA_MOE_HALLO_PRUEGEL|VLK_432_MOE", 0))
}
Write-Config "$Root\G2A-2" "client" "Friend" 8000 $walk $f
foreach ($n in 1, 2) {
    $file = "$Root\G2A-$n\System\GothicCoopConfig.json"
    $c = Get-Content $file -Raw | ConvertFrom-Json
    $c.autotest | Add-Member watch $watch
    $c | Add-Member npcShare (-not $Off)
    [IO.File]::WriteAllText($file, ($c | ConvertTo-Json -Depth 6))
}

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
python -I "$PSScriptRoot\analyze_npc.py" "$Root\G2A-1\System" "$Root\G2A-2\System"
