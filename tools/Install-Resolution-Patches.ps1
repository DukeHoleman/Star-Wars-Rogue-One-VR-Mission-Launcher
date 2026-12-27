# Puts the patches for the VR mission where shadPS4 QtLauncher looks for them (right click the game > Cheats / Patches).
param([string]$User)
$ErrorActionPreference='Stop'
$from=Join-Path $PSScriptRoot 'patches\Rogue One VR'
if(!(Test-Path -LiteralPath $from)){$from=Join-Path (Split-Path $PSScriptRoot -Parent) 'patches\Rogue One VR'}
if(!$User){
    # The launcher uses the folder "user" beside it if there is one, and AppData if not.
    $places=@()
    $running=Get-Process -Name 'shadPS4QtLauncher' -ErrorAction SilentlyContinue | Select-Object -First 1
    if($running -and $running.Path){
        $beside=Join-Path (Split-Path $running.Path -Parent) 'user'
        if(Test-Path -LiteralPath $beside){$places+=$beside}
        elseif(Test-Path -LiteralPath "$env:APPDATA\shadPS4"){$places+="$env:APPDATA\shadPS4"}
    }
    if($places.Count -eq 0){
        Write-Host 'QtLauncher is not running. Start it and run this again, or give its "user" folder here.'
        Write-Host '(In QtLauncher: File > Open shadPS4 Folder)'
        $User=(Read-Host 'Folder').Trim().Trim('"').TrimEnd('\')
    }else{$User=$places[0]}
}
if((Split-Path $User -Leaf) -ieq 'patches'){$User=Split-Path $User -Parent}
if(!(Test-Path -LiteralPath $User)){throw "Not found: $User"}
$to=Join-Path $User 'patches\Rogue One VR'
New-Item -ItemType Directory -Force -Path $to | Out-Null
Get-ChildItem -LiteralPath $from -File | ForEach-Object {Copy-Item -LiteralPath $_.FullName -Destination $to -Force}
Write-Host "Added: $to"
Write-Host 'In QtLauncher: right click Battlefront > Cheats / Patches > Patches, pick the file, tick what you want, Save.'
Write-Host 'Tick ONE picture size only, for the headset or for the desktop. With nothing ticked it plays as on the PS4.'
