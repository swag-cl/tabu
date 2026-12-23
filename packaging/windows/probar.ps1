# Instala Tabú en una carpeta con tildes, sin MSYS2 en el PATH, y comprueba lo principal.
param([string]$Instalador, [string]$Salida)
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force $Salida | Out-Null
$Salida = (Resolve-Path $Salida).Path
$app = 'C:\Prueba ñandú\Tabú'
$env:Path = "$env:SystemRoot\System32;$env:SystemRoot"
$script:mal = 0
function Revisar($nombre, $ok) { if ($ok) { "bien   $nombre" } else { "FALLA  $nombre"; $script:mal++ } }
function Correr($exe, $lista, $seg = 240) {
    $p = Start-Process $exe -ArgumentList $lista -PassThru -RedirectStandardOutput "$Salida\out.txt" -RedirectStandardError "$Salida\err.txt"
    $null = $p.Handle
    if (-not $p.WaitForExit($seg * 1000)) { $p.Kill(); "  tardó demasiado"; return 99 }
    Get-Content "$Salida\out.txt", "$Salida\err.txt" -Encoding utf8 | ForEach-Object { "  $_" } | Out-Host
    return $p.ExitCode
}
$r = Correr (Resolve-Path $Instalador).Path @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/CURRENTUSER', '/LANG=es', "/DIR=`"$app`"", "/LOG=`"$Salida\instalador.log`"")
Revisar "instalador (código $r)" (($r -eq 0) -and (Test-Path "$app\tabu.exe"))
$clase = (Get-ItemProperty 'HKCU:\Software\Classes\.gp5' -ErrorAction SilentlyContinue).'(default)'
Revisar "asociación de archivos ($clase)" ($clase -eq 'Tabu.Tablatura')
$exe = "$app\tabu.exe"
Copy-Item tests\demo.gp 'C:\Prueba ñandú\canción.gp'
$c = '"C:\Prueba ñandú\canción.gp"'
foreach ($x in 'wav', 'mp3', 'pdf', 'mid', 'gp') {
    $r = Correr $exe @('-c', "`"$Salida\cancion.$x`"", $c)
    $t = (Get-Item "$Salida\cancion.$x" -ErrorAction SilentlyContinue).Length
    Revisar "exporta $x ($t bytes)" (($r -eq 0) -and ($t -gt 500))
}
$env:TABU_LIBRES = 'C:\Prueba ñandú\libres'
$r = Correr $exe @('--bajar-libres', 'bajo-dedos', 'directa')
Revisar 'descarga sonidos libres' (($r -eq 0) -and ((Get-ChildItem $env:TABU_LIBRES -Filter *.sf2).Count -eq 2))
$r = Correr $exe @('-c', "`"$Salida\cancion-libres.wav`"", $c)
Revisar 'usa los sonidos libres' (($r -eq 0) -and ((Get-FileHash "$Salida\cancion-libres.wav").Hash -ne (Get-FileHash "$Salida\cancion.wav").Hash))
$r = Correr "$app\herramientas\innoextract.exe" @('--version')
Revisar 'innoextract' ($r -eq 0)
# La ventana de verdad
$p = Start-Process $exe -ArgumentList $c -PassThru
Start-Sleep 12
$p.Refresh()
Revisar "ventana abierta ($($p.MainWindowTitle))" ((-not $p.HasExited) -and $p.MainWindowTitle)
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
$img = New-Object System.Drawing.Bitmap $b.Width, $b.Height
[System.Drawing.Graphics]::FromImage($img).CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
$img.Save("$Salida\ventana.png")
$null = $p.CloseMainWindow(); if (-not $p.WaitForExit(8000)) { $p.Kill() }
$r = Correr "$app\unins000.exe" @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART')
Start-Sleep 4
Revisar 'desinstala' (($r -eq 0) -and -not (Test-Path $exe))
"$script:mal fallas"
exit $script:mal
