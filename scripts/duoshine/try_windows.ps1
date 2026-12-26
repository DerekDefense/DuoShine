<#
Tries DuoShine's installer on a Windows that nobody needs afterwards, such as GitHub's: without Sunshine, over the official
.exe it is based on, after uninstalling the official .msi, as Sunshine's own guide asks between two kinds of installer, or over
DuoShine 1.0.1, which still called itself Sunshine. Then
it uninstalls DuoShine, lists what is left, and goes back to the official Sunshine. No driver is installed and
nothing is streamed. As administrator:   try_windows.ps1 -Installer duoshine-windows-installer.exe -Before none|exe|msi|duoshine
#>
param([Parameter(Mandatory)][string]$Installer, [ValidateSet('none', 'exe', 'msi', 'duoshine')][string]$Before = 'none')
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
        Get-CimInstance Win32_Process -Filter "ParentProcessId = $($process.Id)" | ForEach-Object { Say "      it waits for: $($_.CommandLine)" }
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
function Older {
    $file = "$env:RUNNER_TEMP\DuoShine-1.0.1.exe"
    curl.exe -fsSL --retry 3 -o $file 'https://github.com/DerekDefense/DuoShine/releases/download/v1.0.1/duoshine-windows-installer.exe'
    if ((Get-FileHash $file).Hash -ne '65c7ae831cd46ceabf85e49a3b13db3e4760d47a7021c1b9ed2974156d5e256f') { throw "That isn't DuoShine 1.0.1 as it was published" }
    Run $file '/S'
}
function Shortcuts { @(Get-ChildItem "$env:ProgramData\Microsoft\Windows\Start Menu\Programs" -Recurse -Include *.lnk, *.url | Where-Object FullName -match 'Sunshine|LizardByte|DuoShine') }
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
    Say "      start menu:  $((Shortcuts | ForEach-Object { "$($_.Directory.Name)\$($_.Name)" }) -join ', ')"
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
    if ($Before -eq 'duoshine') { Older; Runs 'DuoShine 1.0.1' } else { Official $Before; Runs "Sunshine $release" }
    Set-Mine; Runs 'set up'; Kept 'set up'
    Listing "with $Before"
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
Check 'the list of installed apps has one entry, DuoShine, with an icon' {
    $all = @(Entries | Where-Object DisplayName -notmatch 'ViGEm'); $all.Count -eq 1 -and $all[0].DisplayName -eq 'DuoShine' -and $all[0].Publisher -eq 'DuoShine' -and (Test-Path $all[0].DisplayIcon) }
Check 'the start menu has DuoShine, and nothing of the one before' {
    $all = Shortcuts; $all.Name -contains 'DuoShine.lnk' -and $all.Name -notcontains 'Sunshine.lnk' -and @($all.Directory.Name | Sort-Object -Unique).Count -eq 1 }
Check 'its shortcut leads to the program' { Test-Path (New-Object -ComObject WScript.Shell).CreateShortcut((Shortcuts | Where-Object Name -eq 'DuoShine.lnk').FullName).TargetPath }
Check 'Windows knows the program as DuoShine, and it has its own icon' {
    Add-Type -AssemblyName System.Drawing
    $picture = [Drawing.Icon]::ExtractAssociatedIcon("$at\sunshine.exe").ToBitmap(); $dot = $picture.GetPixel(3, 16); Say "      the icon's left edge: $dot"
    (Get-Item "$at\sunshine.exe").VersionInfo.FileDescription -eq 'DuoShine' -and $dot.R -gt 220 -and $dot.G -lt 160 -and $dot.B -gt 60 }
Check 'the settings page shows its name and its icon' {
    $ours = "$at\assets\web\images\sunshine.ico"; curl.exe -sk -o "$env:RUNNER_TEMP\page.ico" https://localhost:47990/images/sunshine.ico
    (Get-FileHash "$env:RUNNER_TEMP\page.ico").Hash -eq (Get-FileHash "$PSScriptRoot/../../sunshine.ico").Hash -and (Get-FileHash $ours).Hash -eq (Get-FileHash "$PSScriptRoot/../../sunshine.ico").Hash }
if ($Before -eq 'none') { Set-Mine; Runs 'set up' }
Kept 'DuoShine'
Listing 'with DuoShine'

if ($Before -eq 'none') {
    Say '== DuoShine over one that cannot be uninstalled'
    $new = (Get-FileHash "$at\sunshine.exe").Hash
    Older; Runs 'DuoShine 1.0.1'; Copy-Item "$env:SystemRoot\System32\where.exe" "$at\Uninstall.exe" -Force # started as an uninstaller, it ends with an error
    Run $Installer '/S'; Runs 'DuoShine again'; Kept 'DuoShine again'
    Check 'it is the new one' { (Get-FileHash "$at\sunshine.exe").Hash -eq $new }
}

if ($Before -eq 'duoshine') {
    Say '== DuoShine updates itself'
    function Update([string]$wish) { (Ask '/api/duoshine/update' $(if ($wish) { '-u', "${name}:$password", '-H', 'Content-Type: application/json', '--data-binary', $wish } else { '-u', "${name}:$password" })) | ConvertFrom-Json }
    Check 'it looks once a day unless told otherwise, and prereleases do not count' { $s = Update; $s.automatic -and -not $s.prereleases }
    function Look { $null = Update '{"check": true}'; foreach ($i in 1..60) { $state = Update; if (-not $state.checking) { break }; Start-Sleep 1 }; Say "      $($state | ConvertTo-Json -Compress -Depth 4)"; $state }
    # What is published is offered under a number of its own by a pretend GitHub on this PC, so that it can be seen to arrive.
    $next = '99.0.0'; $web = "$env:RUNNER_TEMP\github"; $file = "$env:RUNNER_TEMP\published\duoshine-windows-installer.exe"; $null = New-Item -ItemType Directory -Force (Split-Path $file)
    $published = (curl.exe -fsS -o NUL -w '%{redirect_url}' https://github.com/DerekDefense/DuoShine/releases/latest) -replace '.*/v'
    curl.exe -fsSL -o $file "https://github.com/DerekDefense/DuoShine/releases/download/v$published/duoshine-windows-installer.exe"
    $hosts = "$env:SystemRoot\System32\drivers\etc\hosts"; $hostsBefore = [IO.File]::ReadAllText($hosts); $path = $env:Path
    $env:Path = "$env:ProgramFiles\Git\usr\bin;$env:Path"
    $server = Start-Process python -ArgumentList "`"$PSScriptRoot\pretend_github.py`" `"$web`" $next `"$file`"" -PassThru -NoNewWindow -RedirectStandardError "$env:RUNNER_TEMP\github.log"
    try {
        foreach ($i in 1..60) { if (Test-Path "$web\ready") { break }; Start-Sleep -Milliseconds 500 }
        Copy-Item "$web\web.pem" "$web\web.cer"; $null = Import-Certificate "$web\web.cer" -CertStoreLocation Cert:\LocalMachine\Root
        [IO.File]::AppendAllText($hosts, "`r`n127.0.0.1 api.github.com github.com release-assets.githubusercontent.com`r`n"); Clear-DnsClientCache
        Say "      the pretend GitHub: $(curl.exe -sS -o NUL -w '%{http_code}' https://api.github.com/repos/DerekDefense/DuoShine/releases 2>&1)"
        $state = Look
        Check "a new version without its maker's signature is not offered" { -not $state.available -and $state.trouble -match "$next is on GitHub, but isn't signed" }
        Check 'nor installed' { (Update "{`"install`": `"$next`"}").refused }
        Copy-Item "$web\key.pub" "$at\assets\release-key.pub" -Force
        $state = Look
        Check 'with it, it is' { $state.available.version -eq $next -and -not $state.trouble }
        Check 'a version that is not on offer is not installed' { (Update '{"install": "9.9.9"}').refused }
        $null = Update "{`"install`": `"$next`"}"; $began = Get-Date
        while (((Get-Date) - $began).TotalSeconds -lt 240 -and (Settings).version -ne $published) { Start-Sleep 2 }
        Say "      after $([int]((Get-Date) - $began).TotalSeconds) s: $((Settings).version)"
        Check "after a yes it is there, as the $published that it really is" { (Settings).version -eq $published }
    } finally { [IO.File]::WriteAllText($hosts, $hostsBefore); Clear-DnsClientCache; $env:Path = $path; Stop-Process $server -ErrorAction SilentlyContinue }
    Start-Sleep 5; Runs "DuoShine $published"; Kept "DuoShine $published"
    Check 'the list of installed apps still has one entry' { @(Entries | Where-Object DisplayName -notmatch 'ViGEm').Count -eq 1 }
    if ((Settings).version -ne $published) { Get-Content "$at\config\sunshine.log" -Tail 40 | ForEach-Object { Write-Host "      $_" }; Get-Content "$env:RUNNER_TEMP\github.log" -Tail 10 }
}

Say '== DuoShine uninstalled'
$ours = Entries | Where-Object { $_.UninstallString -match 'Uninstall\.exe' } | Select-Object -First 1
$uninstaller = "$($ours.UninstallString)".Trim('"'); Say "      $uninstaller"
# With _? it stays where it is and can be waited for. Without, as Windows starts it, it goes on in the background.
Run $uninstaller "/S _?=$at"
Check 'no service, no firewall rule and nothing in PATH is left' {
    -not (Get-Service SunshineService -ErrorAction SilentlyContinue) -and -not (Get-NetFirewallRule -DisplayName Sunshine -ErrorAction SilentlyContinue) -and
    [Environment]::GetEnvironmentVariable('Path', 'Machine') -notmatch 'Sunshine' }
Check 'the settings and the password are kept' $kept
Check 'the start menu and the list of installed apps have nothing of it' { -not (Shortcuts) -and -not (Entries | Where-Object DisplayName -match 'DuoShine|Sunshine') }
Listing 'what is left'

$again = if ($Before -in 'none', 'duoshine') { 'exe' } else { $Before }
Say "== back to Sunshine $release"
Official $again; Runs "Sunshine $release again"; Kept 'Sunshine again'
Listing 'at the end'
Say "$script:wrong wrong"
if ($env:GITHUB_STEP_SUMMARY) { @("### Before DuoShine: $Before", '```') + $lines + '```' | Add-Content $env:GITHUB_STEP_SUMMARY }
exit [int]($script:wrong -gt 0)
