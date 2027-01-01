# A guide and saving: Lares shows the friend the way, both far from the host. Part A: the host saves
# and loads, everybody loads. Part B: both games are closed and started again from that save, the
# friend connects about 20 s after the host. Lares has to wait for the friend each time, not for the host.
# Uses save slot $CoopSlot of the test copies. -Dll <older build> shows the checks failing.
# qa\analyze_guide_save.py reads the logs (kept in $Out).
param([Parameter(Mandatory = $true)][string]$Root, [int]$SaveSlot = 2, [int]$CoopSlot = 7, [switch]$OnlyB, [switch]$Talk,
      [string]$Out = "$Root\qa\session_guide_save",
      [string]$Dll = (Join-Path $PSScriptRoot "..\Bin\GothicCoop.dll"))
$ErrorActionPreference = "Stop"
New-Item -ItemType Directory -Force $Out | Out-Null

function Write-Config($dir, $role, $nick, $startAfter, $teleports, $pokes, $slot) {
    $cfg = [ordered]@{
        server = "127.0.0.1"; port = 1234; nickname = $nick; upnp = $false; storySync = $true; sharedSaves = $true; timeShare = $true
        playersDamageMultipler = 100; npcsDamageMultipler = 100
        toggleGameLogKey = "KEY_P"; toggleGameStatsKey = "KEY_O"
        startServerKey = "KEY_F1"; startConnectionKey = "KEY_F2"
        reinitPlayersKey = "KEY_F3"; revivePlayerKey = "KEY_F4"
        autotest = [ordered]@{ role = $role; allowMultiInstance = $true; startAfterMs = $startAfter; reportEveryMs = 1000
            loadSave = $slot; nearRadius = 3000; storyEveryMs = 3000; teleports = $teleports; pokes = $pokes }
    }
    [IO.File]::WriteAllText("$dir\System\GothicCoopConfig.json", ($cfg | ConvertTo-Json -Depth 6))
}

function Start-Part($part, $seconds, $slot, $h, $ft, $f) {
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
    Write-Config "$Root\G2A-1" "server" "Host" 3000 @() $h $slot
    Write-Config "$Root\G2A-2" "client" "Friend" 8000 $ft $f $slot
    foreach ($n in 1, 2) {
        $file = "$Root\G2A-$n\System\GothicCoopConfig.json"
        $c = Get-Content $file -Raw | ConvertFrom-Json
        $c.autotest | Add-Member watch @("VLK_449_LARES-1"); $c.autotest | Add-Member watchMore $true
        if ($Talk -and $n -eq 2 -and $part -eq "A") { $c.autotest | Add-Member talks @(, @(31000, "VLK_449_LARES", 9)) }
        [IO.File]::WriteAllText($file, ($c | ConvertTo-Json -Depth 6))
    }

    $procs = @()
    $procs += Start-Process "$Root\G2A-1\System\Gothic2.exe" -ArgumentList "-nomenu" -WorkingDirectory "$Root\G2A-1\System" -PassThru
    Start-Sleep 12
    $procs += Start-Process "$Root\G2A-2\System\Gothic2.exe" -ArgumentList "-nomenu" -WorkingDirectory "$Root\G2A-2\System" -PassThru
    $procs | ForEach-Object { $_.Id } | Set-Content "$Root\running_pids.txt"
    $deadline = (Get-Date).AddSeconds($seconds)
    while ((Get-Date) -lt $deadline -and -not ($procs | Where-Object { $_.HasExited })) { Start-Sleep 2 }
    $i = 0
    foreach ($p in $procs) {
        $i++; $p.Refresh()
        if ($p.HasExited) { "copy $i exited early, code $($p.ExitCode)" }
        else { Stop-Process -Id $p.Id -Force; $p.WaitForExit(10000) | Out-Null }
    }
    foreach ($n in 1, 2) { Copy-Item "$Root\G2A-$n\System\GothicCoopTest.log" "$Out\${part}_$n.log" -Force }
}

if (-not $OnlyB) { foreach ($n in 1, 2) { Remove-Item "$Root\G2A-$n\Saves\savegame$CoopSlot" -Recurse -Force -ErrorAction SilentlyContinue } }
# the friend's clock starts about 12 s after the host's
$f = @(@(14000, "goto", "VLK_449_LARES", 150), @(17000, "info", "DIA_LARES_GONOW_ONAR|VLK_449_LARES", 0))
foreach ($t in 20, 23, 26, 74, 77, 80) { $f += , @(($t * 1000), "goto", "VLK_449_LARES", 150) }
# -Talk: the friend is in a dialog when the host saves and still when it loads
if (-not $OnlyB) { Start-Part "A" 98 $SaveSlot @(@(46000, "save", "", $CoopSlot), @(54000, "load", "", $CoopSlot)) @(, @(12000, 100, 0, 0)) $f }
$f = @(); foreach ($t in 36, 39, 42) { $f += , @(($t * 1000), "goto", "VLK_449_LARES", 150) }
Start-Part "B" 60 $CoopSlot @() @() $f
python -I "$PSScriptRoot\analyze_guide_save.py" $Out
