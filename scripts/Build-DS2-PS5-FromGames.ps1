#Requires -Version 7.2
<#
.SYNOPSIS
Compila o Dead Space 2 para PS5 usando a pasta Games (Disco 1, Disco 2, Updates e DLC) e, opcionalmente, envia ao console.

.DESCRIPTION
Wrapper de Build-DeadSpace2-PS5.ps1. Monta os parametros a partir da pasta de jogos:

  <GamesDir>\Dead Space 2 (PAL)(DVD1)   Disco 1 (pasta extraida com default.xex)
  <GamesDir>\Dead Space 2 (PAL)(DVD2)   Disco 2 (pasta extraida com default.xex)
  <GamesDir>\*(Disc 1)*.iso             Disco 1 em imagem ISO (usada se a pasta nao existir)
  <GamesDir>\*(Disc 2)*.iso             Disco 2 em imagem ISO (opcional)
  <GamesDir>\Updates                    Title Update 2 (uma pasta por Media ID)
  <GamesDir>\DLC                        Pacotes de DLC (entregues em ds2-data)

O Title Update e escolhido pelo Media ID do Disco 1. O DLC e opcional: se a pasta
nao existir, o build segue sem ela e avisa.

Envio ao PS5 (opcional, por FTP, porta 2121 do ftpsrv):

  -Upload        Envia eboot.bin, sce_sys e sce_module para /data/homebrew/PPSA99205.
                 Basta para atualizar o executavel quando os discos ja estao no console.
  -UploadGame    Envia a pasta inteira do titulo (inclui discos, game\ e ds2.toml).
                 Use na primeira instalacao ou quando os discos mudarem. Sobrescreve
                 o ds2.toml do console. Implica -Upload.
  -UploadDlc     Envia ds2-data (DLC) para /data/ds2. Implica o envio do titulo.
  -DeliveryDir   Pula o build e envia uma entrega existente (pasta com PPSA99205).

Dependencias locais (padrao = pastas do ambiente atual): PS5 Payload SDK, PS5_Vulkan,
RADV Release e o fork rexglue-sdk-ps5 (branch prospero-platform). Cada uma pode ser
trocada pelos parametros. O build roda no WSL (distribuicao -Distro) e a entrega fica
em build\ps5-package dentro do repositorio.

Use -ValidateOnly para conferir os caminhos e ver o comando sem compilar nem enviar.

.EXAMPLE
./scripts/Build-DS2-PS5-FromGames.ps1

.EXAMPLE
./scripts/Build-DS2-PS5-FromGames.ps1 -Upload

.EXAMPLE
./scripts/Build-DS2-PS5-FromGames.ps1 -UploadGame -UploadDlc -Jobs 8

.EXAMPLE
./scripts/Build-DS2-PS5-FromGames.ps1 -DeliveryDir '.\build\ps5-package\20261208T150000Z-a1B2c3' -Upload

.EXAMPLE
./scripts/Build-DS2-PS5-FromGames.ps1 -Jobs 8 -ValidateOnly
#>
[CmdletBinding()]
param(
    [string] $GamesDir = 'C:\Users\Renan\Desktop\Dead Space 2\Games',
    [string] $Disc1Dir,
    [string] $Disc2Dir,
    [string] $UpdatesDir,
    [string] $DlcDir,
    [string] $Distro = 'Ubuntu-24.04',
    [string] $RepoRoot = (Split-Path -Parent $PSScriptRoot),
    # Vazio: o build usa a revisao do ReXGlue fixada em scripts\Build-DeadSpace2-PS5.ps1 (rex_revision).
    # Um caminho local so deve ser passado para testar outra revisao.
    [string] $RexGlueSource,
    [string] $PayloadSdk = 'C:\Users\Renan\Desktop\Longshot\PS5_Longshot_Plus\.local\ps5-deps\ps5-payload-sdk',
    [string] $Ps5Vulkan = 'C:\Users\Renan\Desktop\Longshot\PS5_Longshot_Plus\ps5\deps\PS5_Vulkan',
    [string] $RadvArchive,
    [string] $LogPath,
    [ValidateRange(1, 1024)] [int] $Jobs = 12,
    [switch] $SkipApt,
    [switch] $Upload,
    [switch] $UploadGame,
    [switch] $UploadDlc,
    [string] $DeliveryDir,
    [string] $Ps5Ip = '192.168.1.177',
    [ValidateRange(1, 65535)] [int] $Ps5FtpPort = 2121,
    [string] $Ps5TitleDir = '/data/homebrew/PPSA99205',
    [string] $Ps5DataDir = '/data/ds2',
    [switch] $ValidateOnly
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

# Valores do arquivo de configuracao. Parametros informados na linha de comando vencem.
$configPath = Join-Path $PSScriptRoot 'Build-DS2-PS5-FromGames.config.psd1'
if (Test-Path -LiteralPath $configPath -PathType Leaf) {
    $settings = Import-PowerShellDataFile -LiteralPath $configPath
    $knownParams = (Get-Command -Name $PSCommandPath).Parameters.Keys
    foreach ($key in $settings.Keys) {
        if ($key -notin $knownParams) { throw "Chave desconhecida em ${configPath}: $key" }
        if ($PSBoundParameters.ContainsKey($key)) { continue }
        $value = $settings[$key]
        if ($value -is [string] -and $value -eq '') { continue }
        Set-Variable -Name $key -Value $value
    }
}

# Pastas de midia: as informadas (parametro ou config) ou as derivadas de GamesDir com os nomes padrao.
# Cada disco: a parametro, a pasta extraida padrao, ou um ISO "(Disc N)" na pasta de jogos.
function Resolve-Disc {
    param([string] $Explicit, [string] $FolderName, [int] $Number, [string] $GamesDir)
    if ($Explicit) { return $Explicit }
    $folder = Join-Path $GamesDir $FolderName
    if (Test-Path -LiteralPath $folder -PathType Container) { return $folder }
    $images = @(Get-ChildItem -LiteralPath $GamesDir -File -Filter '*.iso' -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match "\(Disc $Number\)" })
    if ($images.Count -gt 1) {
        throw "Mais de um ISO do Disco ${Number} em ${GamesDir}: $($images.Name -join ', ')"
    }
    if ($images.Count -eq 1) { return $images[0].FullName }
    return $null
}

$Disc1Dir = Resolve-Disc -Explicit $Disc1Dir -FolderName 'Dead Space 2 (PAL)(DVD1)' -Number 1 -GamesDir $GamesDir
if (-not $Disc1Dir) { throw "Disco 1 nao encontrado em $GamesDir (pasta 'Dead Space 2 (PAL)(DVD1)' ou ISO '(Disc 1)')." }
$Disc2Dir = Resolve-Disc -Explicit $Disc2Dir -FolderName 'Dead Space 2 (PAL)(DVD2)' -Number 2 -GamesDir $GamesDir
if (-not $UpdatesDir) { $UpdatesDir = Join-Path $GamesDir 'Updates' }
if (-not $DlcDir) { $DlcDir = Join-Path $GamesDir 'DLC' }

function Get-RequiredPath {
    param([string] $Path, [string] $Description, [switch] $Container)
    if ($Container) {
        if (-not (Test-Path -LiteralPath $Path -PathType Container)) {
            throw "$Description nao encontrado: $Path"
        }
    } elseif (-not (Test-Path -LiteralPath $Path)) {
        throw "$Description nao encontrado: $Path"
    }
    return (Resolve-Path -LiteralPath $Path).Path
}

function Get-Ps5Url {
    param([string] $RemotePath)
    $segments = @($RemotePath.Trim('/').Split('/') | ForEach-Object { [Uri]::EscapeDataString($_) })
    return "ftp://${Ps5Ip}:${Ps5FtpPort}/" + ($segments -join '/')
}

function Test-Ps5Ftp {
    $client = [Net.Sockets.TcpClient]::new()
    try {
        $connect = $client.ConnectAsync($Ps5Ip, $Ps5FtpPort)
        if (-not $connect.Wait(5000) -or -not $client.Connected) {
            throw "PS5 nao responde em ${Ps5Ip}:${Ps5FtpPort}. Confira se o ftpsrv esta rodando e na mesma rede."
        }
    } finally {
        $client.Dispose()
    }
}

function Send-Ps5File {
    param([string] $LocalPath, [string] $RemotePath)
    # --ftp-create-dirs cria as pastas que faltarem no console.
    & curl.exe --silent --show-error --fail --ftp-create-dirs --connect-timeout 20 --max-time 7200 `
        -T $LocalPath (Get-Ps5Url $RemotePath)
    if ($LASTEXITCODE -ne 0) {
        throw "Falha ao enviar $LocalPath para $RemotePath (curl codigo $LASTEXITCODE)."
    }
    Write-Host "  OK  $RemotePath"
}

function Get-RelativeRemote {
    param([string] $BaseDir, [string] $RemoteBase, [string] $File)
    $relative = $File.Substring($BaseDir.Length).TrimStart('\', '/').Replace('\', '/')
    return "$RemoteBase/$relative"
}

function Send-Ps5Delivery {
    param([string] $Delivery)

    $title = Get-ChildItem -LiteralPath $Delivery -Directory |
        Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'eboot.bin') } |
        Select-Object -First 1
    if (-not $title) { throw "Nenhuma pasta de titulo com eboot.bin em $Delivery" }
    if ($title.Name -ne (Split-Path -Leaf $Ps5TitleDir)) {
        throw "A entrega tem a pasta $($title.Name), mas o console espera $(Split-Path -Leaf $Ps5TitleDir). Confira o titleId."
    }

    Test-Ps5Ftp
    Write-Host "Enviando para o PS5 ($Ps5Ip`:$Ps5FtpPort)" -ForegroundColor Cyan

    # O eboot vai primeiro: se o envio cair no meio, o executavel novo ja esta no lugar.
    $titleDir = $title.FullName
    $eboot = Join-Path $titleDir 'eboot.bin'
    if ($UploadGame) {
        $files = @(Get-ChildItem -LiteralPath $titleDir -File -Recurse | Sort-Object { $_.FullName -ne $eboot }, FullName)
    } else {
        $files = @(Get-Item -LiteralPath $eboot)
        foreach ($sub in 'sce_sys', 'sce_module') {
            $subPath = Join-Path $titleDir $sub
            if (Test-Path -LiteralPath $subPath) {
                $files += @(Get-ChildItem -LiteralPath $subPath -File -Recurse)
            }
        }
    }
    foreach ($file in $files) {
        Send-Ps5File -LocalPath $file.FullName -RemotePath (Get-RelativeRemote $titleDir $Ps5TitleDir $file.FullName)
    }

    if ($UploadGame) {
        # A entrega so tem os binarios e o ds2.toml. Os discos e o game/ estao na pasta compartilhada
        # (build\ps5-shared\rom): envia os que o ds2.toml aponta, em /app0 do titulo.
        $romItems = [System.Collections.Generic.List[object]]::new()
        foreach ($line in Get-Content -LiteralPath (Join-Path $titleDir 'ds2.toml')) {
            if ($line -match '^\s*ds2_(disc2_)?iso\s*=\s*"/app0/([^"]+)"') {
                $name = $Matches[2]
                $local = Join-Path $Ps5SharedRom $name
                if (-not (Test-Path -LiteralPath $local)) {
                    throw "O ds2.toml aponta para '$name', mas ele nao esta em $Ps5SharedRom. Rode o build de novo."
                }
                if (Test-Path -LiteralPath $local -PathType Container) {
                    foreach ($f in @(Get-ChildItem -LiteralPath $local -File -Recurse)) {
                        $romItems.Add([pscustomobject]@{ Local = $f.FullName; Remote = Get-RelativeRemote $local "$Ps5TitleDir/$name" $f.FullName })
                    }
                } else {
                    $romItems.Add([pscustomobject]@{ Local = $local; Remote = "$Ps5TitleDir/$name" })
                }
            }
        }
        $gameLocal = Join-Path $Ps5SharedRom 'game'
        if (-not (Test-Path -LiteralPath $gameLocal -PathType Container)) {
            throw "Falta a pasta game (default.xex) em $Ps5SharedRom. Rode o build de novo."
        }
        foreach ($f in @(Get-ChildItem -LiteralPath $gameLocal -File)) {
            $romItems.Add([pscustomobject]@{ Local = $f.FullName; Remote = "$Ps5TitleDir/game/$($f.Name)" })
        }
        foreach ($item in $romItems) {
            Send-Ps5File -LocalPath $item.Local -RemotePath $item.Remote
        }
    }

    if ($UploadDlc) {
        $dlcLocal = Join-Path $Ps5SharedData 'ds2-data'
        if (Test-Path -LiteralPath $dlcLocal -PathType Container) {
            foreach ($file in @(Get-ChildItem -LiteralPath $dlcLocal -File -Recurse)) {
                Send-Ps5File -LocalPath $file.FullName -RemotePath (Get-RelativeRemote $dlcLocal $Ps5DataDir $file.FullName)
            }
        } else {
            Write-Warning "Nao ha DLC em $dlcLocal (sem pacotes de DLC no build). Nada enviado para $Ps5DataDir."
        }
    }
    Write-Host 'Envio concluido.' -ForegroundColor Green
}

$doUpload = $Upload -or $UploadGame -or $UploadDlc
$scriptPath = Join-Path $PSScriptRoot 'Build-DeadSpace2-PS5.ps1'
$repo = Get-RequiredPath -Path $RepoRoot -Description 'Repositorio' -Container
# Pastas compartilhadas entre as builds: ROM (discos e game) e DLC. Cada entrega leva so os binarios.
$Ps5SharedRom = Join-Path $repo 'build\ps5-shared\rom'
$Ps5SharedData = Join-Path $repo 'build\ps5-shared\data'

if ($DeliveryDir) {
    $delivery = Get-RequiredPath -Path $DeliveryDir -Description 'Pasta de entrega' -Container
    if (-not $doUpload) { throw '-DeliveryDir so faz sentido com -Upload, -UploadGame ou -UploadDlc.' }
    if (-not $ValidateOnly) {
        Send-Ps5Delivery -Delivery $delivery
        return
    }
}

$builder = Get-RequiredPath -Path $scriptPath -Description 'Build-DeadSpace2-PS5.ps1'
# Discos: pastas extraidas (com default.xex e o marcador discN_info.txt) ou ISOs. O Disco 2 e opcional.
$disc1 = Get-RequiredPath -Path $Disc1Dir -Description 'Disco 1'
$disc2 = if ($Disc2Dir) { Get-RequiredPath -Path $Disc2Dir -Description 'Disco 2' } else { $null }
$discChecks = [System.Collections.Generic.List[object]]::new()
$discChecks.Add(@($disc1, 1))
if ($disc2) { $discChecks.Add(@($disc2, 2)) }
foreach ($disc in $discChecks) {
    if (Test-Path -LiteralPath $disc[0] -PathType Container) {
        Get-RequiredPath -Path (Join-Path $disc[0] 'default.xex') -Description "default.xex do Disco $($disc[1])" | Out-Null
        Get-RequiredPath -Path (Join-Path $disc[0] "disc$($disc[1])_info.txt") -Description "Marcador do Disco $($disc[1])" | Out-Null
    } elseif ([IO.Path]::GetExtension($disc[0]) -ne '.iso') {
        throw "Disco $($disc[1]) deve ser uma pasta extraida ou um arquivo .iso: $($disc[0])"
    }
}

# Title Update: uma pasta "Title Update 2 - Media ID <ID>" por disco.
$updates = Get-RequiredPath -Path $UpdatesDir -Description 'Pasta Updates' -Container
$updateFolders = @(Get-ChildItem -LiteralPath $updates -Directory | Where-Object Name -Match '^Title Update 2 - Media ID [0-9A-Fa-f]{8}$')
if ($updateFolders.Count -eq 0) {
    throw "Nenhuma pasta 'Title Update 2 - Media ID <ID>' em $updates"
}

# DLC: opcional.
$dlcPath = $DlcDir
$dlc = $null
if (Test-Path -LiteralPath $dlcPath -PathType Container) {
    $dlc = (Resolve-Path -LiteralPath $dlcPath).Path
} else {
    Write-Warning "Pasta DLC nao encontrada em $dlcPath. O build segue sem DLC."
}

# Dependencias locais.
if ($RexGlueSource) {
    $rex = Get-RequiredPath -Path $RexGlueSource -Description 'Fork rexglue-sdk-ps5' -Container
    Get-RequiredPath -Path (Join-Path $rex 'CMakeLists.txt') -Description 'CMakeLists.txt do ReXGlue' | Out-Null
}
$sdk = Get-RequiredPath -Path $PayloadSdk -Description 'PS5 Payload SDK' -Container
$vulkan = Get-RequiredPath -Path $Ps5Vulkan -Description 'PS5_Vulkan' -Container
if (-not $RadvArchive) {
    $RadvArchive = Join-Path $vulkan '.deps\native\radv-release\lib\libvulkan_radeon.ps5.a'
}
$radv = Get-RequiredPath -Path $RadvArchive -Description 'Arquivo RADV Release'

# Confere se a distribuicao WSL existe.
$installed = @(wsl.exe --list --quiet 2>$null | ForEach-Object { ($_ -replace "`0", '').Trim() } | Where-Object { $_ })
if ($installed -notcontains $Distro) {
    throw "Distribuicao WSL '$Distro' nao encontrada. Disponiveis: $($installed -join ', ')"
}

if (-not $LogPath) {
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    $LogPath = Join-Path $repo "build\logs\ps5-build-$stamp.log"
}

$buildArgs = @{
    RepoRoot      = $repo
    Distro        = $Distro
    Disc1         = $disc1
    Disc2         = $disc2
    UpdateDir     = $updates
    PayloadSdk    = $sdk
    Ps5Vulkan     = $vulkan
    RadvArchive   = $radv
    LogPath       = $LogPath
    Jobs          = $Jobs
}
if (-not $disc2) { $buildArgs.Remove('Disc2') }
if ($dlc) { $buildArgs.DlcDir = $dlc }
if ($SkipApt) { $buildArgs.SkipApt = $true }
# Forward the local SDK source. It was validated above but never passed on, so the pinned SDK was built.
if ($RexGlueSource) { $buildArgs.RexGlueSource = $rex }

$uploadPlan = if (-not $doUpload) { 'nao (somente build)' }
    elseif ($UploadGame) { "pasta completa do titulo em $Ps5TitleDir" }
    else { "eboot.bin, sce_sys e sce_module em $Ps5TitleDir" }
if ($UploadDlc) { $uploadPlan += "; DLC em $Ps5DataDir" }

Write-Host 'Build Dead Space 2 PS5 a partir da pasta Games' -ForegroundColor Cyan
Write-Host "  Disco 1 : $disc1"
Write-Host "  Disco 2 : $(if ($disc2) { $disc2 } else { '(nao informado)' })"
Write-Host "  Updates : $updates ($($updateFolders.Count) Media IDs; o do Disco 1 e escolhido automaticamente)"
Write-Host "  DLC     : $(if ($dlc) { $dlc } else { '(nao encontrada)' })"
Write-Host "  Repo    : $repo"
Write-Host "  WSL     : $Distro, $Jobs jobs"
Write-Host "  Log     : $LogPath"
Write-Host "  Envio   : $uploadPlan"

if ($ValidateOnly) {
    if ($doUpload) { Test-Ps5Ftp }
    Write-Host "`nValidacao concluida. Comando que seria executado:" -ForegroundColor Yellow
    $buildArgs.GetEnumerator() | Sort-Object Name | ForEach-Object { Write-Host ("  -{0} '{1}'" -f $_.Key, $_.Value) }
    return
}

$buildStart = Get-Date
& $builder @buildArgs

# A entrega mais recente criada por esta execucao.
$delivery = Get-ChildItem -LiteralPath (Join-Path $repo 'build\ps5-package') -Directory |
    Where-Object { $_.LastWriteTime -ge $buildStart.AddSeconds(-5) -and
        (Test-Path -LiteralPath (Join-Path $_.FullName 'PPSA99205\eboot.bin')) } |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $delivery) {
    throw "Build concluido, mas a entrega nao foi encontrada em $repo\build\ps5-package. Veja o log em $LogPath"
}
Write-Host "`nBuild concluido: $($delivery.FullName)" -ForegroundColor Green

if ($doUpload) {
    Send-Ps5Delivery -Delivery $delivery.FullName
} else {
    Write-Host 'Para enviar ao console: -Upload (executavel) ou -UploadGame (pasta completa).'
}
