# Runs on the build machine only: installs an "older" version, then the new one, checks the change-over, and uninstalls.
param([string]$Old, [string]$New, [string]$App, [string]$Name, [string]$Id, [string]$Settings, [string]$Shots)
$ErrorActionPreference = 'Stop'
$run = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
$key = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\{$Id}_is1"
$dir = "$env:LOCALAPPDATA\Programs\$Name"
$exe = "$dir\$App.exe"
function Install-Old {
  Start-Process $Old '/VERYSILENT','/SUPPRESSMSGBOXES' -Wait
  if ((Get-ItemProperty $key).DisplayVersion -ne '0.9.0') { throw 'older version did not install' }
  Set-Content "$dir\left-by-old-version.txt" 'x'
  New-Item -Force "HKCU:\Software\$Settings\music" | Out-Null
  Set-ItemProperty "HKCU:\Software\$Settings\music" 'url' 'https://www.bilibili.com/video/keep'
  New-Item -Force $run | Out-Null
  Set-ItemProperty $run $Name "`"$exe`""
}
function Test-New([string]$how) {
  $v = (Get-ItemProperty $key).DisplayVersion
  if ($v -eq '0.9.0') { throw "${how}: older version still registered" }
  if (-not (Test-Path $exe)) { throw "${how}: new version missing" }
  if ((Get-ItemProperty "HKCU:\Software\$Settings\music").url -notlike '*keep') { throw "${how}: settings lost" }
  if ((Get-ItemProperty $run).$Name -notlike "*$dir*") { throw "${how}: start-up entry lost" }
  if (-not (Test-Path "$env:APPDATA\Microsoft\Windows\Start Menu\Programs\$Name.lnk")) { throw "${how}: no Start menu entry" }
  "${how}: 0.9.0 -> $v, settings and start-up entry kept"
}
# 1. silent change-over, with the old version running
Install-Old
Start-Process $exe; Start-Sleep 5
if (-not (Get-Process $App -ErrorAction Ignore)) { throw 'the installed app did not stay open' }
$log = "$env:RUNNER_TEMP\setup-$App.log"
$p = Start-Process $New '/VERYSILENT','/SUPPRESSMSGBOXES',"/LOG=`"$log`"" -Wait -PassThru
Select-String -Path $log -Pattern 'Closing |Uninstalling version|older version is gone' | ForEach-Object Line
if ($p.ExitCode -ne 0) { Get-Content $log -Tail 40; throw 'silent install failed' }
if (-not (Select-String -Path $log -Pattern 'Uninstalling version 0.9.0' -Quiet)) { throw 'the uninstall step did not run' }
Test-New 'silent'
Start-Process (Get-ItemProperty $key).UninstallString.Trim('"') '/VERYSILENT' -Wait; Start-Sleep 3
if ((Test-Path $exe) -or (Test-Path $key)) { throw 'uninstall left the app behind' }
if ((Get-ItemProperty $run).$Name) { throw 'uninstall left the start-up entry behind' }
'uninstall: app, registration and start-up entry removed'
# 2. the same by hand, photographing what a person sees
Install-Old
New-Item -Force -ItemType Directory $Shots | Out-Null
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$shell = New-Object -ComObject WScript.Shell
$p = Start-Process $New -PassThru
$after = 0
for ($i = 0; $i -lt 200 -and -not $p.HasExited; $i++) {
  $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
  $bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
  $g = [System.Drawing.Graphics]::FromImage($bmp); $g.CopyFromScreen(0, 0, 0, 0, $bmp.Size)
  $bmp.Save(("{0}\{1}-{2:d3}.png" -f $Shots, $App, $i)); $g.Dispose(); $bmp.Dispose()
  if ($i -in 6, 14 -and $shell.AppActivate("Setup - $Name")) { $shell.SendKeys('{ENTER}') }
  # both pages are answered; a few pictures after the new version is registered show the last page
  if ((Get-ItemProperty $key -ErrorAction Ignore).DisplayVersion -notin $null, '0.9.0') { if (++$after -gt 10) { break } }
  Start-Sleep -Milliseconds 350
}
Get-Process "$App-windows-setup*" -ErrorAction Ignore | Stop-Process -Force
Test-New 'by hand'
