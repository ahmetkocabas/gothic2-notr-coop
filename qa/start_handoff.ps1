# Starts both copies for a person to test: both load a save, the host starts the server, the client
# connects, both are teleported to the city market; then the bot does nothing more. The host window
# goes to the left edge of the screen, the friend window to the right edge. The games keep running
# (pids in running_pids.txt). F7 = developer menu. D:\GothicCoop\oyna.bat runs this.
# -LaresGuide: 30 s after the load the host sets the two story variables Lares needs before he shows the
# way to Onar's farm (normally a longer quest); the story sync brings them to the friend.
param([Parameter(Mandatory = $true)][string]$Root, [int]$SaveSlot = 2,
      [string]$Dll = "", [switch]$LaresGuide)
$ErrorActionPreference = "Stop"
# $PSScriptRoot is empty in a parameter default under Windows PowerShell 5.1
if (-not $Dll) { $Dll = Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) "..\Bin\GothicCoop.dll" }
$market = @(8360, 330, -2800)

function Write-Config($dir, $role, $nick, $startAfter, $tp) {
    $cfg = [ordered]@{
        server = "127.0.0.1"; port = 1234; nickname = $nick; upnp = $false; storySync = $true
        rewardMode = "all"; worldSync = $true; sharedSaves = $true; devMenu = $true
        playersDamageMultipler = 100; npcsDamageMultipler = 100
        toggleGameLogKey = "KEY_P"; toggleGameStatsKey = "KEY_O"
        startServerKey = "KEY_F1"; startConnectionKey = "KEY_F2"
        reinitPlayersKey = "KEY_F3"; revivePlayerKey = "KEY_F4"
        autotest = [ordered]@{ role = $role; allowMultiInstance = $true; startAfterMs = $startAfter; reportEveryMs = 1000
            loadSave = $SaveSlot; nearRadius = 3000; teleports = @(, $tp) }
    }
    if ($LaresGuide -and $role -eq "server") {
        $cfg.autotest.pokes = @(@(30000, "int", "LARES_CANBRINGSCTOPLACES", 1), @(30000, "int", "LARES_WAYTOONAR", 1))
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
Write-Config "$Root\G2A-1" "server" "Host" 3000 @(20000, $market[0], $market[1], $market[2], 0, 1)
Write-Config "$Root\G2A-2" "client" "Friend" 8000 @(20000, ($market[0] + 150), $market[1], $market[2], 0, 1)
$procs = @()
$procs += Start-Process "$Root\G2A-1\System\Gothic2.exe" -ArgumentList "-nomenu" -WorkingDirectory "$Root\G2A-1\System" -PassThru
Start-Sleep 12
$procs += Start-Process "$Root\G2A-2\System\Gothic2.exe" -ArgumentList "-nomenu" -WorkingDirectory "$Root\G2A-2\System" -PassThru
$procs | ForEach-Object { $_.Id } | Set-Content "$Root\running_pids.txt"

# window placement: host left, friend right (the games run windowed, 800x600)
Add-Type -AssemblyName System.Windows.Forms
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class WinPlace {
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);
}
"@
$screen = [System.Windows.Forms.Screen]::PrimaryScreen.WorkingArea
$placed = @()
function Move-GameWindow($p, $left) {
    $r = New-Object WinPlace+RECT
    [WinPlace]::GetWindowRect($p.MainWindowHandle, [ref]$r) | Out-Null
    $w = $r.R - $r.L
    $x = if ($left) { $screen.Left } else { $screen.Right - $w }
    # 0x0001 = keep the size, 0x0040 = show
    [WinPlace]::SetWindowPos($p.MainWindowHandle, [IntPtr]::Zero, $x, $screen.Top, 0, 0, 0x0001 -bor 0x0040) | Out-Null
    return ("{0}x{1} at x={2}" -f $w, ($r.B - $r.T), $x)
}
# The game puts its window back to the top left corner while it starts, so wait until the save is
# loaded (the log says so) and place the windows then; once more a little later to be sure.
foreach ($i in 0, 1) {
    $p = $procs[$i]
    $log = "$Root\G2A-$($i + 1)\System\GothicCoopTest.log"
    for ($t = 0; $t -lt 120; $t++) {
        $p.Refresh()
        if ($p.HasExited -or ((Test-Path $log) -and (Select-String -Path $log -Pattern '"event":"save_loaded"' -Quiet))) { break }
        Start-Sleep 1
    }
}
Start-Sleep 3
foreach ($round in 1, 2) {
    $placed = @()
    foreach ($i in 0, 1) {
        $p = $procs[$i]; $p.Refresh()
        if ($p.HasExited -or $p.MainWindowHandle -eq [IntPtr]::Zero) { $placed += "copy $($i + 1): no window"; continue }
        $placed += (@("Host (left)", "Friend (right)")[$i] + ": " + (Move-GameWindow $p ($i -eq 0)))
    }
    if ($round -eq 1) { Start-Sleep 8 }
}
"started: $($procs.Id -join ', ')"
$placed
