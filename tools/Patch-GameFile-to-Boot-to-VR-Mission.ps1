# Makes your own copy of Battlefront (CUSA00640, update 01.12) start in the X-wing VR mission's menu.
# It changes settings in Patch\initfs_Gen4b and keeps the original beside it. -Undo puts it back.
param(
    [string]$Game,
    [switch]$Undo
)
$ErrorActionPreference='Stop'
$remember=Join-Path $PSScriptRoot 'game-folder.txt'
function Find-GameFile([string]$from){
    if(!$from){return $null}
    $from=$from.Trim().Trim('"').TrimEnd('\','/')
    if(!$from -or !(Test-Path -LiteralPath $from)){return $null}
    # The folder of the game is meant, but one inside it, a file in it, or the one around it will do.
    if(Test-Path -LiteralPath $from -PathType Leaf){$from=Split-Path $from -Parent}
    if((Split-Path $from -Leaf) -ieq 'Patch'){$from=Split-Path $from -Parent}
    foreach($base in "$from-UPDATE","$from-patch",$from,(Join-Path $from 'CUSA00640')){
        $try=Join-Path $base (Join-Path 'Patch' 'initfs_Gen4b')
        if(Test-Path -LiteralPath $try){return $try}
    }
    $null
}
if(!$Game -and (Test-Path -LiteralPath $remember)){
    $last=(Get-Content -LiteralPath $remember -TotalCount 1)
    if(Find-GameFile $last){$Game=$last; Write-Host "Game: $Game"}
}
if(!$Game){$Game=Read-Host 'Folder of the game (the one with eboot.bin in it, usually called CUSA00640)'}
if(Get-Process -Name 'shadps4','shadps4-*' -ErrorAction SilentlyContinue){throw 'Close shadPS4 first, then run this again.'}
$file=Find-GameFile $Game
if(!$file){throw "Patch\initfs_Gen4b was not found in $Game. Is update 01.12 installed there?"}
Set-Content -LiteralPath $remember -Value (Split-Path (Split-Path $file -Parent) -Parent)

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

# What the file is now, whatever the start point and picture size in it.
$enc=[Text.Encoding]::GetEncoding(28591)
$points='Game\.StartPoint +(?:FrontEndFlow|HangarScene|LevelStart|Asteroids|ChaseScene|BattleScene|Epilogue)\r\n'
$sizes='Render\.ResolutionScale \d\.\d\r\n\tRender\.ResolutionScaleMax 1\.4\r\n\tRender\.ResolutionScaleDynamicEnabled (?:true |false)\r\n'
if($sha -eq $stock){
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
}else{
    $text=$enc.GetString($now)
    $text=[regex]::Replace($text,$points,"Game.StartPoint FrontEndFlow`r`n")
    $text=[regex]::Replace($text,$sizes,"Render.ResolutionScale 1.0`r`n`tRender.ResolutionScaleMax 1.4`r`n`tRender.ResolutionScaleDynamicEnabled false`r`n")
    $done=$enc.GetBytes($text)
}
if((Get-Sha $done) -ne $ready){throw 'This is not the file of update 01.12 for CUSA00640. Nothing was changed.'}

if((Get-Sha $done) -eq $sha){
    Write-Host 'Already done: Battlefront starts at the VR mission menu.'
    return
}
if($sha -eq $stock -and !(Test-Path -LiteralPath $keep)){Copy-Item -LiteralPath $file -Destination $keep; Write-Host "Original kept: $keep"}
[IO.File]::WriteAllBytes($file,$done)
Write-Host 'Done: Battlefront starts at the VR mission menu.'
