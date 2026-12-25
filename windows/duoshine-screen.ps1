<#
.SYNOPSIS
Gives DuoShine on Windows a screen of exactly your device's shape, size and speed, with HDR.

.DESCRIPTION
Windows only draws at sizes a screen says it has, so a screen has to be made up. That takes a display driver, and Windows only
accepts signed ones. DuoShine doesn't bring its own: this uses the free Virtual Display Driver (github.com/VirtualDrivers),
tells it your devices' sizes, and sets DuoShine to use it while you play and to put your real screens back afterwards.

In PowerShell as administrator (Bypass, because Windows refuses scripts from the internet otherwise, and only for this one run):

  powershell -ExecutionPolicy Bypass -File .\duoshine-screen.ps1          sets it up (asks before the driver is installed)
  powershell -ExecutionPolicy Bypass -File .\duoshine-screen.ps1 -Undo    puts back the driver's and DuoShine's settings as they were
#>
param([switch]$Undo, [string]$Config = "$env:ProgramFiles\Sunshine\config\sunshine.conf")
$ErrorActionPreference = 'Stop'
$driverFolder = 'C:\VirtualDisplayDriver'
$settings = Join-Path $driverFolder 'vdd_settings.xml'

if (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole('Administrators')) {
    Write-Host 'Please run this in PowerShell as administrator.'; exit 1
}
if (-not (Test-Path $Config)) { Write-Host "DuoShine's settings aren't at $Config. Install DuoShine first, or give the place with -Config."; exit 1 }

function Get-VirtualDisplay { Get-PnpDevice -Class Display -ErrorAction SilentlyContinue | Where-Object FriendlyName -match 'Virtual Display Driver|MttVDD' | Select-Object -First 1 }
function Restart-VirtualDisplay { $d = Get-VirtualDisplay; if ($d) { Disable-PnpDevice -InstanceId $d.InstanceId -Confirm:$false; Start-Sleep 1; Enable-PnpDevice -InstanceId $d.InstanceId -Confirm:$false; Start-Sleep 3 } }

if ($Undo) {
    foreach ($file in $settings, $Config) { if (Test-Path "$file.before-duoshine") { Move-Item "$file.before-duoshine" $file -Force; Write-Host "Put back $file" } }
    Restart-VirtualDisplay; Restart-Service SunshineService -ErrorAction SilentlyContinue
    Write-Host 'Done. The driver itself is still installed; remove it in Windows Settings, Apps, if you want it gone.'; exit
}

if (-not (Get-VirtualDisplay)) {
    Write-Host "The Virtual Display Driver isn't installed. It is free and signed, and adds one made-up screen to Windows."
    if ((Read-Host 'Install it now with winget? [y/N]') -notmatch '^[yY]') { Write-Host 'Nothing was changed.'; exit }
    winget install --id=VirtualDrivers.Virtual-Display-Driver -e
    if (-not (Get-VirtualDisplay)) { Write-Host 'Finish the installation in its own window, then run this again.'; exit }
}

# The screens DuoLight plays on, in their own pixels, wide side first. Add a line for any other.
$sizes = @(
    @(2670, 1878), # iPhone Duo, inner
    @(2034, 1398), # iPhone Duo, outer
    @(1878, 1334), # iPhone Duo, half folded
    @(2752, 2064), # iPad Pro 13-inch
    @(2420, 1668), # iPad Pro 11-inch
    @(3840, 2160), @(2560, 1440), @(1920, 1080)
)
foreach ($file in $settings, $Config) { if ((Test-Path $file) -and -not (Test-Path "$file.before-duoshine")) { Copy-Item $file "$file.before-duoshine" } }

[xml]$xml = Get-Content $settings
$list = $xml.vdd_settings.resolutions
foreach ($size in $sizes) {
    foreach ($scale in 100, 75, 67, 50) { # DuoLight's Sharpness dial
        # Rounded to even numbers the way DuoLight does it.
        $w = [int][math]::Round($size[0] * $scale / 200, [MidpointRounding]::AwayFromZero) * 2; $h = [int][math]::Round($size[1] * $scale / 200, [MidpointRounding]::AwayFromZero) * 2
        if (-not ($list.resolution | Where-Object { [int]$_.width -eq $w -and [int]$_.height -eq $h })) {
            $one = $xml.CreateElement('resolution')
            foreach ($pair in @('width', $w), @('height', $h), @('refresh_rate', 120)) { $e = $xml.CreateElement($pair[0]); $e.InnerText = $pair[1]; [void]$one.AppendChild($e) }
            [void]$list.AppendChild($one)
        }
    }
}
$xml.vdd_settings.colour.HDRPlus = 'false'
$xml.vdd_settings.colour.SDR10bit = 'false'
$xml.vdd_settings.hdr_advanced.hdr10_static_metadata.enabled = 'true'
$xml.Save($settings)
Restart-VirtualDisplay

# DuoShine names displays by an id of its own, which it writes in its log when it starts.
$log = Join-Path (Split-Path $Config) 'sunshine.log'
Restart-Service SunshineService -ErrorAction SilentlyContinue; Start-Sleep 6
$id = $null
if (Test-Path $log) {
    $text = Get-Content $log -Raw
    # The newest list of displays in the log, as DuoShine wrote it.
    $lists = [regex]::Matches($text, '(?s)Currently available display devices:\s*(\[.*?\r?\n\])')
    if ($lists.Count) {
        $display = ($lists[$lists.Count - 1].Groups[1].Value | ConvertFrom-Json) | Where-Object { $_.friendly_name -match 'VDD|Virtual' } | Select-Object -First 1
        if ($display) { $id = $display.device_id }
    }
}
$keep = Get-Content $Config | Where-Object { $_ -notmatch '^\s*(output_name|dd_configuration_option|dd_resolution_option|dd_refresh_rate_option|dd_hdr_option|dd_config_revert_on_disconnect)\s*=' }
$new = @('dd_configuration_option = ensure_only_display', 'dd_resolution_option = auto', 'dd_refresh_rate_option = auto', 'dd_hdr_option = auto', 'dd_config_revert_on_disconnect = enabled')
if ($id) { $new = @("output_name = $id") + $new }
Set-Content $Config ($keep + $new)
Restart-Service SunshineService -ErrorAction SilentlyContinue
if ($id) { Write-Host 'Done. While you play, Windows uses only the made-up screen, at your device''s size. Your own screens come back when you leave.' }
else { Write-Host 'Almost done. Open https://localhost:47990, Configuration, Audio/Video, and choose the virtual display under Output Name.' }
