<#
Tries DuoShine's installer on a Windows that nobody needs afterwards, such as GitHub's: without Sunshine, over the official
.exe it is based on, or after uninstalling the official .msi, as Sunshine's own guide asks between two kinds of installer. Then
it uninstalls DuoShine, lists what is left, and goes back to the official Sunshine. No driver is installed and
nothing is streamed. As administrator:   try_windows.ps1 -Installer duoshine-windows-installer.exe -Before none|exe|msi
#>
param([Parameter(Mandatory)][string]$Installer, [ValidateSet('none', 'exe', 'msi')][string]$Before = 'none')
$ErrorActionPreference = 'Stop'; $PSNativeCommandUseErrorActionPreference = $false
$Installer = (Resolve-Path $Installer).Path
$release = (Get-Content "$PSScriptRoot/../../SUNSHINE.json" -Raw | ConvertFrom-Json).release
$sums = @{ exe = '25266f759e2ea974a31d9520ca8756f08ed643f250e00b170491b2fd0cfb4d17'; msi = 'e7208b11a4ab9dd89871133a054bbb8dc55dfbba408227b0eccab22c60b273a2' } # of v2026.516.143833
$at = "$env:ProgramFiles\Sunshine"; $name = 'trial'; $password = [guid]::NewGuid().ToString('N')
$script:wrong = 0; $lines = [Collections.Generic.List[string]]::new()
function Say([string]$text) { Write-Host $text; $lines.Add($text) }
function Check([string]$what, [scriptblock]$is) {
    $fine = try { [bool](& $is) } catch { Write-Host $_; $false }
    if ($fine) { Say "ok    $what" } else { Say "WRONG $what"; $script:wrong++ }
}
# A silent installer that asks something all the same would wait for ever, so it gets three minutes.
function Run([string]$program, [string]$words) {
    $process = Start-Process $program $words -PassThru; $null = $process.Handle; $began = Get-Date
    if (-not $process.WaitForExit(180000)) {
        Say "WRONG $program is still running after three minutes. Open windows:"; $script:wrong++
        Get-Process | Where-Object MainWindowTitle | ForEach-Object { Say "      $($_.ProcessName): $($_.MainWindowTitle)" }
        Stop-Process $process.Id -Force; return
    }
    Say "      $(Split-Path $program -Leaf) $words ended with $($process.ExitCode) after $([int]((Get-Date) - $began).TotalSeconds) s"
}
function Entries { Get-ItemProperty 'HKLM:\Software\Microsoft\Windows\CurrentVersion\Uninstall\*', 'HKLM:\Software\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*' -ErrorAction SilentlyContinue |
    Where-Object { "$($_.PSObject.Properties['DisplayName'].Value)" -match 'Sunshine|DuoShine|ViGEm' } }
function Ask([string]$path, [string[]]$more = @()) { curl.exe -sk -m 10 @more "https://localhost:47990$path" }
function Answers { foreach ($i in 1..60) { if ((Ask '/' @('-o', 'NUL', '-w', '%{http_code}')) -ne '000') { return $true }; Start-Sleep 1 }; $false }
function Settings { Ask '/api/config' @('-u', "${name}:$password") | ConvertFrom-Json }
function Runs([string]$what) {
    Check "$what`: its service runs" { (Get-Service SunshineService).Status -eq 'Running' -and (Get-CimInstance Win32_Service -Filter "Name='SunshineService'").StartMode -eq 'Auto' }
    Check "$what`: the settings page answers" { Answers }
    Check "$what`: the firewall lets it in" { Get-NetFirewallRule -DisplayName Sunshine -ErrorAction SilentlyContinue }
    if ($script:wrong) { Get-Content "$at\config\sunshine.log" -Tail 15 -ErrorAction SilentlyContinue | ForEach-Object { Write-Host "      $_" } }
}
function Kept([string]$what) {
    Check "$what`: the name, the password and the changed setting are there" { $s = Settings; $s.sunshine_name -eq 'My PC' -and $s.fec_percentage -eq '25' }
}
function Official([string]$kind) {
    $file = "$env:RUNNER_TEMP\Sunshine-official.$kind"
    if (-not (Test-Path $file)) { curl.exe -fsSL --retry 3 -o $file "https://github.com/LizardByte/Sunshine/releases/download/$release/Sunshine-Windows-AMD64-installer.$kind" }
    if ((Get-FileHash $file).Hash -ne $sums[$kind]) { throw "That isn't Sunshine $release as it was published" }
    if ($kind -eq 'exe') { Run $file '/S' } else { Run msiexec.exe "/i `"$file`" /qn /norestart" }
}
function Listing([string]$when) {
    Say "-- $when"
    Say "      service:     $((Get-Service SunshineService -ErrorAction SilentlyContinue).Status ?? 'none')"
    $files = @(Get-ChildItem $at -Recurse -File -Force -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName.Substring($at.Length + 1) })
    Say "      folder:      $(if (-not (Test-Path $at)) { 'none' } elseif ($files.Count -gt 25) { "$($files.Count) files" } else { "$($files.Count) files: $($files -join ', ')" })"
    Say "      firewall:    $(@(Get-NetFirewallRule -DisplayName *Sunshine*, *DuoShine* -ErrorAction SilentlyContinue).Count) rules"
    $path = (Get-Item 'HKLM:\SYSTEM\CurrentControlSet\Control\Session Manager\Environment').GetValue('Path', '', 'DoNotExpandEnvironmentNames')
    Say "      PATH:        $(($path -split ';').Count) entries, Sunshine's: $((($path -split ';') -match 'Sunshine') -join ', '). It ends in: $($path.Substring([Math]::Max(0, $path.Length - 40)))"
    Say "      drivers:     $((Get-PnpDevice -ErrorAction SilentlyContinue | Where-Object FriendlyName -match 'ViGEm|Virtual Gamepad|Virtual Display').FriendlyName -join ', ')"
    Say "      apps list:   $((Entries | ForEach-Object { "$($_.DisplayName) $($_.DisplayVersion) by $($_.Publisher)" }) -join '; ')"
    Say "      start menu:  $((Get-ChildItem "$env:ProgramData\Microsoft\Windows\Start Menu\Programs" -Recurse -Filter *.lnk | Where-Object FullName -match 'Sunshine|LizardByte|DuoShine').Name -join ', ')"
}
function Set-Mine {
    Stop-Service SunshineService
    & "$at\sunshine.exe" --creds $name $password | Out-Null
    Add-Content "$at\config\sunshine.conf" "sunshine_name = My PC`nfec_percentage = 25"
    Start-Service SunshineService
}

$kept = { (Get-Content "$at\config\sunshine.conf" -Raw) -match 'My PC' -and (Test-Path "$at\config\sunshine_state.json") }
Say "== Windows $([Environment]::OSVersion.Version), before DuoShine: $Before"
Listing 'to begin with'
if ($Before -ne 'none') {
    Official $Before; Runs "Sunshine $release"
    Set-Mine; Runs 'set up'; Kept 'set up'
    Listing 'with Sunshine'
}
if ($Before -eq 'msi') {
    Say '== Sunshine uninstalled'
    Run msiexec.exe "/x `"$env:RUNNER_TEMP\Sunshine-official.msi`" /qn /norestart"
    Check 'the settings and the password are kept' $kept
    Listing 'what is left of Sunshine'
}
Say '== DuoShine'
Run $Installer '/S'; Runs 'DuoShine'
Check 'it really is DuoShine' { (Get-Content "$at\config\sunshine.log" -Raw) -match 'DuoShine' }
if ($Before -eq 'none') { Set-Mine; Runs 'set up' }
Kept 'DuoShine'
Listing 'with DuoShine'

Say '== DuoShine uninstalled'
$ours = Entries | Where-Object { $_.UninstallString -match 'Uninstall\.exe' } | Select-Object -First 1
$uninstaller = "$($ours.UninstallString)".Trim('"'); Say "      $uninstaller"
# With _? it stays where it is and can be waited for. Without, as Windows starts it, it goes on in the background.
Run $uninstaller "/S _?=$at"
Check 'no service, no firewall rule and nothing in PATH is left' {
    -not (Get-Service SunshineService -ErrorAction SilentlyContinue) -and -not (Get-NetFirewallRule -DisplayName Sunshine -ErrorAction SilentlyContinue) -and
    [Environment]::GetEnvironmentVariable('Path', 'Machine') -notmatch 'Sunshine' }
Check 'the settings and the password are kept' $kept
Listing 'what is left'

$again = if ($Before -eq 'none') { 'exe' } else { $Before }
Say "== back to Sunshine $release"
Official $again; Runs "Sunshine $release again"; Kept 'Sunshine again'
Listing 'at the end'
Write-Host '-- what the setup scripts said about PATH'
Get-ChildItem "$env:TEMP\Sunshine\logs", "$env:windir\Temp\Sunshine\logs" -Recurse -Filter *.log -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | ForEach-Object {
    Write-Host "$($_.Directory.Name) $($_.Name)"; Select-String -Path $_ -Pattern 'path|syntax|unexpected' | ForEach-Object { $l = $_.Line; Write-Host "   $($l.Substring(0, [Math]::Min(90, $l.Length))) ... $($l.Substring([Math]::Max(0, $l.Length - 60)))" } }
Say "$script:wrong wrong"
if ($env:GITHUB_STEP_SUMMARY) { @("### Before DuoShine: $Before", '```') + $lines + '```' | Add-Content $env:GITHUB_STEP_SUMMARY }
exit [int]($script:wrong -gt 0)
