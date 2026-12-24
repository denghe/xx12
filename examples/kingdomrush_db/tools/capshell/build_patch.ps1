param(
    [string]$Swf = 'C:\Codes\xx12\examples\kingdomrush_db\kingdom-rush-12141.swf',
    [string]$Export = 'C:\Soft\krdb_export\scripts\Defense.as',
    [string]$Out = 'C:\Soft\kr_live'
)
# Rebuild a fact-filled copy of the SWF: inject the capture/command loop into
# Defense (DocumentClass) so the game stays its own root, then let FFDec
# recompile that class (AS3 direct editation) and write <Out>\game.swf.
$ErrorActionPreference = 'Stop'
$java = 'C:\Soft\tools\jre\jdk-21.0.13.1+2-jre\bin\java.exe'
$jar = 'C:\Soft\tools\ffdec\ffdec-cli.jar'
$block = [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'patch_block.as'))

$src = [IO.File]::ReadAllText($Export)
$hook = '         this.addEventListener(Event.ADDED_TO_STAGE,this.init);'
if (-not $src.Contains($hook)) { throw 'constructor hook not found' }
$src = $src.Replace($hook, $hook + "`r`n         this.addEventListener(flash.events.Event.ENTER_FRAME,this.krTick);")

$anchor = '      internal function veznan(param1:Array) : Boolean'
if (-not $src.Contains($anchor)) { throw 'class anchor not found' }
$src = $src.Replace($anchor, $block + $anchor)

# FFDec emits package-qualified calls as unresolved variables, so import the
# helpers the probe code uses by short name.
$imp = $src.IndexOf('import ')
if ($imp -lt 0) { throw 'imports not found' }
$src = $src.Substring(0, $imp) + "import flash.utils.getQualifiedClassName;`r`n      " + $src.Substring($imp)

# Kill every cross-domain load: an ad/achievements SWF from agi.armorgames.com or
# server.cpmstar.com sitting on the display list makes BitmapData.draw throw
# SecurityError #2121.  Point them at our own local server, which 404s them.
function Scrub([string]$text) {
    $text.Replace('http://agi.armorgames.com/', 'http://127.0.0.1:8712/').Replace('http://server.cpmstar.com/', 'http://127.0.0.1:8712/')
}
$src = Scrub $src
$pre = Scrub ([IO.File]::ReadAllText('C:\Soft\krdb_export\scripts\Preloader.as'))
$S = [string][char]0xA7   # § -- never write this literal in a .ps1 (encoding)
$ggName = $S + '_-GG' + $S
$qeName = $S + '_-QE' + $S
$qePath = Join-Path (Join-Path 'C:\Soft\krdb_export\scripts' $ggName) ($qeName + '.as')
$qe = Scrub ([IO.File]::ReadAllText($qePath))

$scriptsDir = Join-Path $Out 'patch\scripts'
$ggOut = Join-Path $scriptsDir $ggName
New-Item -ItemType Directory -Force -Path $scriptsDir | Out-Null
New-Item -ItemType Directory -Force -Path $ggOut | Out-Null
[IO.File]::WriteAllText((Join-Path $scriptsDir 'Preloader.as'), $pre)
[IO.File]::WriteAllText((Join-Path $scriptsDir 'Defense.as'), $src)
[IO.File]::WriteAllText((Join-Path $ggOut ($qeName + '.as')), $qe)

& $java -Xmx6g -jar $jar -importScript $Swf (Join-Path $Out 'game.swf') (Join-Path $Out 'patch') | Write-Output
& $java -Xmx6g -jar $jar -decompress (Join-Path $Out 'game.swf') (Join-Path $Out 'game_raw.swf') | Out-Null
$txt = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes((Join-Path $Out 'game_raw.swf')))
"compiled krTick: {0}  krShot: {1}  bytes: {2:N0}" -f $txt.Contains('krTick'), $txt.Contains('krShot'), (Get-Item (Join-Path $Out 'game.swf')).Length
