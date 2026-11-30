# SPDX-License-Identifier: GPL-3.0-only
# Native + Electron source bootstrap; never installs software, starts devices or edits old profiles.
[CmdletBinding()]
param([switch]$CheckOnly, [string]$Ref = '', [switch]$NoLaunch, [switch]$NoAsio)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$paSha = '147dd722548358763a8b649b3e4b41dfffbcfbb6'
# Steinberg ASIO SDK (dual licence; used under its GPL-3.0 option, built locally,
# never committed or redistributed). Pin: host/audio/DESIGN.md.
$asioUrl = 'https://download.steinberg.net/sdk_downloads/ASIO-SDK_2.3.4_2025-10-15.zip'
$asioSha = 'D5EBF0C20DD2C5F43771FD0C1418F4B361BF52434EE670097CFA6B3A335E2ECA'

# BEGIN OUTPUT GUARD (also executed directly by the filesystem regressions)
function Assert-GeneratedOutputs {
    $base = [IO.Path]::GetFullPath($root).TrimEnd('\','/')
    # '.tools' stays listed: older versions kept caches there; never write through a redirect.
    foreach ($relative in @('.tools', '.tools/windows-setup',
        'build_reports', 'build_reports/windows-setup', 'build_reports/windows-setup/electron-smoke',
        'build', 'build/native',
        'apps/studio/node_modules', 'apps/studio/dist',
        'apps/desktop/node_modules', 'apps/desktop/build')) {
        $current = [IO.Path]::GetFullPath((Join-Path $base $relative))
        while ($true) {
            if ((Test-Path -LiteralPath $current) -and
                ((Get-Item -LiteralPath $current -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
                throw "Refusing redirected output path: $current"
            }
            if ($current -eq $base) { break }
            $current = Split-Path -Parent $current
            if (-not $current) { throw 'Output path escaped the repository root.' }
        }
    }
}
# END OUTPUT GUARD

function Run([string]$exe, [string[]]$parameters) {
    & $exe @parameters
    if ($LASTEXITCODE -ne 0) { throw "$exe failed (exit $LASTEXITCODE). Do not reuse old build outputs." }
}
# BEGIN VERSION CHECKS (also executed directly by the version-check regressions)
# Minimums, not pins: below the minimum fails; a tested version passes silently;
# a newer untested one passes with a warning. Tested: Node 22.x, CMake 4.2.3.
function ConvertTo-ToolVersion([string]$text) {
    if ($text -match '^v?(\d+)\.(\d+)(?:\.(\d+))?') {
        $patch = 0
        if ($Matches[3]) { $patch = [int]$Matches[3] }
        return [version]::new([int]$Matches[1], [int]$Matches[2], $patch)
    }
    return $null
}
function Get-MinVersionStatus([string]$found, [string]$minimum, [string]$tested) {
    $have = ConvertTo-ToolVersion $found
    $floor = ConvertTo-ToolVersion ($minimum + '.0')
    if (-not $have -or -not $floor -or $have -lt $floor) { return 'fail' }
    $plain = $found.TrimStart('v')
    if ($plain -eq $tested -or $plain.StartsWith($tested + '.')) { return 'ok' }
    return 'warn'
}
function Get-CMakeMinimum([string]$vsVersion) {
    # VS 2026 (18.x) needs CMake 4.2 for its generator; VS 2022 needs 3.21.
    $parsed = ConvertTo-ToolVersion $vsVersion
    if ($parsed -and $parsed.Major -ge 18) { return '4.2' }
    return '3.21'
}
# END VERSION CHECKS

# Prefer a pip CMake that is new enough when the one on PATH is older or missing
# (often not first on PATH). Process-local PATH only; changes no files. Owner report 2026-11-11.
function Use-PinnedCMake {
    $found = ''
    if (Get-Command cmake -ErrorAction SilentlyContinue) { $found = [string]@(& cmake --version)[0] -replace '^cmake version ', '' }
    if ((Get-MinVersionStatus $found '4.2' '4.2.3') -ne 'fail') { return }
    if (-not (Get-Command py -ErrorAction SilentlyContinue)) { return }
    foreach ($kind in @('nt_user', 'nt')) {
        $dir = [string](& py -3.12 -c "import sysconfig;print(sysconfig.get_path('scripts','$kind'))")
        if ($dir -and (Test-Path -LiteralPath (Join-Path $dir.Trim() 'cmake.exe'))) {
            $env:Path = $dir.Trim() + ';' + $env:Path
            $now = ([string]@(& cmake --version)[0] -replace '^cmake version ', '').Trim()
            if ((Get-MinVersionStatus $now '4.2' '4.2.3') -ne 'fail') {
                Write-Host "Using CMake $now from $($dir.Trim()) (this run only)."
                return
            }
        }
    }
}
function Preflight {
    Assert-GeneratedOutputs
    Use-PinnedCMake
    # Developer PowerShell shortcuts sometimes select an x86 environment.
    # Recover an x64 shell in this process only, without changing the machine.
    $vswhere = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vs = ''
    $vsVersion = ''
    if (Test-Path -LiteralPath $vswhere) {
        $vs = & $vswhere -latest -version '[17.0,19.0)' -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        if ($LASTEXITCODE -ne 0) { $vs = '' }
        if ($vs) { $vsVersion = [string]@(& $vswhere -latest -version '[17.0,19.0)' -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationVersion)[0] }
    }
    $devShellError = ''
    if ($vs -and ((-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) -or
                  $env:VSCMD_ARG_TGT_ARCH -ne 'x64')) {
        $module = Join-Path $vs 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll'
        try {
            if (Test-Path -LiteralPath $module) {
                Import-Module $module -ErrorAction Stop
                Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
            }
        } catch { $devShellError = $_.Exception.Message }
    }

    $pyCmd = Get-Command py -ErrorAction SilentlyContinue
    $pyVersion = 'missing'
    if ($pyCmd) {
        # Capture all output, then index: in Windows PowerShell 5.1, `| Select-Object -First 1` stops the
        # pipeline and kills the native process, so $LASTEXITCODE becomes -1 (owner report, 2026-11-12).
        $pyVersion = @(& py -3.12 -c "import sys; print(str(sys.version_info.major)+'.'+str(sys.version_info.minor)+' '+str(sys.maxsize > 2**32))" 2>$null)[0]
        if ($LASTEXITCODE -ne 0 -or -not $pyVersion) { $pyVersion = 'missing' }
    }
    $cmakeCmd = Get-Command cmake -ErrorAction SilentlyContinue
    $cmakeVersion = if ($cmakeCmd) { ([string]@(& cmake --version 2>$null)[0] -replace '^cmake version ', '').Trim() } else { 'missing' }
    if ($pyVersion -eq '3.12 True' -and $cmakeVersion -eq 'missing') {
        # A pip CMake may exist outside PATH. Only this process changes.
        $scripts = & py -3.12 -c "import sysconfig; print(sysconfig.get_path('scripts','nt_user'))" 2>$null
        if ($LASTEXITCODE -eq 0 -and $scripts -and (Test-Path -LiteralPath $scripts)) {
            $env:Path = "$scripts;$env:Path"
            $cmakeCmd = Get-Command cmake -ErrorAction SilentlyContinue
            $cmakeVersion = if ($cmakeCmd) { ([string]@(& cmake --version 2>$null)[0] -replace '^cmake version ', '').Trim() } else { 'missing' }
        }
    }
    $nodeCmd = Get-Command node -ErrorAction SilentlyContinue
    $nodeVersion = if ($nodeCmd) { @(& node --version 2>$null)[0] } else { 'missing' }
    $nodeArch = if ($nodeCmd) { @(& node -p 'process.arch' 2>$null)[0] } else { 'missing' }
    $sdk = if ($env:WindowsSDKVersion) { $env:WindowsSDKVersion.TrimEnd('\') } else { 'missing' }
    $rc = Get-Command rc.exe -ErrorAction SilentlyContinue
    $cl = Get-Command cl.exe -ErrorAction SilentlyContinue
    $isX64 = [Environment]::Is64BitProcess -and $env:PROCESSOR_ARCHITECTURE -eq 'AMD64'
    $elevated = $false
    try {
        $principal = [Security.Principal.WindowsPrincipal]::new([Security.Principal.WindowsIdentity]::GetCurrent())
        $elevated = $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
    } catch { }
    if ($elevated) { Write-Warning 'An elevated window is not recommended: build outputs may become Administrator-owned.' }

    $cmakeMin = Get-CMakeMinimum $vsVersion
    $cmakeStatus = Get-MinVersionStatus $cmakeVersion $cmakeMin '4.2.3'
    $nodeStatus = Get-MinVersionStatus $nodeVersion '22' '22'
    if ($cmakeStatus -eq 'warn') { Write-Warning "CMake $cmakeVersion is newer than the tested 4.2.3; continuing." }
    if ($nodeStatus -eq 'warn') { Write-Warning "Node $nodeVersion is newer than the tested 22.x; continuing." }

    function CheckRow([string]$tool, [string]$found, [string]$required, [bool]$ok) {
        [pscustomobject]@{ Tool = $tool; Found = $found; Required = $required; OK = $ok }
    }
    $checks = @(
        (CheckRow 'Process' $(if ($isX64) { 'x64' } else { 'x86/other' }) 'Windows x64' $isX64)
        (CheckRow 'Git' $(if (Get-Command git -ErrorAction SilentlyContinue) { 'found' } else { 'missing' }) 'installed' ([bool](Get-Command git -ErrorAction SilentlyContinue)))
        (CheckRow 'Visual Studio' $(if ($vs) { $vs } else { 'missing' }) '2022/2026 C++ x64' ([bool]$vs))
        (CheckRow 'cl.exe' $(if ($cl) { "$($cl.Source) ($env:VSCMD_ARG_TGT_ARCH)" } else { "missing $devShellError" }) 'x64 C++ compiler' ([bool]$cl -and $env:VSCMD_ARG_TGT_ARCH -eq 'x64'))
        (CheckRow 'Windows SDK' $sdk 'active WindowsSDKVersion' ($sdk -ne 'missing' -and [bool]$env:WindowsSdkDir))
        (CheckRow 'rc.exe' $(if ($rc) { $rc.Source } else { 'missing' }) 'Windows SDK resource compiler' ([bool]$rc))
        (CheckRow 'Python' $pyVersion '3.12 x64' ($pyVersion -eq '3.12 True'))
        (CheckRow 'CMake' $cmakeVersion ">= $cmakeMin (4.2.3 tested)" ($cmakeStatus -ne 'fail'))
        (CheckRow 'Node' "$nodeVersion ($nodeArch)" '>= 22 x64 (22.x tested)' ($nodeStatus -ne 'fail' -and $nodeArch -eq 'x64'))
        (CheckRow 'npm' $(if (Get-Command npm -ErrorAction SilentlyContinue) { 'found' } else { 'missing' }) 'installed' ([bool](Get-Command npm -ErrorAction SilentlyContinue)))
    )
    Write-Host ($checks | Format-Table Tool, Found, Required, OK -AutoSize | Out-String)
    $failures = @($checks | Where-Object { -not $_.OK })
    if ($failures.Count) {
        $details = ($failures | ForEach-Object { "$($_.Tool): $($_.Found), need $($_.Required)" }) -join '; '
        throw "Preflight failed ($($failures.Count) checks): $details"
    }
    $env:npm_config_update_notifier = 'false'
    $script:generator = & py -3.12 -B -c "import sys; sys.path.insert(0, sys.argv[1]); from foundation.helpers import discover_toolchain; print(discover_toolchain()['generator'])" (Join-Path $root 'tools')
    if ($LASTEXITCODE -ne 0 -or $script:generator -notmatch '^Visual Studio (17 2022|18 2026)$') {
        throw 'A supported VS 2022/2026 x64 C++ generator is required.'
    }
    Run npm @('--version')
    $actual = (& git -C $root rev-parse HEAD).Trim()
    if ($LASTEXITCODE -ne 0 -or $actual -notmatch '^[0-9a-f]{40}$') { throw 'Invalid Git checkout.' }
    if ($Ref -and ($Ref -notmatch '^[0-9a-fA-F]{40}$' -or $actual -ne $Ref.ToLowerInvariant())) {
        throw "Source does not match supplied accepted SHA; actual=$actual"
    }
    $dirty = & git --no-optional-locks -C $root status --porcelain
    if ($LASTEXITCODE -ne 0 -or $dirty) { throw 'Source worktree is dirty; preserve your changes.' }
    $cache = Join-Path $root 'build\native\CMakeCache.txt'
    if (Test-Path -LiteralPath $cache) {
        $lines = Get-Content -LiteralPath $cache
        $cmakeHome = @($lines | Where-Object { $_ -like 'CMAKE_HOME_DIRECTORY:INTERNAL=*' })
        $expected = (Join-Path $root 'native') -replace '\\','/'
        if ($cmakeHome.Count -ne 1 -or (($cmakeHome[0] -split '=',2)[1] -replace '\\','/') -ne $expected) {
            throw 'Stale CMake source cache. Preserve it; use a fresh checkout.'
        }
    }
    foreach ($lock in @('apps\studio\package-lock.json','apps\desktop\package-lock.json')) {
        if (-not (Test-Path -LiteralPath (Join-Path $root $lock))) { throw "Missing npm lockfile: $lock" }
    }
    Write-Host "Preflight PASS: $actual; Node=$nodeVersion (no files changed)."
}
Preflight
if ($CheckOnly) {
    Write-Host 'CheckOnly only read local sources, versions, cache and lockfiles.'
    return
}
if ($Ref -notmatch '^[0-9a-fA-F]{40}$') {
    throw 'Specify -Ref with the full 40-character commit SHA of the version (docs/INSTALL.md).'
}
# Isolate process-local runtime overrides; no global PATH or installer mutations.
foreach ($name in @('CMAKE_PREFIX_PATH', 'WIRESCAPE_PORTAUDIO', 'ELECTRON_RUN_AS_NODE', 'WIRESCAPE_TEST_STUB')) {
    Remove-Item "Env:$name" -ErrorAction SilentlyContinue
}
$env:Path = (($env:Path -split ';') | Where-Object {
    $_ -and $_ -notmatch '(?i)wirescape'
}) -join ';'
$logs = Join-Path $root 'build_reports\windows-setup'
foreach ($dir in @((Join-Path $root 'build_reports'),$logs)) {
    if ((Test-Path -LiteralPath $dir) -and
        ((Get-Item -LiteralPath $dir -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Refusing redirected output path: $dir"
    }
}
New-Item -Force -ItemType Directory $logs | Out-Null
# npm and Electron use their default per-user caches (shared by every version folder).
# PortAudio and the ASIO SDK live in a shared cache keyed by pin. Each entry is built in a
# temporary sibling folder and renamed into place, so a half-finished build is never reused.
# The cache is not on PATH (PATH entries matching 'wirescape' were stripped above).
$localAppData = $env:LOCALAPPDATA
if (-not $localAppData) { throw 'LOCALAPPDATA is not set; cannot place the shared dependency cache.' }
$depsRoot = Join-Path $localAppData 'wirescape-deps'
function Assert-NotRedirected([string]$dir) {
    if ((Test-Path -LiteralPath $dir) -and
        ((Get-Item -LiteralPath $dir -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Refusing redirected dependency/build directory: $dir"
    }
}
function New-CacheTemp([string]$name) {
    Assert-NotRedirected $depsRoot
    New-Item -Force -ItemType Directory $depsRoot | Out-Null
    Assert-NotRedirected $depsRoot
    return (Join-Path $depsRoot ('.tmp-' + $name + '-' + [Guid]::NewGuid().ToString('N')))
}
function Publish-CacheDir([string]$temp, [string]$final) {
    try { [IO.Directory]::Move($temp, $final) }
    catch {
        if (-not (Test-Path -LiteralPath $final)) { throw }
        Write-Host "Another run published $final first; its copy is verified below. Unused temporary folder (safe to delete): $temp"
    }
}
function Assert-AsioCache([string]$cache) {
    Assert-NotRedirected $cache
    $zip = Join-Path $cache 'asiosdk.zip'
    if (-not (Test-Path -LiteralPath $zip) -or (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash -ne $asioSha) {
        throw "ASIO SDK cache checksum mismatch; delete $cache and retry, or run with -NoAsio."
    }
    $sdkDir = Join-Path $cache 'asiosdk\ASIOSDK'
    if (-not (Test-Path -LiteralPath (Join-Path $sdkDir 'common\asio.h')) -or
        -not (Test-Path -LiteralPath (Join-Path $sdkDir 'host\pc\asiolist.cpp'))) {
        throw "ASIO SDK layout unexpected in $cache; delete it and retry, or run with -NoAsio."
    }
}
function Assert-PortAudioDll([string]$dll) {
    if (-not (Test-Path -LiteralPath $dll)) { throw 'Pinned PortAudio DLL missing.' }
    $reader = [IO.BinaryReader]::new([IO.File]::OpenRead($dll))
    try {
        if ($reader.ReadUInt16() -ne 0x5A4D) { throw 'PortAudio is not PE.' }
        $reader.BaseStream.Position = 0x3C
        $offset = $reader.ReadUInt32()
        if ($offset -gt $reader.BaseStream.Length - 6) { throw 'Invalid DLL header.' }
        $reader.BaseStream.Position = $offset
        if ($reader.ReadUInt32() -ne 0x4550 -or $reader.ReadUInt16() -ne 0x8664) {
            throw 'PortAudio DLL is not x64.'
        }
    } finally { $reader.Dispose() }
}
function Assert-PortAudioCache([string]$cache, [string]$expectedPin) {
    Assert-NotRedirected $cache
    $paSrc = Join-Path $cache 'src'
    $paHead = (& git -C $paSrc rev-parse HEAD).Trim()
    $paDirty = & git -C $paSrc status --porcelain
    if ($LASTEXITCODE -ne 0 -or $paHead -ne $paSha -or $paDirty) {
        throw 'PortAudio source pin/cleanliness mismatch; do not reuse old DLL.'
    }
    $pinFile = Join-Path $cache 'pin.txt'
    if (-not (Test-Path -LiteralPath $pinFile) -or
        ((Get-Content -LiteralPath $pinFile -Raw).Trim() -ne $expectedPin)) {
        throw "PortAudio cache pin mismatch in $cache; delete it and retry."
    }
    Assert-PortAudioDll (Join-Path $cache 'build\Release\portaudio_x64.dll')
}
$summary = Join-Path $logs 'summary.txt'
@("source=$Ref","portaudio=$paSha","status=incomplete") | Set-Content -LiteralPath $summary
try {
    # ASIO host API: lists installed ASIO drivers (interface drivers, FlexASIO,
    # ASIO4ALL) beside WASAPI/MME. Download only; nothing is installed.
    $asioArgs = @('-DPA_USE_ASIO=OFF')
    $asioFlag = 0
    $asioKey = ''
    if (-not $NoAsio) {
        $asioFlag = 1
        $asioKey = $asioSha.Substring(0,16).ToLowerInvariant()
        $asioCache = Join-Path $depsRoot "asiosdk-$asioKey"
        Assert-NotRedirected $depsRoot
        Assert-NotRedirected $asioCache
        if (-not (Test-Path -LiteralPath $asioCache)) {
            $temp = New-CacheTemp "asiosdk-$asioKey"
            New-Item -ItemType Directory $temp | Out-Null
            $zipTemp = Join-Path $temp 'asiosdk.zip'
            Invoke-WebRequest -UseBasicParsing -Uri $asioUrl -OutFile $zipTemp
            if ((Get-FileHash -LiteralPath $zipTemp -Algorithm SHA256).Hash -ne $asioSha) {
                throw "ASIO SDK checksum mismatch (download kept in $temp); retry, or run with -NoAsio."
            }
            Expand-Archive -LiteralPath $zipTemp -DestinationPath (Join-Path $temp 'asiosdk') -Force
            Publish-CacheDir $temp $asioCache
        }
        Assert-AsioCache $asioCache
        $asioRoot = Join-Path $asioCache 'asiosdk\ASIOSDK'
        $asioArgs = @('-DPA_USE_ASIO=ON',"-DASIOSDK_ROOT_DIR=$($asioRoot -replace '\\','/')")
    }
    $paKey = "portaudio-$paSha-asio$asioFlag"
    $paPin = "portaudio=$paSha;asio=$asioFlag;asiosdk=$asioKey"
    $paCache = Join-Path $depsRoot $paKey
    Assert-NotRedirected $paCache
    if (-not (Test-Path -LiteralPath $paCache)) {
        $temp = New-CacheTemp $paKey
        New-Item -ItemType Directory $temp | Out-Null
        $paSrc = Join-Path $temp 'src'
        $paBuild = Join-Path $temp 'build'
        Run git @('clone','https://github.com/PortAudio/portaudio.git',$paSrc)
        Run git @('-C',$paSrc,'checkout','--detach',$paSha)
        Run cmake (@('-S',$paSrc,'-B',$paBuild,'-G',$script:generator,'-A','x64',
            '-DCMAKE_POLICY_VERSION_MINIMUM=3.5','-DPA_BUILD_SHARED=ON','-DPA_BUILD_STATIC=OFF',
            '-DPA_BUILD_TESTS=OFF','-DPA_BUILD_EXAMPLES=OFF') + $asioArgs)
        Run cmake @('--build',$paBuild,'--config','Release','--parallel','2')
        Assert-PortAudioDll (Join-Path $paBuild 'Release\portaudio_x64.dll')
        Set-Content -LiteralPath (Join-Path $temp 'pin.txt') -Value $paPin
        Publish-CacheDir $temp $paCache
    }
    Assert-PortAudioCache $paCache $paPin
    $dll = Join-Path $paCache 'build\Release\portaudio_x64.dll'
    Assert-GeneratedOutputs
    Run cmake @('-S',(Join-Path $root 'native'),'-B',(Join-Path $root 'build\native'),
        '-G',$script:generator,'-A','x64')
    Run cmake @('--build',(Join-Path $root 'build\native'),'--config','Release','--parallel','2')
    $engine = Join-Path $root 'build\native\Release\wirescape-engine.exe'
    if (-not (Test-Path -LiteralPath $engine)) { throw 'Sidecar executable missing.' }
    $runtime = Join-Path (Split-Path $engine) 'libportaudio64bit.dll'
    Copy-Item -LiteralPath $dll -Destination $runtime -Force
    $hash = (Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash
    if ((Get-FileHash -LiteralPath $runtime -Algorithm SHA256).Hash -ne $hash) {
        throw 'Staged PortAudio hash mismatch.'
    }
    @("source=$Ref","portaudio=$paSha","portaudio_sha256=$hash","asio=$(-not $NoAsio)","status=native-built") | Set-Content -LiteralPath $summary
    $output = & ctest --test-dir (Join-Path $root 'build\native') -C Release --output-on-failure --no-tests=error -R '^(abi2_sidecar_unit_tests|abi2_sidecar_protocol_tests|sidecar_golden|abi2_sidecar_audio_recovery_tests)$' 2>&1
    $exit = $LASTEXITCODE
    $output | Out-File -LiteralPath (Join-Path $logs 'protocol-tests.log') -Encoding utf8
    if ($exit -ne 0 -or (($output -join [Environment]::NewLine) -match '(?im)\b(Skipped|Not Run)\b')) {
        throw 'Native protocol tests failed or skipped. Inspect protocol-tests.log.'
    }
    # Loading the library and resolving exports does not initialize PortAudio or devices.
    Run py @('-3.12','-c',
        "import ctypes,sys; lib=ctypes.WinDLL(sys.argv[1]); [getattr(lib,n) for n in ('Pa_Initialize','Pa_Terminate','Pa_GetDeviceCount','Pa_GetHostApiInfo','Pa_OpenStream','Pa_StartStream','Pa_StopStream','Pa_CloseStream')]",
        $runtime)
    Assert-GeneratedOutputs
    Run npm @('--prefix',(Join-Path $root 'apps\studio'),'ci')
    Run npm @('--prefix',(Join-Path $root 'apps\studio'),'run','build')
    Run npm @('--prefix',(Join-Path $root 'apps\desktop'),'ci')
    Run npm @('--prefix',(Join-Path $root 'apps\desktop'),'run','build')
    if (-not (Test-Path -LiteralPath (Join-Path $root 'apps\studio\dist\index.html')) -or
        -not (Test-Path -LiteralPath (Join-Path $root 'apps\desktop\build\main.js'))) {
        throw 'Electron or Studio build assets missing.'
    }
    @("source=$Ref","portaudio=$paSha","portaudio_sha256=$hash","asio=$(-not $NoAsio)","status=build-and-native-tests-passed") | Set-Content -LiteralPath $summary
    if ($NoLaunch) {
        Write-Host 'Native/Studio/Desktop PASS; Electron live window/round-trip NOT run.'
        Write-Host "Launch: & `"$root\tools\windows\Wirescape.cmd`""
        Write-Host "Summary: $summary"
        return
    }
    # Real production Electron/preload/sidecar, isolated profiles, no devices.
    $env:WIRESCAPE_SETUP_ROOT = $root
    $env:WIRESCAPE_REAL_ENGINE = $engine
    Run node @((Join-Path $root 'apps\studio\node_modules\playwright\cli.js'),
        'test','--config',(Join-Path $root 'apps\desktop\playwright.config.cjs'),
        'windows-setup.spec.cjs','--output',(Join-Path $logs 'electron-smoke'))
    # W1 drives Electron directly. Also exercise the *owner's* Wirescape.cmd
    # launcher, whose cmd quoting previously failed despite green W1.
    # Foreground smoke mode is process-local and --null-audio overrides devices.
    # The real launcher must use a fresh opt-in app profile, not the
    # machine's normal Electron userData/sessionData or native settings.
    # Keep a separate existing-profile sentinel to detect accidental reuse.
    $smokeBase = Join-Path $logs ('launcher-smoke-' + [Guid]::NewGuid().ToString('N'))
    $profileDir = Join-Path $smokeBase 'isolated-profile'
    $existingProfile = Join-Path $smokeBase 'existing-profile'
    New-Item -ItemType Directory -Path $existingProfile | Out-Null
    $existingMarker = Join-Path $existingProfile 'saved-patch.json'
    Set-Content -LiteralPath $existingMarker -Value '{"preserve":true}' -Encoding utf8
    $existingBefore = [IO.File]::ReadAllBytes($existingMarker)
    $launcherProcess = $null
    $env:WIRESCAPE_SETUP_SMOKE = '1'
    try {
        $launcher = Join-Path $root 'tools\windows\Wirescape.cmd'
        $arguments = '/d /s /c ""{0}" --null-audio --profile-dir "{1}""' -f $launcher, $profileDir
        $launcherProcess = Start-Process -FilePath $env:ComSpec -ArgumentList $arguments -PassThru -WindowStyle Hidden
        Start-Sleep -Seconds 3
        if ($launcherProcess.HasExited) {
            throw "Wirescape.cmd --null-audio --profile-dir exited early ($($launcherProcess.ExitCode))."
        }
        foreach ($subdir in @('userData', 'sessionData')) {
            if (-not (Test-Path -LiteralPath (Join-Path $profileDir $subdir) -PathType Container)) {
                throw "Wirescape.cmd failed to initialize isolated $subdir."
            }
        }
        $existingAfter = [IO.File]::ReadAllBytes($existingMarker)
        if ([Convert]::ToBase64String($existingBefore) -ne [Convert]::ToBase64String($existingAfter)) {
            throw 'Launcher smoke changed the existing profile sentinel.'
        }
        Write-Host "Isolated launcher profile: $profileDir (existing profile preserved)."
    } finally {
        if ($launcherProcess -and -not $launcherProcess.HasExited) {
            & taskkill.exe /PID $launcherProcess.Id /T /F 2>$null | Out-Null
        }
        Remove-Item Env:WIRESCAPE_SETUP_SMOKE -ErrorAction SilentlyContinue
    }
    @("source=$Ref","portaudio=$paSha","portaudio_sha256=$hash","asio=$(-not $NoAsio)","status=windows-device-off-smoke-passed") | Set-Content -LiteralPath $summary
    Write-Host "Launch: & `"$root\tools\windows\Wirescape.cmd`""
    Write-Host "Summary: $summary"
    Write-Host "Setup PASS. Summary: $summary"
} catch {
    Write-Error "W1 failed: $($_.Exception.Message). Local diagnostic directory: $logs."
    throw
}
