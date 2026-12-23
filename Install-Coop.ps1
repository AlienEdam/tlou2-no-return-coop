param([Parameter(Mandatory)][string]$GameDirectory,[string]$ExpectedPluginSha256,[switch]$PreservePackSelection)
$ErrorActionPreference='Stop'
$game=(Resolve-Path -LiteralPath $GameDirectory).ProviderPath
$exe=Join-Path $game 'tlou-ii.exe'
function StreamHash([IO.Stream]$stream){
    $sha=[Security.Cryptography.SHA256]::Create()
    try{return [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','').ToLowerInvariant()}
    finally{$sha.Dispose()}
}
function FileHash([string]$path){
    $stream=[IO.File]::OpenRead($path)
    try{return StreamHash $stream}finally{$stream.Dispose()}
}
# Convert just the section header. A byte-preserving code page keeps ANSI
# and UTF-8 values intact. Preserve the BOM and endianness of UTF-16 files.
function Convert-CoopProfile([byte[]]$Bytes){
    $encoding=[Text.Encoding]::GetEncoding(28591)
    $start=0
    if($Bytes.Length -ge 2 -and $Bytes[0] -eq 255 -and $Bytes[1] -eq 254){
        $encoding=[Text.UnicodeEncoding]::new($false,$false,$true)
        $start=2
    }elseif($Bytes.Length -ge 2 -and $Bytes[0] -eq 254 -and $Bytes[1] -eq 255){
        $encoding=[Text.UnicodeEncoding]::new($true,$false,$true)
        $start=2
    }elseif($Bytes.Length -ge 3 -and $Bytes[0] -eq 239 -and $Bytes[1] -eq 187 -and $Bytes[2] -eq 191){
        $start=3
    }
    $text=$encoding.GetString($Bytes,$start,$Bytes.Length-$start)
    $header='(?im)^([ \t]*)\[[ \t]*NoReturnStandalone[ \t]*\]'
    if($text -match '(?im)^[ \t]*\[[ \t]*NoReturnCoop[ \t]*\]'){throw 'Ambiguous section in the legacy INI. Keep the original and review the settings.'}
    $updated=[regex]::Replace($text,$header,'$1[NoReturnCoop]')
    $body=$encoding.GetBytes($updated)
    if($start){return ,([byte[]]($Bytes[0..($start-1)]+$body))}
    return ,$body
}
# This write-ahead receipt also lets a repeated upgrade finish a move interrupted
# after the file was parked. File.Move never replaces an existing archive.
function Park-JacksonPack([string]$name,[string]$receiptName) {
    $mods=Join-Path $game 'mods'
    $source=Join-Path $mods $name
    $disabled=Join-Path $mods 'disabled'
    $receipt=Join-Path $disabled $receiptName
    if(![IO.File]::Exists($source) -and ![IO.File]::Exists($receipt)){return}
    [void][IO.Directory]::CreateDirectory($disabled)
    if([IO.File]::Exists($receipt)){
        $record=Get-Content -LiteralPath $receipt -Raw | ConvertFrom-Json
        if($record.source -cne ('mods\'+$name) -or $record.destination -cnotmatch ('^mods\\disabled\\'+[regex]::Escape($name)+'(?:\.[0-9a-f]{32})?$') -or $record.sha256 -cnotmatch '^[0-9a-f]{64}$'){
            throw 'Invalid r226 pack move receipt.'
        }
    }else{
        $dest='mods\disabled\'+$name
        if([IO.File]::Exists((Join-Path $game $dest))){$dest+='.'+[Guid]::NewGuid().ToString('N')}
        $record=[ordered]@{source='mods\'+$name;destination=$dest;sha256=(FileHash $source);state='pending'}
        $tmp=Join-Path $disabled ([guid]::NewGuid().ToString('N')+'.tmp')
        try{
            [IO.File]::WriteAllText($tmp,($record | ConvertTo-Json))
            [IO.File]::Move($tmp,$receipt)
        }finally{if([IO.File]::Exists($tmp)){[IO.File]::Delete($tmp)}}
    }
    $destination=Join-Path $game $record.destination
    if([IO.File]::Exists($source)){
        if((FileHash $source) -ne $record.sha256 -or [IO.File]::Exists($destination)){throw 'Pack or its reserved destination changed.'}
        [IO.File]::Move($source,$destination)
    }
    if((FileHash $destination) -ne $record.sha256){throw 'Disabled pack did not verify.'}
    if($record.state -ne 'moved'){
        $record.state='moved'
        $tmp=Join-Path $disabled ([guid]::NewGuid().ToString('N')+'.tmp')
        try{
            [IO.File]::WriteAllText($tmp,($record | ConvertTo-Json))
            [IO.File]::Replace($tmp,$receipt,[System.Management.Automation.Language.NullString]::Value)
        }finally{if([IO.File]::Exists($tmp)){[IO.File]::Delete($tmp)}}
    }
}
if(@(Get-Process tlou-ii -ErrorAction SilentlyContinue | Where-Object {$_.Threads.Count -gt 0}).Count){
    throw 'Close the running game before installing this test profile.'
}
$manifest=Get-Content -LiteralPath (Join-Path $PSScriptRoot 'MANIFEST.json') -Raw | ConvertFrom-Json
if(!(Test-Path -LiteralPath $exe -PathType Leaf)){
    throw 'Select the game folder containing the supported tlou-ii.exe (1.6.10721.105).'
}
try{$guard=[IO.File]::Open($exe,[IO.FileMode]::Open,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)}
catch{throw 'Close the running game before installing this test profile. The installer needs exclusive access to tlou-ii.exe.'}
try{
    if((StreamHash $guard) -ne $manifest.gameSha256){
        throw 'Select the game folder containing the supported tlou-ii.exe (1.6.10721.105).'
    }
    $otherCoopAsis=@(
        'T2R.ModClient.asi','NoReturnOnline.asi','NoReturnEncounterJoin.asi',
        'CoopControl.asi','T2RPvpTest.asi','TLOU2MP.asi',
        'NoReturnVestigeJoin.asi',
        'VestigeCrashGuard.asi'
    )
    foreach($dir in @($game,(Join-Path $game 'scripts'),(Join-Path $game 'plugins'),(Join-Path $game 'update'))){
        if(!(Test-Path -LiteralPath $dir -PathType Container)){continue}
        $other=Get-ChildItem -LiteralPath $dir -File -Force -Filter '*.asi' | Where-Object {
            $_.Name -in $otherCoopAsis -or ($dir -ne $game -and $_.Name -in @('NoReturnCoop.asi','NoReturnStandalone.asi'))
        } | Select-Object -First 1
        if($other){throw ("Disable the other co-op ASI before installing ("+$other.FullName+").")}
    }
    $targetPlugin=Join-Path $game 'NoReturnCoop.asi'
    $legacyPlugin=Join-Path $game 'NoReturnStandalone.asi'
    $legacyIni=Join-Path $game 'NoReturnStandalone.ini'
    $migrate=Test-Path -LiteralPath $legacyPlugin -PathType Leaf
    if($migrate -and (Test-Path -LiteralPath $targetPlugin)){throw 'Both co-op plugin names exist. Resolve the duplicate before upgrading.'}
    $active=if($migrate){$legacyPlugin}else{$targetPlugin}
    foreach($path in @($active,$legacyIni)){
        if((Test-Path -LiteralPath $path) -and ((Get-Item -Force -LiteralPath $path).Attributes -band [IO.FileAttributes]::ReparsePoint)){throw 'Linked profile file refused.'}
    }
    $files=@(
        @{Name='winmm.dll'; Source='loader\winmm.dll'; Hash=$manifest.loaderSha256},
        @{Name='NoReturnFreezeCapture-r206.exe'; Source='NoReturnFreezeCapture-r206.exe'; Hash=$manifest.freezeHelperSha256},
        @{Name='NoReturnCoop.asi'; Source='NoReturnCoop.asi'; Hash=$manifest.pluginSha256},
        @{Name='NoReturnCoop.ini'; Source='NoReturnCoop.ini'; Hash=$manifest.standaloneIniSha256; Defaults=$true},
        @{Name='NoReturnCoopEncounters.ini'; Source='NoReturnCoopEncounters.ini'; Hash=$manifest.encounterIniSha256; Defaults=$true}
    )
    if($manifest.PSObject.Properties['ellieMarksSha256']){
        $files += @{Name='mods\No Return Ellie Marks.psarc'; Source='mods\No Return Ellie Marks.psarc'; Hash=$manifest.ellieMarksSha256}
    }
    $pending=@()
    $upgrades=@()
    $previousBuilds=@{
        'cdfca73b7c094e7578131ad00b688a3f822246f47c1627fcff02f631df1f73ff'='r575 round 1'
        'f0d79f1cd1170b1fbb877926e011a372d6e9c2fcb02a476adf22cc27c1dfebe2'='r558 round 1'
        '5b90f3d62f20702c97888c0792fe08c348fbd5283c8c4df80f8393bd695b6c0c'='r385'
        'ce4f9f5098cdabb41c7d2a745dd6d0d1beb35567e39b5ed3ca862d96fbc07723'='r272'
        '733c4abfa102d938b948d13ca186db8a4d4a31e98553e31c1a6e47ac704a6b2a'='r270'
        '8420867b5f396727c5039789afb019e609c12f6857110082ffc91983c126c52e'='r271'
        'cf12df6665d4fa4c176b5129fd9b6f9e7206a15aa38e775e69b8fe1c9fe1d6f8'='r269'
        '86e3e837da5fa82f5f12c5ffe02fc677671d53b8ca0d87401efb6c6c9d588a81'='r268'
        '81524bd60d8a81b3e87b9545bd14549db0f7a6dbba11ba71c24be27df9c721b4'='r267'
        '1528a65676b39b06f441bbb0452c9c7b5ae5c2acde760d86ebdbdfbd10991798'='r266'
        'fd24ae69147c73678a6192b6b1215d7658f2eee55f9c94ad773408fe045ed287'='r265'
        '3e33a37730a3463f7fe308ff06674b46152c975dda778b418d2929c30dda2265'='r264'
        '2391451ba2c622d14a64db3d8c923f3fe1c1b1500e2b66403cf0f1c2a959cc6b'='r263'
        '001d58ce9c05663f1d4160589b5943e2f029f63d069b5524cac3b916cca8699e'='r262'
        '476e33196861f88167d7920ef3adf4bcfcac89e5757a530d8fabf736fbc48e1f'='r261'
        '4b02d2c6289141fc74181baf2dd36b00d1c9fab1329f9b06a544e643affc2469'='r260'
        '0e66e2d4b8768b79655fd00ca189eb14ae1e228c26d8a19aebe0a2e7a83630f7'='r259'
        '555f9fc21e5520f0bc513b76b84fafcbe41448e6868dd187e281adc5f2e21ff8'='r258'
        '0bae3a6bb739ca511cf32abc6fffe124d47e4f010c07e4228928e57d503816e8'='r257'
        '679e8d7fe9eee55909d8be6baa5918eb5e753cbf584fe54c4400b59889c0b23c'='r256'
        'c986d66a06b970bce8dc070bcce2e4ad056a7f89c34e3d08a18c4182047d84de'='r255'
        '61f1a7d747a1654a89894329aec258ca6b3f40f76feae5d16510b96f9a7f595f'='r254'
        '6138b0a785087d737ed85a7f47c5bc9ad0c8381ca1201763567e2fd65c889d01'='r253'
        '5617c24886cde1e718d889ebe2c61c4d5f17773139a5592028b3a7ff83a0a893'='r252'
        '56172f12eecf9a11c71039053230f5c0f3028cc505044f3cf01c476487afda43'='r251'
        '167ad0d2805acb5a98a0fc87d8e1648d8718dcbf10549bb34d154de7d0e1d4c1'='r250'
        '6385e699a4a20c6ecf1f5e426ee842dce50598b9d62399732ce9007552615211'='r249'
        '556c79b93a0740ef92a205abac4cde47ec8c38f381d823290907e880c6188a32'='r248'
        '52640a077d1f91f963694d505ae68f7196abf34b64085c8b9e8d4e79f695cd5e'='r247'
        '2c3b5e7d85b508650f2337d3ea7331095790540cfbe7eca5573625857759810e'='r246'
        'd2a210efd29c01818a28f01b1f58b809b30056dec06f6d7b46321168f72791f8'='r245'
        '6a9f8db8be7a86388085872cca2499eb55261f5c434dcde22229ad078eaf3040'='r244'
        'c694eaedb983cbc13a669b18a547e013aeea19fbb1a29f0d839fc4a39eb82eae'='r243'
        'a75fb7e7731732bf3c4b5dab887b87e54f8cfef0a00f6b64a873d0f4a1bcdba6'='r242'
        '2186d1df92f66e1454607b95699ebef13b2ca0c068060461305a348c128253cb'='r240'
        '062439115d924e62306f2a14097e9e14f6237e0320504dfa0e9c302298f1186b'='r239'
        '37c1cedfc928749ed1b086b3161077b59ac67287b365b19c7b65ae6065137532'='r238'
        '53cbbadecc6f8110bf3aa0076c13580759f71c260582d9f4ad700c9f83f29297'='r237'
        '617280120bb9db99538987001029f1d520f83400c349052396747b0a7a7cdd19'='r236'
        '83cb1a87dd2a597ca8b773b94fdaa8548ba04c5b4fc659587f225eb0802dfb61'='r235'
        'baa9e5f53ec6fa88dcadcfde83895f02f85b19687687f614258b4874dcdc9770'='r234'
        '6bd36c1d1c5dfacb154abca72273c8adc1267d7702a60cde8604fa0cf5a56e2c'='r233'
        '6d7993dc893162c793ed7d2c3e312cf1943e3bf48bf35528a8c70e11d41df2cb'='r232'
        'e4093c5bf508aac23bbdafbfc7e75a68599eabb0f5a039ee846a7f1e3aa6935e'='r231'
        '66911dd59ed230d174c4ea2a9cc32c79e89414ded251eebc4d82865a28c8e6f8'='r230'
        '4ab1cd436fb30bcf92bdb7e150db79e510f3bd9887c5fd9b363c0d672dda33ea'='r229'
        '7be8502f4f37069a8ca370e4deee298852304d15ad84b92cef8a76db5a020013'='r228'
        'b5d99464855fcc8759c63c6556347f2c0187443412e1cab99a0acf0ff4ab9537'='r227'
        '7dbfbfb70cd8024f55af5d9e269faaebdcfcbcd00c13ac92291844057633d60e'='r226'
        '8ccbeabcd161e206a350684bde68308d4a194b908701104884e977c4b8acbe23'='r225'
        'db609005e2f3e4cca2e554cd027b27506b8a68110185cc1680ef1a3936e25b58'='r224'
        'd044dee954d95fc7b6d1c558b3072a4cc0fc04b165193fb1e541e016fd0a6b2b'='r223'
        'd3b92004b57967c51212ffc6c093f96344f2af18846525519032acdad4864c16'='r222'
        'f065afe6889f04a0730c117345a389fd401c792ef0eb34d7cdb85e4db174a076'='r221'
        '364a7d807b449152d6c139638de266d36946c28fd509b05d3a298737afcd7e9c'='r220'
        'bdaa28e6f7b6c133c6310f9a1b86839d2b13c91e27a117cd72b17b4720851f65'='r219'
        'c93f36a4cd1acfcf3119a12881398a76e72aeb5af2e925fb58be9fae9026164b'='r218'
        'a982e00a98eab4deb43c19517efbc347bc519d77946881e393461003209a1e0e'='r217'
        '2ed24f205cd1a3a93b7971b7eccd5d8c8936d0f41ef85dd866d997c536f156b5'='r216'
        '504fd4540607920975f23e7867d12ea255712476f02af14ae583d942be333ccf'='r215'
        '34e0727bb5260d511b5349a7d8022389947542181573bb853f82227c7c6a8579'='r214'
        '073ceb3dd8e381b2046ddab29f272e342f1f2186fdb70d1af9ce42abe9ebd947'='r213'
        '5c4129eb7bb7c0808642060d7ab8c8aa983ea63c53acedf567c9934aee492f78'='r212'
        'fc7ae849654e4f1e4b9557bd8eceee829c722ecdcc546ce6e5216298f509a0a1'='r211'
        'd4fba3611ce8667995a9b3086f1e116db820ba84519526a59d43e696439fbea8'='r210'
        'b74df203b8aa23577ce8c576d2cc3bc79db357b5d17d43e5ff8ca8782e3142b1'='r209'
        '792bdccb7ed704781ccae6449b6db487f88cff5578889e8b978e0761abed0801'='r208'
        '604e64ea51bf05d042fae3433322405727fbe5654dc489d9626edc4e454434ea'='r207'
        'e63f096d6160e335efbcc045535d412992dbeab72f37671a9db5490bd94fe7d0'='r206'
        '4d45204e4959310521801f27e49ce1af40c53293cd2daf940126efb0d0f28f3d'='r205'
        'b41f05e09ae9af07bb27ce5d0d0b0a40c4c737863389054e7c1c006fbd7d4d39'='r204'
        'c04e2040ea5155826aff290802f9e5016f0d7495f3012f516b3587b33b074af0'='r203'
        'a12c7ef1dd299a945dc26fdc3d3c69cce87f4727b8557cc75530ea150ed360ef'='r202'
        'c86dcadd55a0c081065017055ee3cd7f1381c0d6ea5bbe899a2d813750fa94b6'='r201'
        '2de82db7371201e02b2a825226bd82d6e23e06575e0688a4c1b646217b67d3d3'='r200'
        'e0109a98c381b39fdace8822c5cf2fe8bd7e7c01060499e2d82dcb3abbef1aa9'='r199'
        '075d673dd7f4d595ed22bfa440a2ec92ec024b8e777abcdea50e12f32f2d7947'='r198'
        'e6d50abf21d034729cde218602c36154c867cbc19a3b03f931b6b3459695e609'='r197'
        '00a15cd58dcf0ca1f409cdbe33992d2be5eef8f41e2134a8a27a95c72063bf70'='r196'
        '3516f7688ed86f83c93e9762fd7d7eafb421961bf350e61c4e80dd0fdb17c7cb'='r195'
        '3f6160bc4f89f8cc02b34956a8961ff8c782ae6c5bf38bafff0429ec4c040ff0'='r194'
        'c005ab735e6be19d9a67dd0c127ded97a9de0b7acbe6fd642b4c41f6653bf765'='r193'
        '80f6ba151b7cadd4f611b1adad5b6d572a1365edd0500eb55aac0494c452da9a'='r192'
        'b7102b33a052c45047afd6b9726d82d674b3126736fce407852166ec5abdf8c5'='r191'
        '05bca5f526d4d693229cb79e72212f77760b2135c98daf0aaff37beb2724c5a1'='r190'
        '6cd83ba88b8120b7c8d59bcfb5ca7f53de96267459b507bc310f9407ebe712c0'='r189'
        'ea56ae18ac90ebaf56b5c968645b98ba006339b8ce256a5b5c6c388bbe1b73e4'='r188'
        '8e0e00f275bf4b524231830810453285c415a3e8399acea87596955974816bb0'='r187'
        'adbdd8462d41b8b696dbfeb5d4b7922d37d1b669d4d0673e490a56014c3f3495'='r186'
        '541d75192a4718caa0a585adcd3503ceab869d2c5ec868a59059c054583b7a5e'='r185'
        '5c65ff5ca18528745773b863cf357b61a9ef7ec0604ef833f915f65092c8005d'='r184'
        'af0237e0628a0de544622f7d302541d8934cb310de11d8550b493932663b59c7'='r183'
        'ff1bc1658bbfdeefbd8341f418da4f74bf0982a0994e331ee53354e15aa0dd41'='r182'
        'c886ee4aa0952214d2bf37079f43dc137a33c59792c61758a2b9779020fe07f7'='r181'
        'ed0a925f3d059bb8b08420aceea2dfdc63c819211037dd0f420efb03a5c1885f'='r180'
        '9318c52c25f7ddb95671c0c5cb6360cd477e24f61c0962837896c8e733b0c418'='r179'
        '7946ac99f99a960a0424b4171a22f9d7e4bfbafc65b347b8e8b4808f7a34d434'='r178'
        '27aac3ae8bba74eadcf3c7957548bc779bde7ad4e0f34d9b8d8aa0ff351429e2'='r177'
        '12ab864d7e931d016c8f37da5be381c6ba742ff4b4030791645bc92be18f4121'='r176'
        'ae0c3cf6884e60b00b7ba70f6eb732c8c8d162ccc9f3ccf8ee89512f1c6ab2ac'='r175'
        '9fdd5b108d156b422f4faaf679be003464563885375c560480af6bc19527a6db'='r174'
        '9730f0a4d9279537601d1e0660ab7d9d801677845346c1f5bc721ba8d23b0b13'='r173'
        '2c80931fdfa618137d14623501992eba24bdc66e622360ab8fc3fbce52635ed8'='r172'
        'd290468c61f555725c1ee5cdb07e33a0ace3aedddab6fb6156c655590a42061a'='r171'
        '68cd2f9ae2d6e06ca6eb0c8c8bc9304fe011eea778bf530996f6c2ac02bad361'='r170'
        '049954ddba0d4e05cbb456256fd3d6b77e1d443f5d0678dfaa231fd9f342cc67'='r169'
        'b1941f63a5cf78ba7a3a37ffc92258738bd1c75267078b584fa922476359df5c'='r168'
        'e104dd5abe8fa7f85a833b9fab9b9ad08ce5b09bb1d8ced4cf618d084a66791b'='r167'
        '7d2b885d8a7f462c40a5946e908c5c5bde242f70e6e75724f0c679604b2e317d'='r166'
        '329bc42adad8150cb864e1e4be1ea8fef25665e000e7fc0191228812ed0c92e2'='r165'
        '5254c9c88338b2e7b26cc6a20d174d9286a4b92eb0887ca9ac37bd43fc6a5681'='r164'
        '827158a2b30f719db8c84fc464bc8ba8018ba0f3750f2d75fa46dd70bbcf5352'='r163'
        '4332f50f4aaadf0f4380c2c396db23605310f79f8c00f6c435ee4cc27bd46db5'='r162'
        '6e6db5d6f19d64dedbfeb2ea29f6dc17e2168206d1101a649b7a680f3f0882ed'='r161'
        '0b0b6c76df8b30db0725adfd74266504f2ecd4887757c62ad2ba8109d1dc4e49'='r160'
        '8b2d83a66fbf58c8bfbb65017ad8ad09cd01c79c57e4485971a0bdace84a355b'='r159'
        '4cd09e2096a561084ad1701ddd298c2251149ed82eda542b0e564667a8109321'='r157'
        '8c57d93cc9ad139838ec3b2d12572cbae8ab21dff4ed6f9fd0dad11e8f033a18'='r158'
        'a53c23dad6121f0a515bfd303c86144175daf99f1b60b1f3a6527cd8a368a96b'='r155'
        '71d91d23b7ce1af414dbf98aa009c1c85c0a9ee630ff79e0d315740a5fe3d854'='r156'
        '5783fbe71f5604421760ccbf3c91cdf42b65515e27d0fb78f0fc8875998f7c76'='r154'
        '982de76143468e5242b3b167d36cfdb0355c9d12b42c93b1983e4c7c82317ea6'='r153'
        '98226ac7e1174a603704cde73de8613f877c5f27121b364ac8e71981c11b0268'='r152'
        'f9b96484a352f10df4e59c71d5994a8c8f20da622c00feeb019f73c69443be83'='r151'
        '4d15f89cf31213b2df34982ffbccedabd888bcfc6175723a0abd21886da61c50'='r147'
        'b075643137cb527839c125f0ec916cda69b3262e0e87e47eeb733f27b0aea6f9'='r148'
        'f64bcab5f9b503e9c306b2429bf5a9545b0396cb36353bed0cd6ef458152b1f8'='r149'
        'f417fe928f4b3a2748beaddfdb282732b08374648b269012560a63108a2f6378'='r150'
        '12f4a6ccffd7d47450db9ea3bfb006a78572b57b6592a671638f746142a41a48'='r145'
        '96765751b35fc153c0ea5c254907e1788c637110604f7951107481e41a0a132e'='r146'
        'de1dda08e56469ccd7aa593f897fa8fc1e021ecc45fc1ec071806d29967225b3'='r144'
        '6fda51a27bb8b508a143178e0a2cfee5798c3701371c95d7900ebccec039d3fb'='r143'
        'e8c7c309563aea6724d81ca358982a9d63257dcf90690d194242348ffa6b7c88'='r142'
        'e65494af553b51b7b64608225570cd573f3da88a53a0f9d2dde3bbf2c57236f0'='r141'
        'a34d8e73387e6cb4a471f8c6c39167a24cdb6f21db6ed586591d07ed0fe2070d'='r140'
        '185c3b1a589bad416b4174cdec4df90efb07df17c7638b78a23371a551e6d153'='r139'
        '7de5c6d639256f0f41ac24ea7d2c0478e6b2ae766b9ecf057245063e3287e621'='r122'
        '03fdd769b4336edd94bc0e6b50774186846f4d914eed24fdb726e676ae3489dd'='r123'
        'f7406f59bfb1c8ee1cd370707fec0dd392c0ec5e417c0e46e3dae6cff2450a7e'='r124'
        '61fb461d8304991c7d6559b7e0c4679e919d4660dc4979a4f938329900de66e3'='r125'
        'b0fe787297eddef902420be45b56ac5467f4d7c1d5b6762f9b4afb184a9e8dcf'='r126'
        '00936dba4ee34833d6d6462fcbaca7e239f23b8e75836dffa819bfbcb450712f'='r127'
        '9301ba7d1f529c11c3267614619f10ac366fa5ca792b85d3cbebc6014761bd19'='r129'
        'b7e17a01bda864cbdc7992913f49c757123980a4b77f9e8cb32a1ddda02faade'='r130'
        '0e856bff43e9163de1e250f4e3dc1be61788d276b67a2a57bc00b7b24f48ebf8'='r132'
        '7cecfa0ec54c2ca4a9e99beead4f81b6c91fbafd600eff331602a92b82f80736'='r138'
        'd443ff19577a450c65a83208d817137c09c119acc55d1aa8c324f331da0d9085'='r137'
        '5394a3a6525a07b1106fbf5102f96ef85b22238d1c5dcbbeec5bfc7ec268f81f'='r136'
        'c091f18c6441a1af3fa5bd22f73569d7206871316b41a2fad1ec6417b45cc673'='r135'
        '8cfb7e420dbcbb00a92155acb96236de43586cea8ee13dcdfa2582ea776950dc'='r134'
        'f258bfcdf71ff70ab50ed2b4c2fe4f59a7c5aef36e4888279c03953b2b1fb489'='r133'
        '7e777ee22d1f7ead2de0a66ea2b8949333944d2efe40b59da2c4681c6ec1e4fa'='r131'
        'aed4344463ed9fbd2316eb5bf76fc1e2b78d9e093c9d412817f1219054b10743'='r128'
        '5666cfad93385e50137e952b3165f4b5eb76aba93781a8798d0672e8d35043fd'='r121'
        '0196a7285585b8832321c0f1d9d239e5820973cee75ac9d3fb7a722c19fad480'='r120'
        '5fb0ff4f25ab2e6ea738b8ccd5f5298ff6fc4bb688a9a35ca5967d5804824a2b'='r119'
        '160083b35ab784f1870466189926631e46fb5c5614860ef815d4e46f39f77e7f'='r118'
        '902965f9a4386b2e2ac43720deedd15262c35c337172b602738edc70fd6cbf8f'='r1'
        '0aedb13d6f0b15fd4c7a590404796967e16b40ae205b41f207b840516b84c8ec'='r2'
        '1be98c2aba38b910c7b4d225b988bd1abe646d187b205652db82166523320fa0'='r3'
        'c445eae4e70a95eb9c554f692228ae236c66b5d2fe09cada7a1f3a72ea172f64'='r4'
        '6b18a2d496599036b534a1fcb88b536ac0ad7cf16bb4ee484b4070885bd1db4b'='r5'
        'a9731f49082e72dfaa8c1ba8910b2bdfb7611b6b9f2a798edba77a8e3c71a07c'='r6'
        '610732600eeb6383e66de5316804e6d729f95434717e454768e13b3f343ef1aa'='r7'
        '37f3bfbfa6e542afacb69b6661c584634ed042a7f2e416e046947dc751cf3d32'='r8'
        '668dab16db6aea6b790abfa9116a3b1fb8ec5bd2546d7d87386ab5fae1c6d6e1'='r9'
        'bdc7e1736d34633026f193ef789ca45240c1bdb4fd6fa9caa9f83e32d7af8b04'='r10'
        'f3c06cd2a0232250349f7ba005770b5135cb2dd1689a5dba0232c5dd24444794'='r11'
        'aa52121d220812b0f70704daa31d1c544e746baf4062d624215bb0f7c814d82a'='r12'
        '355b17a18c308c213d110ca956b83fa44d4610f98feb0949e90121bca9ea8a87'='r13'
        'd67a12ca5179c3c9f29ebe9335235802a8f03c973bf5d29840c6c6f0b8ee2038'='r14'
        'd78d0b2b6444dba81e0142e33f364b94a71be6b7501fe0a7da55371412e502ae'='r15'
        '8a9585d1b256a3c931ba7987b5d2d3fe19202454729afddb0d04bcfe01ef342e'='r16'
        '1285287b317044bc8c3635b0fb73fa6f2e86010c58924b2f7a84542c8deb7920'='r17'
        'e6502c50d02ca5bcd38bacd047a974867318aa5b9a7c8b8e9e52b95e436cffca'='r18'
        'bc2d152ec6b33ff13144bf99793d2d5c118393e1ee99d99cf8e98eea8437b33d'='r19'
        'bf8841ba17513237bb435d7f29ca1b871f83b92498d60989bc9f478528cc52ea'='r20'
        '18b13049060a0d96f443a761202a29b804ca52e76879dd5b163f81078d41898f'='r21'
        '919feced741934a83db501f205fc57106151b24354972f5de3a31ba30223a451'='r22'
        'ad76d560643d394a2427f5fdf3b34f49de9606df55815ac1f4c3a30acdf88bd1'='r23'
        'b32f3d0b7b74ec1b5ab637ed0bd0d7743b13a11d657265fce1ac45f6d0149ca9'='r24'
        '6f13e91ad072bb6633fc638a5c3a0e1556183d65ad86edaa9ab7db84faedd5ca'='r25'
        '968bdcd941cfb832c0ac295fcdbbcffbcb5efb735f6fcf613c4878ff9e081c5b'='r26'
        'da60fb60e1a5a1818a71c6824d1d0cb29cbd640b6916a278ea6988d5cb2e8d0f'='r27'
        'c6894083a23a975dbdf759880ef597a8e923f000d1b98382ccaadc57f0eeb80c'='r28'
        '7d7836c03803efd667d5c6f614232c4803684d22ae2f18f547584b8c75b3319c'='r29'
        '1fab41f5b26f3a40b910187cc3be1c9f3b6cb2cbfef17abd458b8da50fd3c7d5'='r30'
        '25b0bb52662390739e8b997419549f81755da6fa3da1ff4e33303c86428dd4e4'='r31'
        'e70f392b8be07a20d3573b36a507b6457016c3b6efb57ee3252543b40db5058a'='r32'
        '8ef3ab454263669be46d9056b3c01d671aaabce1539901eac2aab9fd8d7537bc'='r33'
        '14653628c8593d1aa4df70a07935af84aa9292ade004073cf05bb8802d583864'='r34'
        '1d7f7f68284994679d36282782f687d2d1d794d31935033606d78ffcbff081da'='r35'
        '0640b138e70437ea16ba8f8023df9b3707bf51865f70c6d1234f0fc91d50c636'='r37'
        'df104b66e015b8921203c05d8a6622ddd740c4eb9d2929c4ec45a9c9d1905c8a'='r38'
        '99a43d9b86cbc8482d99a402281910f04f66ed367a36f596a2ca7f28cd5f8e39'='r39'
        'b39fbaf850b9c406afdf96ccccb5c179f1cdd2fd27e73280b1eca15e3ce3e3ee'='r40'
        '3d17216a203633b56e2269cb4bed137446d38fc9779c4325f3fad3f04e22f197'='r41'
        'd27a9111f57c565101dbe23972e152a44a316e31acfd8200be5255264fb54d8b'='r42'
        'b3690eceb733e98d6171797ff40c5f46ded19b2a3997d028960a9c18cfa1ebfb'='r43'
        '49a04639404fceda66ea797e2fc961ac8e590e082ff5b55672cdda15905fdaec'='r44'
        '1cf1c5b05fb666ca38a0f3bff30b2490a08bc72a5250b1955bba19e311e44f27'='r45'
        'f7882101e37de13f18c9c072104d3e5c3f8a7e18a59986f3cb5d5b78387d89c6'='r50'
        '7f3c5dd35040f6d0df38702187e0b42515e2d2c2b82468678755f1a71e78599b'='r51'
        '5e072b2dbed5202fab0986d680d5bc012a550ea379bfc8742cef7b658fb6e0a7'='r52'
        'a481ffcbd0a68b31ac0937889438f5359e5658877b3070952236985c59dccf4e'='r53'
        'b02a65954c0902456826c9fb25e03021ed19ae461222c839f5eda00139e44ff6'='r54'
        '44130dcbe9db3668856df622a4e95a8397575c98e049be8f7cfee774599025eb'='r55'
        '330640a6a25f1d177750a7645f20743e7998c44820a85ef34bebbc82a98541d9'='r56'
        '6382c09c96b29aff674819292fd97cdb281bc80fa85c2411989e288290faace7'='r57'
        '9c798b710869929195981ef8d79dae049f4d0b50400bdb4ef4722adee3c6f842'='r58'
        '0add6c1583c5af10ebab50d7f84c2497c7c1333d59241c03ae9d72df680e237d'='r59'
        '28216bb3709ef5f56f7cdc823277c69000c50ce6d0df7759815ae3642248cd26'='r60'
        '68142bbf1d89ce289cb23f6c3e03534ccac9a3e55c2360f287592d20f14fbc2f'='r61'
        'cf8c20701eafe9719b3ff1329007071b10e3d51c324ee63664350e38f71fe243'='r62'
        '8121c777be3fa59aa5247f36a689b3cc53a106a044fcc57a12ea1b96441eb758'='r63'
        'e69e8454bcc69f3f4b9c1386646a464d11e1ef600773fe45c4e65a6ce7902884'='r64'
        '42bdfb44342bfee156ad8cef446ef0f1ab069ecf455d4a561262acd3d24297e7'='r65'
        '8e4fba471921200b7de9d424ff86af7d115664e9e9d96411bf087d041b03dc59'='r66'
        '4c8cad16b1ee775d840ef37d5a07513d175bfff34e232fbf6e6b513d30b3d182'='r67'
        '1ca6e78432a70b1176ca6c1c90abfcbf1d27b190f139acea238a3f504e1bb761'='r68'
        'df3ab5cbc1e501b488f0ae8fde0110ffda2146c957a32c6931dd359ce035983d'='r69'
        '7363885a300c9db1b62ba4ff0991604c712826fce15cbe0811ee0fcce9601dfd'='r70'
        '7806ef5675495d8b5bf99cbc2100c5ffba5fecc707e8105564860eaf9a8873ae'='r71'
        '44ccc24a077f6df505504033f21876f32c1c4e823473c3a168b8d1690556fde7'='r72'
        'f1939881f43397ed751e5ba01acd92473b9827e4480921b12539f0e8c330c0e5'='r74'
        '1b051e90bde478aa5690e74639f9f885a4a2776d4745cebdd0af32820ab6a6cb'='r75'
        '42d32f2244a5a6e1d390d7ed290c236375cad49c9f33b450b5f38c3fc93c7da4'='r76'
        '732231887278d1c1b4ffa89e7a36914c5b587a851d4caf1bedbd8cdbd8508df8'='r77'
        '1b6ce39319a6445536873846715b2f46593c25d5bab11b3a3ffc57822a6882d3'='r78'
        'c468d02790d00051df31e1a9c55f2c04f2be754281c76e9e9653d0c0d234475e'='r79'
        '7606840eb185d57b93ef8cd1bc2e5593ac170376590d5234267458cd2ee8cf29'='r80'
        'd87a2b1955f2638fba44f93c8da54e217ac40e4b6c5235c24f79247ccb04d1a8'='r79 Player FX S2'
        'e1aceb296ff66fa0f39465ceaae8191c0d71f10e792e504a4120ad9ad02d23bc'='r84'
        '52fcf0deb1aa8be916624ebeb8654691312b93b65d5157fe74c390cb9b1a5434'='r85'
        'ac82a0fd241c0ae15e0e0dc1086b33bc55a4d8b85be77e0d20c5a945f51a74a5'='r86'
        'c5dee31cc45c199230f3106961003893237d13a75be594fe737fb6b0b104e2aa'='r87'
        'ea947097980be5569427210068df6c8dbe18ab05e756425d3c72f47030f9c420'='r88'
        'c1bd8321cf06289cfd9fb9ab98968c0d144460617a3ad5eaca28ff8d5eb45bee'='r89'
        '804e1ce963f112d0efa19cbc07ace9f5f419884d9ce5df742793c27727621b78'='r90'
        'ab81bd9f7a29068ff08bc5d7328efbd25cfe5664f45f335b07c10c8927712ba4'='r91'
        'c231315b211cec25987f3fa8d7b9dd6b94e2ac6b0af269eefcc5f5851249fe6d'='r92'
        '79a43c8e2f1fcadfe094211b92678349a97ede2a0e8976b344e35935ba4959e2'='r93'
        '6bc8447309d3260d44eb2205b8fe7003c878077ffefc7988e83b0c307fa34b7b'='r94'
        'c6cca99937bdcd5e02909c7ec1f455bb170f1d2efb7002e17f9b9ac7b84c3ac7'='r95'
        '697b9ff8785657616a595c0845e5d996bf11e864f11c400df71be682a256c338'='r96'
        '3da6b942e24d9e6c8286b629f26e3a4c468a0ad900cdfb9aba3189c81db5ff6c'='r97'
        '6e198216360ec399920f43a4df3a3b8c48a0a871b91db8597b4ef4ee1aeb4c6b'='r98'
        'fda4659b3fdd84743b4a07da3011cecf6b9453039cfbd2b78ed14f6a0186ae0f'='r99'
        '0461e7b6862454b0c44b332a736fc59197173c4dc3c9585f23016dab06f69770'='r100'
        'e09092a43ed7ee72372eb9e076a1e2e88ad89a02b3d5c9f00a438d8019a136ca'='r102'
        'd8af0d3f53f05b53eb3e2096d9380b5fbcedf509277b30436d2fa267e6dcddd8'='r103'
        'c4c1ae3e0594744bfe8d7cae0db7ea2eee766f77bfacb3d6068ca2932b696241'='r104'
        'ad4434d6e2f6389b5a670489573b3e178cb56300024113b058acc76f125ed563'='r105'
        '883f6d6ef9738e4427927ec0dba0f24148ce3362491a2a03badc39a1159c451c'='r106'
        '2653355f609055a32c4627c03380e89d94ef47009c396aa9751e130a99cf3f32'='r107'
        'e28afed3e3fabc67e4cbccce694763ce85360fcc508df85cb6b39dbfcd8b6d06'='r108'
        '5d3043e17ef9dab1bd22ce015d4e879b86dcddbac6b8b5d5081f8918457a6457'='r110'
        'ffec55fac62581cf628cd9d5b71a8778775e1a12eaedd669e5952a447ea6c774'='r111'
        '2eb9db99778326f882696cc27f4cda2377c5dd1b61ea3afc08c460b6cbd6f317'='r112'
        '3e7bde51e3f97739521c89a89fa8611a64a94b3e11e057303f664dc75593ae97'='r113'
        'cbc64db280c47592ce8211f9ae8231874878e80a87417af10bc5137ce8b45904'='r114'
        '222dd5f60511a97a0f39fe9d76293127348eaa44393cd93bb014e7d80c6b5849'='r115'
        '3ec96568ae8f1740ca6374d9ff8f097574daf35b415352c7cfc1dde50de1455b'='r116'
        'bdd2debb82a89672311da15edaab280c91cf2c70968dd5e46925a90315ee8241'='r117'
        'fbdf02aa69af01c67f9dc699e2fe4ab876e2249e8759e115cd3d18ea535cf538'='r109'
        'c672ac38d9bd52cfdcf4d808889cefa5e0dac28cc6857c5c5403d730f5860758'='r101'
        'e332e02ef88d2e61bc339aa7ac198941bb2223c0d49fb9586d9119e41058e32c'='r83'
        '9c63496b441c5feb40d59f088febc667fd14de14df59635d9f5656c328c407a5'='r82'
        'ba035a6a26bae8bf203152c356f58af1063b6017bd9584553117c10d9cb45d18'='r81 Player FX S2'
        'dde84241629b5ae31b74bdadd883fcbf63fdf72ac3bd0435ace3d5a70e790328'='r81'
        '7020818ae8001067ec267713a670c606d300279997282493343347aae1b498db'='r73'
        'ec7da8f231fed5c44be6c68aa42e760661b598180ae6420458f08b244df9290e'='r49'
        '9b45bd51ec69e4fb84d12b4585771ee113643e77476302e883f21ebbf573c308'='r48'
        '220958757d2b77dc68578332b0a4c59131f77f8aa6d3d14a554c03b1a1253a7e'='r47'
    }
    foreach($release in $manifest.installedUpgrade.predecessors.PSObject.Properties){
        if($release.Name -cnotmatch '^r[1-9][0-9]*$' -or $release.Value -cnotmatch '^[0-9a-f]{64}$'){
            throw 'Invalid package predecessor.'
        }
        $previousBuilds[[string]$release.Value]=$release.Name
    }
    # Multiple candidates can share a revision. Accept only explicitly
    # verified plugin hashes without overwriting the numbered release history.
    foreach($candidate in $manifest.installedUpgrade.compatiblePlugins){
        if($candidate -isnot [string] -or $candidate -cnotmatch '^[0-9a-f]{64}$'){
            throw 'Invalid compatible plugin fingerprint.'
        }
        $previousBuilds[$candidate]=$manifest.version
    }
    if($manifest.r46PluginSha256 -cmatch '^[0-9a-f]{64}$'){
        $previousBuilds[[string]$manifest.r46PluginSha256]='r46'
    }
    $loaders=@($manifest.loaderSha256,$manifest.installedUpgrade.pc1Loader,$manifest.installedUpgrade.pc2Loader,$manifest.installedUpgrade.pc3Loader)
    if(!$ExpectedPluginSha256 -and [IO.File]::Exists($active)){
        $loaderPath=Join-Path $game 'winmm.dll'
        if([IO.File]::Exists($loaderPath)){
            $loaderHash=FileHash $loaderPath
            $activeSha=FileHash $active
            if($loaders -ccontains $loaderHash -and ($activeSha -ceq $manifest.pluginSha256 -or $previousBuilds.ContainsKey($activeSha))){
                $ExpectedPluginSha256=$activeSha
            }
        }
    }
    if($ExpectedPluginSha256){
        if(!(Test-Path -LiteralPath $active -PathType Leaf) -or (FileHash $active) -ne $ExpectedPluginSha256){throw 'The selected standalone build changed. Conditional upgrade skipped.'}
    }
    $keepKnownSupportFiles=![IO.File]::Exists($active) -or ($ExpectedPluginSha256 -and
        ($ExpectedPluginSha256 -ceq $manifest.pluginSha256 -or $previousBuilds.ContainsKey($ExpectedPluginSha256)))
    foreach($item in $files){
        $source=Join-Path $PSScriptRoot $item.Source
        if((FileHash $source) -ne $item.Hash){throw ("Package hash mismatch for "+$item.Name)}
        $dest=Join-Path $game $item.Name
        if(Test-Path -LiteralPath $dest){
            if($item.Defaults -and [IO.File]::Exists($dest)){continue}
            $existing=FileHash $dest
            $knownHelper=$keepKnownSupportFiles -and $item.Name -eq 'NoReturnFreezeCapture-r206.exe' -and
                $manifest.installedUpgrade.compatibleFreezeHelpers -ccontains $existing
            if($keepKnownSupportFiles -and $item.Name -eq 'winmm.dll' -and $loaders -ccontains $existing){continue}
            if($existing -ne $item.Hash){
                if(!$knownHelper -and ($item.Name -ne 'NoReturnCoop.asi' -or !$previousBuilds.ContainsKey($existing))){throw ("Another file already occupies "+$dest+". Select a clean test profile.")}
                $upgrades+=@{Source=$source;Dest=$dest;Hash=$item.Hash;Previous=$existing}
            }
        }else{$pending+=@{Source=$source;Dest=$dest;Hash=$item.Hash;Defaults=$item.Defaults}}
    }
    if($migrate -and (!$ExpectedPluginSha256 -or !$keepKnownSupportFiles)){throw 'Unrecognized legacy plugin or loader.'}
    $created=@()
    $stages=@()
    $replaced=$false
    try{
        $planned=@($pending)+$upgrades
        foreach($item in $planned){
            $stage=Join-Path $game ('.NoReturnCoop-'+[Guid]::NewGuid().ToString('N')+'.tmp')
            $stream=[IO.File]::Open($stage,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None)
            $stages+=$stage
            $item.Stage=$stage
            try{
                if($item.Dest -eq (Join-Path $game 'NoReturnCoop.ini') -and [IO.File]::Exists($legacyIni)){
                    $item.LegacyHash=FileHash $legacyIni
                    $bytes=Convert-CoopProfile ([IO.File]::ReadAllBytes($legacyIni))
                    $item.Hash=StreamHash ([IO.MemoryStream]::new($bytes))
                    $stream.Write($bytes,0,$bytes.Length)
                }else{
                    $sourceStream=[IO.File]::OpenRead($item.Source)
                    try{$sourceStream.CopyTo($stream)}finally{$sourceStream.Dispose()}
                }
            }finally{$stream.Dispose()}
            if((FileHash $stage) -ne $item.Hash){throw ("Staged hash mismatch for "+$item.Dest)}
        }
        # Publish settings and support files before activating the new plugin.
        foreach($item in @($pending | Where-Object {$_.Dest -ne $targetPlugin})){
            if($item.LegacyHash -and (FileHash $legacyIni) -ne $item.LegacyHash){throw 'Legacy settings changed.'}
            # On the same volume Move publishes a complete file and refuses an occupied destination.
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($item.Dest))
            try{[IO.File]::Move($item.Stage,$item.Dest)}
            catch [IO.IOException]{if($item.Defaults -and [IO.File]::Exists($item.Dest)){continue};throw}
            $created+=@($item)
            if((FileHash $item.Dest) -ne $item.Hash){throw ("Installed hash mismatch at "+$item.Dest)}
        }
        foreach($upgrade in $upgrades){
            if((FileHash $upgrade.Dest) -ne $upgrade.Previous){throw 'Profile changed during upgrade.'}
            try{[IO.File]::Replace($upgrade.Stage,$upgrade.Dest,[System.Management.Automation.Language.NullString]::Value)}
            catch{throw ("Could not atomically replace "+$upgrade.Dest+". "+$_.Exception.Message)}
            $replaced=$true
            if((FileHash $upgrade.Dest) -ne $upgrade.Hash){throw ("Installed hash mismatch at "+$upgrade.Dest)}
        }
        foreach($item in @($pending | Where-Object {$_.Dest -eq $targetPlugin})){
            if($migrate){
                if((FileHash $legacyPlugin) -ne $ExpectedPluginSha256){throw 'Legacy plugin changed.'}
                # A same-directory rename cannot briefly leave two loadable ASIs.
                [IO.File]::Move($legacyPlugin,$targetPlugin)
                try{
                    [IO.File]::Replace($item.Stage,$targetPlugin,[System.Management.Automation.Language.NullString]::Value)
                }catch{
                    [IO.File]::Move($targetPlugin,$legacyPlugin)
                    throw
                }
                $replaced=$true
            }else{
                if(Test-Path -LiteralPath $legacyPlugin){throw 'Legacy plugin appeared during upgrade.'}
                [IO.File]::Move($item.Stage,$targetPlugin)
                $created+=@($item)
            }
        }
        if((Test-Path -LiteralPath $legacyPlugin) -or (FileHash $targetPlugin) -ne $manifest.pluginSha256){throw 'Co-op plugin readback failed.'}
    }catch{
        if(!$replaced){
            foreach($item in $created){
                if([IO.File]::Exists($item.Dest) -and (FileHash $item.Dest) -eq $item.Hash){
                    Remove-Item -LiteralPath $item.Dest -ErrorAction SilentlyContinue
                }
            }
        }
        throw
    }finally{
        foreach($stage in $stages){if([IO.File]::Exists($stage)){[IO.File]::Delete($stage)}}
    }
    if(!$PreservePackSelection){
        Park-JacksonPack 'NoReturn-Coop-Jackson-One-Runner-v0.1.psarc' 'NoReturnCoop.r226-pack-move.json'
        Park-JacksonPack 'NoReturn-Standalone-Jackson-One-Runner-v0.1.psarc' 'NoReturnStandalone.r226-pack-move.json'
    }
}finally{$guard.Dispose()}
Write-Output ("No Return Co-op @VERSION@ is ready in "+$game)
