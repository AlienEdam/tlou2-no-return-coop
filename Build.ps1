param([string]$Python='python',[string]$RetailExecutable='C:\Games\The Last of Us Part II Remastered\tlou-ii.exe',
      [string]$HardwareRootReplay='', [string]$FaceArchiveRoot='', [switch]$PlayerShotChecksOnly, [switch]$PlayerShotSyntaxOnly)
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
$out=Join-Path $root 'build'
$src=Join-Path $root 'src'
if($env:NR_SERIAL_WORKTREE -eq '1'){
    Add-Type -AssemblyName Microsoft.VisualBasic
    $buildMemory=New-Object Microsoft.VisualBasic.Devices.ComputerInfo
    $compilerChecks=Join-Path $out 'compiler-admission.tsv'
}
function WaitForCompiler([string]$unit){
    if($env:NR_SERIAL_WORKTREE -ne '1'){return}
    do {
        $available=$buildMemory.AvailablePhysicalMemory
        $running=@(Get-Process -Name cl,clang-cl,ml64,link -ErrorAction SilentlyContinue).Count
        if($available -ge 8GB -and !$running){break}
        Start-Sleep -Seconds 2
    } while($true)
    $priority=[Diagnostics.Process]::GetCurrentProcess().PriorityClass
    if($priority -ne 'Idle'){throw "Expected Idle build priority for $unit"}
    [IO.File]::AppendAllText($compilerChecks,"$unit`t$available`t$priority" + [Environment]::NewLine)
}
function CheckGame {
    if($env:NR_SERIAL_WORKTREE -eq '1'){
        while(@(Get-Process -Name cl,link -ErrorAction SilentlyContinue).Count){Start-Sleep -Seconds 2}
    }
    # The user allows builds during play (2026-12-03). Yield to the game: idle CPU priority, inherited by every compiler process.
    if(@(Get-Process tlou-ii -ErrorAction SilentlyContinue).Count){$self=[Diagnostics.Process]::GetCurrentProcess();if($self.PriorityClass -ne 'Idle'){$self.PriorityClass='Idle'}}
}
CheckGame
New-Item -ItemType Directory -Force -Path $out | Out-Null
$revision = [IO.File]::ReadAllText((Join-Path $root 'VERSION')).TrimEnd([char[]]@(13,10))
if ($revision -cnotmatch '\A(?:r[1-9][0-9]*|r559d)\z') { throw 'VERSION must contain one release number such as r123.' }
$header = '#define NR_STANDALONE_BUILD "standalone-' + $revision + '"'
[IO.File]::WriteAllLines((Join-Path $out 'standalone_version.hpp'), @('#pragma once', $header), [Text.Encoding]::ASCII)
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vc=$null
foreach($instance in ((& $vswhere -all -products * -format json | ConvertFrom-Json) | Sort-Object installationVersion -Descending)){
    $toolsRoot=Join-Path $instance.installationPath 'VC\Tools\MSVC'
    if(-not (Test-Path -LiteralPath $toolsRoot)){continue}
    foreach($candidate in (Get-ChildItem -LiteralPath $toolsRoot -Directory | Sort-Object Name -Descending)){
        if((Test-Path -LiteralPath (Join-Path $candidate.FullName 'include\vector')) -and (Test-Path -LiteralPath (Join-Path $candidate.FullName 'lib\x64\libcmt.lib'))){$vc=$candidate.FullName;break}}
    if($vc){break}
}
if(-not $vc){throw 'Complete MSVC x64 toolset required.'}
$kit=(Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Microsoft\Windows Kits\Installed Roots').KitsRoot10
$ver=Get-ChildItem -LiteralPath (Join-Path $kit 'Include') -Directory | Where-Object {
    (Test-Path -LiteralPath (Join-Path $_.FullName 'um\Windows.h')) -and (Test-Path -LiteralPath (Join-Path $kit "Lib\$($_.Name)\um\x64\bcrypt.lib"))
} | Sort-Object Name -Descending | Select-Object -First 1 -ExpandProperty Name
if(-not $ver){throw 'Windows SDK required.'}
$cl=Join-Path $vc 'bin\Hostx64\x64\cl.exe'
$link=Join-Path $vc 'bin\Hostx64\x64\link.exe'
$oldPath=$env:PATH
$oldInclude=$env:INCLUDE
$oldLib=$env:LIB
try {
    $env:PATH=(Join-Path $vc 'bin\Hostx64\x64')+';'+$oldPath
    $env:INCLUDE=((Join-Path $vc 'include'),(Join-Path $kit "Include\$ver\ucrt"),(Join-Path $kit "Include\$ver\um"),(Join-Path $kit "Include\$ver\shared"),(Join-Path $kit "Include\$ver\winrt")) -join ';'
    $env:LIB=((Join-Path $vc 'lib\x64'),(Join-Path $kit "Lib\$ver\ucrt\x64"),(Join-Path $kit "Lib\$ver\um\x64")) -join ';'
    $common=@('/nologo','/c','/O2','/MT','/DUNICODE','/D_UNICODE','/DWIN32_LEAN_AND_MEAN','/DNOMINMAX','/DNR_NATIVE_JOIN_RUN','/D_WIN32_WINNT=0x0A00',"/I$src","/I$src\third_party\minhook\include","/I$src\third_party\minhook\src")
    $upnp=Join-Path $src 'third_party\miniupnpc'
    $common+=@('/DMINIUPNP_STATICLIB',"/I$upnp\include","/I$out")
    function Compile([string]$file,[string]$name) {
        CheckGame
        $extra=if($file.EndsWith('.cpp')){@('/std:c++20','/EHsc','/W4','/WX','/utf-8','/permissive-')}else{@()}
        if($name -in @('tests','standalone')){$extra+='/bigobj'}
        if($name -in @('jackson-ground-tests','hideout-ground-tests')){$extra+=@('/Gy','/Gw')}
        if($name -like 'tw-vendor-*'){$extra=@('/std:c++20','/EHsc','/utf-8','/permissive-','/W0')}
        if($name -eq 'tw-vendor-anim-fx-fixture'){$extra+='/DNR_PARTNER_FOOTSTEP_FIXTURE'}
        if($name -eq 'r40-wave-fixture'){$extra+='/DNR_WAVE_CONSTRUCTOR_FIXTURE'}
        if($name -eq 'tw-oracle'){$extra=@('/std:c11','/utf-8')}
        if($name -like 'upnp-*'){$extra=@('/std:c11','/utf-8','/D_CRT_SECURE_NO_WARNINGS','/D_WINSOCK_DEPRECATED_NO_WARNINGS')}
        if($name -in @('r97-census','r97-replay','r97-r96')){$extra+="/I$src\lib\method6"}
        if($name -eq 'r97-r96'){$extra+=@('/DNR_NATIVE_COMBAT_R1','/DNR_NATIVE_COMBAT_R2','/DNR_POSE_PERMISSIONS_SYNCHRONOUS_FIXTURE','/wd4127')}
        if($file.EndsWith('.cpp')){$extra+="/FI$src\freeze_telemetry.hpp"}
        WaitForCompiler $name
        & $cl @common @extra "/Fo$out\$name.obj" $file
        if($LASTEXITCODE){throw "Compile failed for $name"}
    }
    if($PlayerShotSyntaxOnly){
        foreach($unit in 'r15_audio.cpp','standalone.cpp'){
            CheckGame
            WaitForCompiler 'syntax'
            & $cl @common "/FI$src\freeze_telemetry.hpp" /Zs /std:c++20 /EHsc /W4 /WX /utf-8 /permissive- (Join-Path $src $unit)
            if($LASTEXITCODE){throw "Presentation C++ syntax failed for $unit"}
        }
        return
    }
    Compile "$root\tests\player_shot_fx.cpp" 'player-shot-fx-tests'
    CheckGame
    & $link /nologo /INCREMENTAL:NO "/OUT:$out\player-shot-fx-tests.exe" "$out\player-shot-fx-tests.obj" bcrypt.lib ws2_32.lib user32.lib kernel32.lib
    if($LASTEXITCODE){throw 'Player shot fixture link failed'}
    & "$out\player-shot-fx-tests.exe"
    if($LASTEXITCODE){throw 'Player shot presentation fixture failed'}
    & $Python -B "$root\tools\test_player_shot_fx.py" "$out\player-shot-fx-tests.exe" "$out\player-shot-loopback.json"
    if($LASTEXITCODE){throw 'Player shot loopback failed'}
    if($PlayerShotChecksOnly){return}
    if(!(Test-Path -LiteralPath (Join-Path $upnp 'LICENSE'))){throw 'Missing vendored miniupnpc source and BSD licence'}
    $template=[IO.File]::ReadAllText((Join-Path $upnp 'miniupnpcstrings.h.cmake'))
    $versionLine=Select-String -LiteralPath (Join-Path $upnp 'include\miniupnpc.h') -Pattern '^#define\s+MINIUPNPC_VERSION\s+"([^"]+)"'
    if(!$versionLine){throw 'Cannot identify vendored miniupnpc version'}
    $values=@{CMAKE_SYSTEM_NAME='Windows';CMAKE_SYSTEM_VERSION='10.0';PROJECT_VERSION=$versionLine.Matches[0].Groups[1].Value}
    foreach($name in $values.Keys){
        $template=$template.Replace('@'+$name+'@',$values[$name]).Replace('$'+'{'+$name+'}',$values[$name])
    }
    if($template -match '@[A-Z_]+@|\$\{[A-Z_]+\}'){throw 'Unknown miniupnpc configuration field'}
    [IO.File]::WriteAllText((Join-Path $out 'miniupnpcstrings.h'),$template,[Text.Encoding]::ASCII)
    $upnpObjects=@()
    foreach($unit in (Get-ChildItem -LiteralPath (Join-Path $upnp 'src') -Filter '*.c' -File | Sort-Object Name)){
        $name='upnp-'+$unit.BaseName
        Compile $unit.FullName $name
        $upnpObjects+=Join-Path $out ($name+'.obj')
    }
    foreach($name in 'hook','buffer'){Compile "$src\third_party\minhook\src\$name.c" $name}
    Compile "$src\third_party\minhook\src\hde\hde64.c" 'hde64'
    Compile "$src\lib\action-follow\minhook_trampoline.c" 'trampoline'
    Compile "$root\tools\freeze_capture.cpp" 'freeze-capture'
    CheckGame
    & $link /nologo /INCREMENTAL:NO "/OUT:$out\NoReturnFreezeCapture-r206.exe" "$out\freeze-capture.obj" dbghelp.lib kernel32.lib
    if($LASTEXITCODE){throw 'Freeze capture helper link failed'}
    Compile "$src\audio.cpp" 'r15_audio'
    Compile "$src\melee.cpp" 'r97_melee'
    Compile "$src\look.cpp" 'r97_look'
    Compile "$src\commands.cpp" 'r97_commands'
    Compile "$src\roots.cpp" 'r97_roots'
    $twObjects=@()
    foreach($unit in 'anim-codec','anim-tx','anim-rx','anim-fx'){
        Compile "$src\third_party\twelve_weeks_anim\$unit.cpp" "tw-vendor-$unit"
        $twObjects+=Join-Path $out "tw-vendor-$unit.obj"
    }
    Compile "$src\tw_player_animation.cpp" 'tw-player-animation'
    $twObjects+=Join-Path $out 'tw-player-animation.obj'
    Compile "$src\combat_coordinator.cpp" 'r21-coordinator'
    Compile "$src\standalone.cpp" 'standalone'
    $assembler=Join-Path $vc 'bin\Hostx64\x64\ml64.exe'
    Compile "$src\player_progress.cpp" 'player-progress'
    $twObjects+=Join-Path $out 'player-progress.obj'
    WaitForCompiler 'player-progress-gate'
    & $assembler /nologo /c "/Fo$out\player-progress-gate.obj" "$src\player_progress.asm"
    if($LASTEXITCODE){throw 'Player progression gate assembly failed'}
    $twObjects+=Join-Path $out 'player-progress-gate.obj'
    WaitForCompiler 'tw-player-frame'
    & $assembler /nologo /c "/Fo$out\tw-player-frame.obj" "$src\tw_player_frame.asm"
    if($LASTEXITCODE){throw 'Movement frame hook assembly failed'}
    $twObjects+=Join-Path $out 'tw-player-frame.obj'
    WaitForCompiler 'breakable-glass'
    & $assembler /nologo /c "/Fo$out\breakable-glass.obj" "$src\breakable_glass.asm"
    if($LASTEXITCODE){throw 'Breakable glass adapter assembly failed'}
    $twObjects+=Join-Path $out 'breakable-glass.obj'
    WaitForCompiler 'cloud-spawn'
    & $assembler /nologo /c "/Fo$out\cloud-spawn.obj" "$src\cloud_spawn.asm"
    if($LASTEXITCODE){throw 'Cloud source adapter assembly failed'}
    $twObjects+=Join-Path $out 'cloud-spawn.obj'
    WaitForCompiler 'prone-query'
    & $assembler /nologo /c "/Fo$out\prone-query.obj" "$src\prone_query.asm"
    if($LASTEXITCODE){throw 'Prone query assembly failed'}
    WaitForCompiler 'knowledge-slot-gate'
    & $assembler /nologo /c "/Fo$out\knowledge-slot-gate.obj" "$src\knowledge_slot_gate.asm"
    if($LASTEXITCODE){throw 'Knowledge slot gate assembly failed'}
    WaitForCompiler 'rescue-search-gates'
    & $assembler /nologo /c "/Fo$out\rescue-search-gates.obj" "$src\rescue_search_gates.asm"
    if($LASTEXITCODE){throw 'Rescue search observation assembly failed'}
    $twObjects+=Join-Path $out 'rescue-search-gates.obj'
    Compile "$src\rescue_search_observer.cpp" 'rescue-search-observer'
    $twObjects+=Join-Path $out 'rescue-search-observer.obj'
    Compile "$src\action_group_observer.cpp" 'action-group-observer'
    $twObjects+=Join-Path $out 'action-group-observer.obj'
    WaitForCompiler 'action-group-entry'
    & $assembler /nologo /c "/Fo$out\action-group-entry.obj" "$src\action_group_observer.asm"
    if($LASTEXITCODE){throw 'Action group observer assembly failed'}
    $twObjects+=Join-Path $out 'action-group-entry.obj'
    WaitForCompiler 'partner-item-event'
    & $assembler /nologo /c "/Fo$out\partner-item-event.obj" "$src\partner_item_event.asm"
    if($LASTEXITCODE){throw 'Partner inventory event adapter assembly failed'}
    $twObjects+=Join-Path $out 'partner-item-event.obj'
    WaitForCompiler 'encounter-score-capture'
    & $assembler /nologo /c "/Fo$out\encounter-score-capture.obj" "$src\encounter_score_capture.asm"
    if($LASTEXITCODE){throw 'Score capture adapter assembly failed'}
    WaitForCompiler 'encounter-score-fixture'
    & $assembler /nologo /c "/Fo$out\encounter-score-fixture.obj" "$root\tests\encounter_score_abi.asm"
    if($LASTEXITCODE){throw 'Score adapter fixture assembly failed'}
    WaitForCompiler 'mark-voice'
    & $assembler /nologo /c "/Fo$out\mark-voice.obj" "$src\mark_voice.asm"
    if($LASTEXITCODE){throw 'Mark voice adapter assembly failed'}
    $twObjects+=Join-Path $out 'mark-voice.obj'
    Compile "$src\partner_velocity_native.cpp" 'partner-velocity'
    $twObjects+=Join-Path $out 'partner-velocity.obj'
    WaitForCompiler 'partner-velocity-entry'
    & $assembler /nologo /c "/Fo$out\partner-velocity-entry.obj" "$src\partner_velocity_observer.asm"
    if($LASTEXITCODE){throw 'Partner velocity observer assembly failed'}
    $twObjects+=Join-Path $out 'partner-velocity-entry.obj'
    Compile "$src\player_dodge_callback.cpp" 'player-dodge-callback-native'
    $twObjects+=Join-Path $out 'player-dodge-callback-native.obj'
    WaitForCompiler 'player-dodge-callback'
    & $assembler /nologo /c "/Fo$out\player-dodge-callback.obj" "$src\player_dodge_callback.asm"
    if($LASTEXITCODE){throw 'Dodge callback assembly failed'}
    $twObjects+=Join-Path $out 'player-dodge-callback.obj'
    WaitForCompiler 'finisher-camera'
    & $assembler /nologo /c "/Fo$out\finisher-camera.obj" "$src\finisher_camera.asm"
    if($LASTEXITCODE){throw 'Finisher camera adapter assembly failed'}
    $twObjects+=Join-Path $out 'finisher-camera.obj'
    WaitForCompiler 'stunned-prompt'
    & $assembler /nologo /c "/Fo$out\stunned-prompt.obj" "$src\stunned_prompt.asm"
    if($LASTEXITCODE){throw 'Stunned runner prompt adapter assembly failed'}
    $twObjects+=Join-Path $out 'stunned-prompt.obj'
    WaitForCompiler 'interaction_prompt'
    & $assembler /nologo /c "/Fo$out\interaction_prompt.obj" "$src\interaction_prompt.asm"
    if($LASTEXITCODE){throw 'Interaction prompt guard assembly failed'}
    WaitForCompiler 'r21-coordinator-call'
    & $assembler /nologo /c "/Fo$out\r21-coordinator-call.obj" "$src\combat_coordinator.asm"
    if($LASTEXITCODE){throw 'Combat coordinator assembly failed'}
    $libs=@('bcrypt.lib','ws2_32.lib','user32.lib','iphlpapi.lib','comctl32.lib','gdi32.lib','advapi32.lib','kernel32.lib','mswsock.lib')
    $objs=@('standalone','r15_audio','r97_melee','r97_look','r97_commands','r97_roots','hook','buffer','trampoline','hde64','interaction_prompt','r21-coordinator','r21-coordinator-call','encounter-score-capture') | ForEach-Object {Join-Path $out ($_+'.obj')}
    $objs+=$twObjects
    $objs+=Join-Path $out 'knowledge-slot-gate.obj'
    $objs+=Join-Path $out 'prone-query.obj'
    Compile "$src\lib\join-run\internet_igd.cpp" 'internet-join-worker'
    $objs+=Join-Path $out 'internet-join-worker.obj'
    $objs+=$upnpObjects
    CheckGame
    & $link /nologo /DLL /INCREMENTAL:NO /OPT:REF /OPT:ICF "/OUT:$out\NoReturnCoop.asi" "/MAP:$out\NoReturnCoop.map" @objs @libs
    if($LASTEXITCODE){throw 'Standalone link failed'}
    WaitForCompiler 'prone-fixture'
    & $assembler /nologo /c "/Fo$out\prone-fixture.obj" "$root\tests\prone_query.asm"
    if($LASTEXITCODE){throw 'Prone fixture assembly failed'}
    Compile "$root\tests\prone_query.cpp" 'prone-tests'
    & $link /nologo /INCREMENTAL:NO "/OUT:$out\prone-tests.exe" "$out\prone-tests.obj" "$out\prone-fixture.obj" "$out\prone-query.obj" @libs
    if($LASTEXITCODE){throw 'Prone fixture link failed'}
    & "$out\prone-tests.exe"
    if($LASTEXITCODE){throw 'Prone fixture failed'}
    WaitForCompiler 'knowledge-slot-fixture'
    & $assembler /nologo /c "/Fo$out\knowledge-slot-fixture.obj" "$root\tests\knowledge_slot_fixture.asm"
    if($LASTEXITCODE){throw 'Knowledge slot fixture assembly failed'}
    Compile "$root\tests\knowledge_slot.cpp" 'knowledge-slot-tests'
    & $link /nologo /INCREMENTAL:NO "/OUT:$out\knowledge-slot-tests.exe" "$out\knowledge-slot-tests.obj" "$out\knowledge-slot-fixture.obj" "$out\knowledge-slot-gate.obj" @libs
    if($LASTEXITCODE){throw 'Knowledge slot fixture link failed'}
    & "$out\knowledge-slot-tests.exe"
    if($LASTEXITCODE){throw 'Knowledge slot fixture failed'}
    Compile "$root\tests\quiet_status_session.cpp" 'quiet-status-session'
    & $link /nologo /DLL /INCREMENTAL:NO "/OUT:$out\quiet-status-session.dll" "$out\quiet-status-session.obj" @objs @libs
    if($LASTEXITCODE){throw 'Quiet status fixture DLL link failed'}
    Compile "$root\tests\quiet_status_process.cpp" 'quiet-status-process'
    & $link /nologo /INCREMENTAL:NO "/OUT:$out\quiet-status-process.exe" "$out\quiet-status-process.obj" "$out\quiet-status-session.lib" @libs
    if($LASTEXITCODE){throw 'Quiet status fixture process link failed'}
    & $Python -B "$root\tools\evidence\test_quiet_exit.py" "$out\quiet-status-process.exe"
    if($LASTEXITCODE){throw 'Quiet status exit collection failed'}
    & $Python -B "$root\tools\check_player_presentation.py" "$out\NoReturnCoop.asi"
    if($LASTEXITCODE){throw 'Combined player presentation is missing from the linked ASI'}
    # Exercise the actual delivered Method6 translator and codec using their original fixtures.
    $suiteResults=[ordered]@{}
    $censusFolder=Join-Path $root 'private-evidence\census-samples'
    foreach($suite in 'census','replay','r96'){
        $name='r97-'+$suite
        Compile (Join-Path $root ("tests\method6_"+$suite+"_tests.cpp")) $name
        $fixtureLibs=@('kernel32.lib')
        if($suite -eq 'r96'){
            $fixtureLibs=$libs+@("$out\hook.obj","$out\buffer.obj","$out\hde64.obj","$out\trampoline.obj")
        }
        & $link /nologo /INCREMENTAL:NO /STACK:8388608 "/OUT:$out\$name.exe" "$out\$name.obj" @fixtureLibs
        if($LASTEXITCODE){throw "Cannot link original $suite fixtures"}
        $arguments=@()
        if($suite -eq 'replay' -and (Test-Path -LiteralPath $censusFolder)){
            $arguments=@(Get-ChildItem -LiteralPath $censusFolder -Filter 'NoReturnAnimCensus-*.bin' -Recurse -File | ForEach-Object FullName)
        }
        CheckGame
        $result=& "$out\$name.exe" @arguments
        if($LASTEXITCODE){throw ("Original $suite fixtures failed: "+($result -join ' '))}
        $suiteResults[$suite]=$result | Select-Object -Last 1 | ConvertFrom-Json
        if(!$suiteResults[$suite].passed){throw "Original $suite fixtures refused the samples"}
    }
    [IO.File]::WriteAllText((Join-Path $out 'r97-animation-fixtures.json'),($suiteResults|ConvertTo-Json -Depth 5),[Text.UTF8Encoding]::new($false))
    WaitForCompiler 'partner-item-fixture'
    & $assembler /nologo /c "/Fo$out\partner-item-fixture.obj" "$root\tests\partner_item_abi.asm"
    if($LASTEXITCODE){throw 'Partner inventory event fixture assembly failed'}
    WaitForCompiler 'r21-coordinator-fixture'
    & $assembler /nologo /c "/Fo$out\r21-coordinator-fixture.obj" "$src\combat_coordinator_fixture.asm"
    if($LASTEXITCODE){throw 'Combat coordinator fixture assembly failed'}
    WaitForCompiler 'tw-frame-fixture'
    & $assembler /nologo /c "/Fo$out\tw-frame-fixture.obj" "$root\tools\tw_player_frame_fixture.asm"
    if($LASTEXITCODE){throw 'Movement frame ABI fixture assembly failed'}
    WaitForCompiler 'finisher-camera-fixture'
    & $assembler /nologo /c "/Fo$out\finisher-camera-fixture.obj" "$root\tools\finisher_camera_fixture.asm"
    if($LASTEXITCODE){throw 'Finisher camera fixture assembly failed'}
    WaitForCompiler 'breakable-glass-fixture'
    & $assembler /nologo /c "/Fo$out\breakable-glass-fixture.obj" "$root\tools\breakable_glass_fixture.asm"
    if($LASTEXITCODE){throw 'Breakable glass fixture assembly failed'}
    WaitForCompiler 'stunned-prompt-fixture'
    & $assembler /nologo /c "/Fo$out\stunned-prompt-fixture.obj" "$root\tools\stunned_prompt_fixture.asm"
    if($LASTEXITCODE){throw 'Stunned runner prompt fixture assembly failed'}
    Compile "$root\tools\tw_movement_oracle.c" 'tw-oracle'
    Compile "$src\look.cpp" 'r40-wave-fixture'
    WaitForCompiler 'player-progress-fixture'
    & $assembler /nologo /c "/Fo$out\player-progress-fixture.obj" "$root\tools\player_progress_fixture.asm"
    if($LASTEXITCODE){throw 'Player progression fixture assembly failed'}
    # Compile the exact saved-action start against the offline script and body fixtures.
    $rescue=[IO.File]::ReadAllText((Join-Path $src 'grapple_rescue_native.hpp'))
    $begin=$rescue.IndexOf('struct VictimStartBinding {',[StringComparison]::Ordinal)
    $end=$rescue.IndexOf('inline void RetryVictimSolo(',[StringComparison]::Ordinal)
    if($begin -lt 0 -or $end -le $begin){throw 'Saved-action fixture source boundaries missing'}
    [IO.File]::WriteAllText((Join-Path $out 'saved_action_start.inl'),$rescue.Substring($begin,$end-$begin))
    Compile "$root\tests\main.cpp" 'tests'
    Compile "$root\tests\victim_native.cpp" 'tests-r17-victim'
    & $link /nologo /INCREMENTAL:NO "/OUT:$out\standalone-tests.exe" "$out\tests.obj" "$out\partner-item-fixture.obj" "$out\player-progress-fixture.obj" "$out\encounter-score-capture.obj" "$out\encounter-score-fixture.obj" "$out\tw-oracle.obj" "$out\tw-frame-fixture.obj" "$out\finisher-camera-fixture.obj" "$out\breakable-glass-fixture.obj" "$out\stunned-prompt-fixture.obj" @twObjects "$out\r21-coordinator-fixture.obj" "$out\r21-coordinator-call.obj" "$out\r21-coordinator.obj" "$out\tests-r17-victim.obj" "$out\r15_audio.obj" "$out\r97_melee.obj" "$out\r40-wave-fixture.obj" "$out\r97_roots.obj" "$out\r97_commands.obj" "$out\hook.obj" "$out\buffer.obj" "$out\trampoline.obj" "$out\hde64.obj" @libs
    if($LASTEXITCODE){throw 'Fixture link failed'}
    CheckGame
    & "$out\standalone-tests.exe"
    if($LASTEXITCODE){throw 'Standalone fixture failed'}
    Compile "$root\tests\grab_replay_native.cpp" 'grab-selection'
    & $link /nologo /INCREMENTAL:NO "/OUT:$out\grab-selection.exe" "$out\grab-selection.obj" @libs
    if($LASTEXITCODE){throw 'Grab selector link failed'}
    & "$out\grab-selection.exe"
    if($LASTEXITCODE){throw 'Grab selector fixture failed'}
    & "$out\standalone-tests.exe" invite-lan
    if($LASTEXITCODE){throw 'INVITE and local control handshake failed'}
    & "$out\standalone-tests.exe" network-idle
    if($LASTEXITCODE){throw 'Delayed listener startup fixture failed'}
    Compile "$root\tests\crash_native.cpp" 'crash-native'
    & $link /nologo /INCREMENTAL:NO "/OUT:$out\crash-native.exe" "$out\crash-native.obj" kernel32.lib user32.lib bcrypt.lib winhttp.lib
    if($LASTEXITCODE){throw 'Native reporting fixture link failed'}
    & "$out\crash-native.exe"
    if($LASTEXITCODE){throw 'Native reporting fixture failed'}
    Compile "$root\tests\update.cpp" 'update-tests'
    & $link /nologo /INCREMENTAL:NO "/OUT:$out\update-tests.exe" "$out\update-tests.obj" kernel32.lib user32.lib
    if($LASTEXITCODE){throw 'Update fixture link failed'}
    & "$out\update-tests.exe"
    if($LASTEXITCODE){throw 'Update fixture failed'}
    Compile "$root\tests\exit_caller.cpp" 'exit-caller'
    & $link /nologo /DLL /INCREMENTAL:NO "/OUT:$out\exit-caller.dll" "$out\exit-caller.obj" kernel32.lib
    if($LASTEXITCODE){throw 'Exit caller fixture link failed'}
    & $Python -B "$root\tools\test_crash_reports.py" $out
    if($LASTEXITCODE){throw 'Crash reporting fixture failed'}
    & "$out\standalone-tests.exe" short-code
    if($LASTEXITCODE){throw 'Short invitation checks failed'}
    & "$out\standalone-tests.exe" lobby
    if($LASTEXITCODE){throw 'Lobby checks failed'}
    & "$out\standalone-tests.exe" session-fixes
    if($LASTEXITCODE){throw 'Encounter scope, cloud transport or Hunted checks failed'}
    foreach($adapter in 'encounter_score_section_adapter','spore_cloud_native'){
        WaitForCompiler $adapter
        & $cl @common /std:c++20 /EHsc /bigobj /Gy /Gw /W4 /WX /utf-8 /permissive- "/Fo$out\$adapter.obj" "$root\tests\$adapter.cpp"
        if($LASTEXITCODE){throw "Compile failed for $adapter"}
        & $link /nologo /INCREMENTAL:NO /OPT:REF /OPT:ICF "/OUT:$out\$adapter.exe" "$out\$adapter.obj" @libs
        if($LASTEXITCODE){throw "Link failed for $adapter"}
        & "$out\$adapter.exe"
        if($LASTEXITCODE){throw "Checks failed for $adapter"}
    }
    # The real sound code with a forced memory probe, for the voice wheel's lines.
    WaitForCompiler 'combat-audio'
    & $cl @common /std:c++20 /EHsc /bigobj /Gy /Gw /W4 /WX /utf-8 /permissive- /DNR_LIMB_READ_TEST "/FI$src\freeze_telemetry.hpp" "/FI$root\tests\limb_read_probe.hpp" "/Fo$out\combat-audio.obj" "$root\tests\combat_audio.cpp"
    if($LASTEXITCODE){throw 'Compile failed for combat-audio'}
    & $link /nologo /INCREMENTAL:NO /OPT:REF "/OUT:$out\combat-audio.exe" "$out\combat-audio.obj" "$out\cloud-spawn.obj" "$out\mark-voice.obj" "$out\hook.obj" "$out\buffer.obj" "$out\trampoline.obj" "$out\hde64.obj" @libs
    if($LASTEXITCODE){throw 'Link failed for combat-audio'}
    & "$out\combat-audio.exe" wheel
    if($LASTEXITCODE){throw 'Voice wheel sound checks failed'}
    & "$out\standalone-tests.exe" voice-wheel
    if($LASTEXITCODE){throw 'Voice wheel checks failed'}
    & "$out\standalone-tests.exe" infected-matcher
    if($LASTEXITCODE){throw 'Infected matcher fixture failed'}
    & "$out\standalone-tests.exe" r347-controls
    if($LASTEXITCODE){throw 'Host motion and optional capture controls failed'}
    & "$out\standalone-tests.exe" release-version $revision "$out\NoReturnCoop.asi"
    if($LASTEXITCODE){throw 'Standalone release identity fixture failed'}
    & $Python -B "$root\tools\test_combined_release.py" "$out\standalone-tests.exe" "$out\combined-checks"
    if($LASTEXITCODE){throw 'Combined replay or transform checks failed'}
    & $Python -B "$root\tools\test_paired_kills.py"
    if($LASTEXITCODE){throw 'Paired kill journal checks failed'}
    & $Python -B "$root\tools\evidence\test_partner_input.py"
    if($LASTEXITCODE){throw 'Partner input evidence checks failed'}
    & "$out\standalone-tests.exe" encounter-scoreboard
    if($LASTEXITCODE){throw 'Encounter scoreboard checks failed'}
    & "$out\standalone-tests.exe" finisher-settlement
    if($LASTEXITCODE){throw 'Combined signed finisher handback failed'}
    & "$out\standalone-tests.exe" rescue-status-size "$out\combined-checks\rescue-status.json"
    if($LASTEXITCODE){throw 'Saturated rescue status failed'}
    Compile "$root\tools\internet_igd_test.cpp" 'internet-igd-test'
    & $link /nologo /INCREMENTAL:NO "/OUT:$out\internet-igd-test.exe" "$out\internet-igd-test.obj" @upnpObjects @libs
    if($LASTEXITCODE){throw 'Loopback IGD fixture link failed'}
    & $Python -B "$root\tools\test_internet_igd.py" "$out\internet-igd-test.exe"
    if($LASTEXITCODE){throw 'Loopback internet join IGD fixture failed'}
    if($LASTEXITCODE){throw 'Standalone fixtures failed'}
    CheckGame
    & "$out\standalone-tests.exe" player-dodge-motion
    if($LASTEXITCODE){throw 'Partner dodge movement fixtures failed'}
    CheckGame
    & "$out\standalone-tests.exe" runner-host-target
    if($LASTEXITCODE){throw 'Runner host target checks failed'}
    CheckGame
    & "$out\standalone-tests.exe" runner-strike-continuity
    if($LASTEXITCODE){throw 'Runner strike continuation checks failed'}
    & "$out\standalone-tests.exe" runner-contacts
    if($LASTEXITCODE){throw 'Runner contact branch fixtures failed'}
    CheckGame
    & "$out\standalone-tests.exe" infected-finisher-owner-clock
    if($LASTEXITCODE){throw 'Infected finisher owner clock checks failed'}
    CheckGame
    & "$out\standalone-tests.exe" infected-position-recovery
    if($LASTEXITCODE){throw 'Runner position recovery checks failed'}
    CheckGame
    # Without the game image these checks return early and prove nothing.
    $savedSearchImage=$env:NR_R225_RETAIL
    try {
        $env:NR_R225_RETAIL=$RetailExecutable
        $searchChecks=& "$out\standalone-tests.exe" rescue-owner-checks
        if($LASTEXITCODE){$searchChecks | Select-Object -Last 5;throw 'Melee search attacker checks failed'}
        $searchChecks | Where-Object {$_ -match '^PASS (r328|r340|r390|r834)'}
        if(-not ($searchChecks -match '^PASS r834 a script move')){throw 'Melee search attacker checks did not run'}
    } finally { $env:NR_R225_RETAIL=$savedSearchImage }
    $savedDeathImage=$env:NR_DEATH_TEST_RETAIL
    try {
        $env:NR_DEATH_TEST_RETAIL=$RetailExecutable
        & "$out\standalone-tests.exe" dodge-callback-retail
        if($LASTEXITCODE){throw 'Dodge callback retail site fixture failed'}
        & "$out\standalone-tests.exe" infected-root-life
        if($LASTEXITCODE){throw 'Infected movement after local death checks failed'}
        CheckGame
        & "$out\standalone-tests.exe" infected-navigation
        if($LASTEXITCODE){throw 'Infected navigation output checks failed'}
        & "$out\standalone-tests.exe" stalker-root-locator
        if($LASTEXITCODE){throw 'Stalker root locator readback checks failed'}
        foreach($kind in 1,3,4,5){
            & "$out\standalone-tests.exe" infected-root-locator $kind
            if($LASTEXITCODE){throw "Infected root readback checks failed for kind $kind"}
        }
    } finally { $env:NR_DEATH_TEST_RETAIL=$savedDeathImage }
    CheckGame
    & "$out\standalone-tests.exe" guest-throw-reactions
    if($LASTEXITCODE){throw 'Guest thrown-item reaction fixtures failed'}
    CheckGame
    & "$out\standalone-tests.exe" clicker-frenzy-controls
    if($LASTEXITCODE){throw 'Clicker frenzy timing fixtures failed'}
    CheckGame
    & "$out\standalone-tests.exe" infected-clip-banks
    if($LASTEXITCODE){throw 'Infected clip acquisition or animation replay failed'}
    CheckGame
    & "$out\standalone-tests.exe" infected-clip-resolver
    if($LASTEXITCODE){throw 'Matched infected clip resolver checks failed'}
    CheckGame
    & "$out\standalone-tests.exe" infected-core-pose
    if($LASTEXITCODE){throw 'Infected evaluated joint playback failed'}
    if($HardwareRootReplay){
        CheckGame
        $recordedRows=(Get-Item -LiteralPath $HardwareRootReplay -ErrorAction Stop).FullName
        & "$out\standalone-tests.exe" tw-root-hardware $recordedRows "$out\hardware-root-output.tsv"
        if($LASTEXITCODE){throw 'Recorded two-direction player root replay failed'}
    }
    # Each PC owns its enemy roster, render bindings and native observation clocks.
    foreach($seat in 'host','guest'){
        foreach($thrower in 'local','partner'){
            CheckGame
            & "$out\standalone-tests.exe" throw-explosion-health $seat $thrower
            if($LASTEXITCODE){throw "Shared explosive damage failed for $seat observing the $thrower throw"}
        }
    }
    Write-Output 'PASS S2 mapped throw contacts on host and guest, both throw owners, stock reactions, single-authority HP'
    foreach($machine in 'pc1','p2'){
        $timing=Join-Path $root "private-evidence\tw-receiver-$machine.trace"
        if(Test-Path -LiteralPath $timing){
            CheckGame
            & "$out\standalone-tests.exe" tw-movement-capture $timing
            if($LASTEXITCODE){throw "Recorded $machine timing diverged from the reference"}
        }
    }
    & "$out\standalone-tests.exe" tw-duplex-trace $out
    if($LASTEXITCODE){throw 'Duplex timeline/recorder simulation failed'}
    & $Python -B "$root\tools\tw_player_trace.py" --host "$out\tw-duplex-host.json" --guest "$out\tw-duplex-guest.json" --output "$out\tw-duplex-comparison.json" | Out-Null
    if($LASTEXITCODE){throw 'Two independent game-frame timelines did not produce matching movement and facing in both directions'}
    & $Python -B "$root\tools\test_tw_player_trace.py"
    if($LASTEXITCODE){throw 'Role-specific player transform analyzer fixtures failed'}
    & "$out\standalone-tests.exe" player-traversal "$out\player-traversal"
    if($LASTEXITCODE){throw 'Player traversal draw fixture failed'}
    & $Python -B "$root\tools\test_player_traversal.py" "$out\player-traversal"
    if($LASTEXITCODE){throw 'Paired player traversal height comparison failed'}
    Compile "$root\tests\partner_footsteps.cpp" 'partner-footsteps-tests'
    Compile "$src\third_party\twelve_weeks_anim\anim-fx.cpp" 'tw-vendor-anim-fx-fixture'
    $footstepObjects=@('partner-footsteps-tests','tw-vendor-anim-fx-fixture','tw-vendor-anim-rx','tw-vendor-anim-tx',
        'tw-vendor-anim-codec','tw-player-animation','r97_commands','r97_roots','hook','buffer','trampoline','hde64') |
        ForEach-Object {Join-Path $out ($_.ToString()+'.obj')}
    CheckGame
    & $link /nologo /INCREMENTAL:NO /OPT:REF /STACK:8388608 "/OUT:$out\partner-footsteps-tests.exe" @footstepObjects @libs
    if($LASTEXITCODE){throw 'Partner footstep fixture link failed'}
    & "$out\partner-footsteps-tests.exe"
    if($LASTEXITCODE){throw 'Partner footstep phase and blend checks failed'}
    foreach($location in 'jackson','hideout'){
        $name="$location-ground-tests"
        Compile "$root\tests\${location}_ground.cpp" $name
        CheckGame
        & $link /nologo /INCREMENTAL:NO /OPT:REF "/OUT:$out\$name.exe" "$out\$name.obj" "$out\cloud-spawn.obj" "$out\mark-voice.obj" "$out\hook.obj" "$out\buffer.obj" "$out\trampoline.obj" "$out\hde64.obj" @libs
        if($LASTEXITCODE){throw "$location ground sound fixture link failed"}
        CheckGame
        & "$out\$name.exe"
        if($LASTEXITCODE){throw "$location ground sound matching failed"}
    }
    $bodyFixture = Join-Path $out 'numbered-stream-fixture'
    & $Python -B "$root\tests\make_numbered_stream_fixture.py" $bodyFixture
    if($LASTEXITCODE){throw 'Numbered stream fixture generation failed'}
    $bodyArchiveRoot = if($RetailExecutable){Split-Path -LiteralPath $RetailExecutable}else{$out}
    & "$out\standalone-tests.exe" partner-body-streams $bodyArchiveRoot $bodyFixture
    if($LASTEXITCODE){throw 'Numbered body stream checks failed'}
    if(Test-Path -LiteralPath $RetailExecutable){
        & "$out\standalone-tests.exe" player-collision-solver $RetailExecutable
        if($LASTEXITCODE){throw 'Physical player collision solver fixture failed'}
        $dataRoot=if($FaceArchiveRoot){$FaceArchiveRoot}else{Split-Path -LiteralPath $RetailExecutable}
        $adult=Test-Path -LiteralPath (Join-Path $dataRoot 'build/pc/main/sp-common.psarc')
        $young=Test-Path -LiteralPath (Join-Path $dataRoot 'build/pc/main/world-flashback-guitar.psarc')
        $banks=if($adult -and $young){'both'}elseif($adult){'adult'}elseif($young){'young'}else{'none'}
        CheckGame
        Write-Output "Offline face stream banks $banks"
        & "$out\standalone-tests.exe" player-idle-face $dataRoot $banks
        if($LASTEXITCODE){throw 'Player idle facial stream replay failed'}
        CheckGame
        Compile "$root\tests\offline_pe.cpp" 'offline_pe'
        WaitForCompiler 'prompt_fixture'
        & $assembler /nologo /c "/Fo$out\prompt_fixture.obj" "$root\tools\prompt_fixture.asm"
        if($LASTEXITCODE){throw 'Prompt dispatch fixture assembly failed'}
        Compile "$root\tests\map_hook_registry.c" 'map-hook-registry'
        $mapObjects=@($objs | Where-Object {$_ -ne "$out\hook.obj"})+@("$out\map-hook-registry.obj")
        & $link /nologo /INCREMENTAL:NO "/OUT:$out\standalone-retail-map.exe" "$out\offline_pe.obj" "$out\prompt_fixture.obj" @mapObjects @libs
        if($LASTEXITCODE){throw 'Retail mapping fixture link failed'}
        CheckGame
        & "$out\standalone-retail-map.exe" $RetailExecutable "$out\retail-map.json"
        if($LASTEXITCODE){throw "Retail image hook check failed at stage $LASTEXITCODE"}
        CheckGame
        & "$out\standalone-retail-map.exe" $RetailExecutable "$out\ordinary-map.json" --ordinary
        if($LASTEXITCODE){throw "Ordinary profile image check failed at stage $LASTEXITCODE"}
        CheckGame
        & "$out\standalone-retail-map.exe" $RetailExecutable "$out\ordinary-clicker-trace-map.json" --ordinary-clicker-trace
        if($LASTEXITCODE){throw "Optional clicker trace image check failed at stage $LASTEXITCODE"}
        foreach($setting in 'off','on'){
            & "$out\standalone-retail-map.exe" $RetailExecutable "$out\combined-traces-$setting.json" "--traces-$setting"
            if($LASTEXITCODE){throw "Combined trace mapping failed at stage $LASTEXITCODE ($setting)"}
        }
        foreach($switches in '00','10','01','11'){
            & "$out\standalone-retail-map.exe" $RetailExecutable "$out\rescue-captures-$switches.json" "--captures-$switches"
            if($LASTEXITCODE){throw "Capture switch matrix $switches failed at stage $LASTEXITCODE"}
        }
    }
    if($env:NR_ENCOUNTER_START_MODULES){
        $spawnReplay=Join-Path $env:TEMP 'encounter-spawn-replay'
        & "$out\standalone-tests.exe" encounter-spawn $env:NR_ENCOUNTER_START_MODULES $spawnReplay
        if($LASTEXITCODE){throw 'Encounter start fixtures failed'}
        & $Python -B "$root\tools\test_encounter_spawn.py" $spawnReplay $env:NR_ENCOUNTER_START_MODULES $RetailExecutable
        if($LASTEXITCODE){throw 'Encounter start VM replay failed'}
    }
    if($env:NR_BUDDY_MODULES){
        $buddyReplay=Join-Path $env:TEMP 'encounter-buddy-replay'
        & "$out\standalone-tests.exe" encounter-buddy $env:NR_BUDDY_MODULES $buddyReplay
        if($LASTEXITCODE){throw 'Encounter buddy retail transaction failed'}
        & $Python -B "$root\tools\test_encounter_buddy.py" $env:NR_BUDDY_MODULES $buddyReplay
        if($LASTEXITCODE){throw 'Encounter buddy retail script replay failed'}
    }
    if($env:NR_ENCOUNTER_MODULES){
        & "$out\standalone-tests.exe" encounter-scaling-scripts $env:NR_ENCOUNTER_MODULES "$out\encounter-scripts"
        if($LASTEXITCODE){throw 'Encounter scaling retail scripts failed'}
        & $Python -B "$root\tools\test_hunted_rules.py" "$out\encounter-scripts" "$out\hunted-rules.json"
        if($LASTEXITCODE){throw 'Hunted pacing and reset replay failed'}
        if($env:NR_R227_ROSTER){
            & $Python -B "$root\tools\test_encounter_scaling_vm.py" "$out\encounter-scripts" "$env:NR_R227_ROSTER\roster-retail-rewritten.bin"
            if($LASTEXITCODE){throw 'Compiled encounter scaling VM checks failed'}
        }
    }
    if($env:NR_HUNTED_BIRTHS){
        & "$out\standalone-tests.exe" hunted-births $env:NR_HUNTED_BIRTHS "$out\hunted-births.json"
        if($LASTEXITCODE){throw 'Signed Hunted birth replay failed'}
    }
    & $Python -B "$root\tools\loopback.py" "$out\standalone-tests.exe" "$out\offline-tests.json" $RetailExecutable
    if($LASTEXITCODE){throw 'Two-process loopback failed'}
} finally {
    $env:INCLUDE=$oldInclude
    $env:LIB=$oldLib
    $env:PATH=$oldPath
}
