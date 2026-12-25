# Makes your own copy of Battlefront (CUSA00640, update 01.12) start in the X-wing VR mission's menu.
# It changes five settings in Patch\initfs_Gen4b and keeps the original beside it. -Undo puts it back.
param([string]$Game,[switch]$Undo)
$ErrorActionPreference='Stop'
if(!$Game){$Game=Read-Host 'Folder of the game (the one with eboot.bin in it, usually called CUSA00640)'}
$Game=$Game.Trim().Trim('"')
if((Split-Path $Game -Leaf) -ieq 'eboot.bin'){$Game=Split-Path $Game -Parent}
if(Get-Process -Name 'shadps4','shadps4-*' -ErrorAction SilentlyContinue){throw 'Close shadPS4 first, then run this again.'}

$stock='b19c52b6cb736f70d44afd57b58eb6e9a28069510439b6c9f90d2cf183f64360'
$ready='6186170be5d7904060b5b123e4361bca418776ad5ee74635d6f40e118e52c6ee'
# Where, what is there, and what it becomes.
$edits=@(
    @(1,'d688','ae89'),
    @(180874,'7472756520','66616c7365'),
    @(186849,'bc9a02022466696c6500b19a02076e616d650011536372697074732f47616d652e63666700137061796c6f6164008c','949b02022466696c6500899b02076e616d650011536372697074732f47616d652e63666700137061796c6f616400e4'),
    @(187707,'4c6576656c732f46726f6e74456e642f46726f6e74456e64','58505f56522f4c6576656c732f53706163652f53706163655f56522f53706163655f56520d0a0947616d652e5374617274506f696e742046726f6e74456e64466c6f770d0a0947616d652e44656661756c744c61796572496e636c7573696f6e2047616d654d6f64653d436f6f703170'),
    @(203944,'30','37')
)
function Get-Sha([byte[]]$data){
    $sha=[Security.Cryptography.SHA256]::Create()
    -join ($sha.ComputeHash($data) | ForEach-Object {$_.ToString('x2')})
}
function Get-Bytes([string]$hex){
    $out=New-Object byte[] ($hex.Length/2)
    for($i=0;$i -lt $out.Length;$i++){$out[$i]=[Convert]::ToByte($hex.Substring($i*2,2),16)}
    ,$out
}

# An update that is installed the way QtLauncher does it sits in a folder of its own.
$file=$null
foreach($base in $Game,"$Game-UPDATE","$Game-patch"){
    $try=Join-Path $base (Join-Path 'Patch' 'initfs_Gen4b')
    if(Test-Path -LiteralPath $try){$file=$try}
}
if(!$file){throw "Patch\initfs_Gen4b was not found in $Game. Is update 01.12 installed?"}
$keep="$file.original"
$now=[IO.File]::ReadAllBytes($file)
$sha=Get-Sha $now

if($Undo){
    if($sha -eq $stock){Write-Host 'This is the original file already.'; return}
    if(!(Test-Path -LiteralPath $keep) -or (Get-Sha ([IO.File]::ReadAllBytes($keep))) -ne $stock){throw "The original was not found: $keep"}
    Copy-Item -LiteralPath $keep -Destination $file -Force
    Write-Host 'The original file is back: Battlefront starts at its normal menu.'
    return
}
if($sha -eq $ready){Write-Host 'Already done: Battlefront starts at the VR menu.'; return}
# Already patched, but set to begin somewhere else in the mission: back to the menu.
$enc=[Text.Encoding]::GetEncoding(28591)
$menu=[regex]::Replace($enc.GetString($now),'Game\.StartPoint +(?:HangarScene|LevelStart|Asteroids|ChaseScene|BattleScene|Epilogue)\r\n',"Game.StartPoint FrontEndFlow`r`n")
$menuBytes=$enc.GetBytes($menu)
if((Get-Sha $menuBytes) -eq $ready){
    [IO.File]::WriteAllBytes($file,$menuBytes)
    Write-Host 'Done: Battlefront starts at the VR menu again.'
    return
}
if($sha -ne $stock){throw 'This is not the original file of update 01.12 for CUSA00640. Nothing was changed.'}

$out=New-Object IO.MemoryStream
$at=0
foreach($e in $edits){
    $old=Get-Bytes $e[1]; $new=Get-Bytes $e[2]
    $out.Write($now,$at,$e[0]-$at)
    for($i=0;$i -lt $old.Length;$i++){if($now[$e[0]+$i] -ne $old[$i]){throw 'Unexpected contents. Nothing was changed.'}}
    $out.Write($new,0,$new.Length)
    $at=$e[0]+$old.Length
}
$out.Write($now,$at,$now.Length-$at)
$done=$out.ToArray()
if((Get-Sha $done) -ne $ready){throw 'The result is not as expected. Nothing was changed.'}
if(!(Test-Path -LiteralPath $keep)){Copy-Item -LiteralPath $file -Destination $keep; Write-Host "Original kept: $keep"}
[IO.File]::WriteAllBytes($file,$done)
Write-Host 'Done: Battlefront starts at the VR menu.'
