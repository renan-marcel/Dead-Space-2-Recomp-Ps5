# Build do título PS5

O [PS5 Builder](../ps5/Builder/README.md) oferece uma interface Windows Forms em .NET 10 para configurar e executar este script.

Execute o script a partir da raiz do repositório com PowerShell 7.2 ou superior. No Windows, ele usa uma distribuição Ubuntu 24.04 x64 instalada no WSL 2. Confira o nome e a versão da distribuição com `wsl --list --verbose` e substitua `Ubuntu-24.04` no exemplo se o nome cadastrado for diferente.

## Compilar sem mídia

```powershell
.\scripts\Build-DeadSpace2-PS5.ps1 -Distro Ubuntu-24.04 -BuildOnly -Jobs 6
```

Na primeira execução, o script instala os pacotes APT ausentes e pode pedir a senha do `sudo` no WSL. Ele prepara o PS5_PayloadSDK, o RADV Release, o runtime do PS5_Vulkan, o ReXGlue Prospero e o título. O cache de compilação fica em `~/.cache/ds2-ps5` por padrão. Use `-SkipApt` se as ferramentas já estiverem instaladas manualmente.

Em um Linux x64 com as dependências instaladas e PowerShell disponível, rode `pwsh -NoProfile -File ./scripts/Build-DeadSpace2-PS5.ps1 -BuildOnly -SkipApt -Jobs 6`. Consulte o [guia do port para PS5](../docs/PS5.md) para conferir a toolchain.

## Preparar a pasta para o console

Informe o Disco 1 da sua cópia do jogo e o `default.xexp` do Title Update 2 para esse disco. Os discos podem ser ISOs ou pastas extraídas. O Disco 2 é opcional.

```powershell
.\scripts\Build-DeadSpace2-PS5.ps1 `
  -Distro Ubuntu-24.04 `
  -Disc1 'D:\DS2\Disc 1.iso' `
  -TitleUpdate 'D:\DS2\TU2\disc001\default.xexp' `
  -Disc2 'D:\DS2\Disc 2.iso' `
  -Jobs 6
```

Em vez de `-TitleUpdate`, `-UpdateDir` aceita a pasta com os pacotes do Title Update 2 (`TU_12K226V_…`), inclusive em subpastas. O script lê o Media ID do Disco 1, escolhe o pacote que o atualiza e extrai dele o `disc001/default.xexp`. Discos NTSC e PAL são aceitos; o `default.xexp` precisa corresponder à região do Disco 1.

`-DlcDir` aponta para a pasta com os pacotes de DLC e também funciona com `-BuildOnly`. O script extrai cada pacote para `ds2-data`, ao lado da pasta do título. O jogo lê o DLC de `/data/ds2`, não de `/app0`. Por isso envie o conteúdo de `ds2-data` (a pasta `0000000000000000`) para `/data/ds2` no console.

```powershell
.\scripts\Build-DeadSpace2-PS5.ps1 `
  -Distro Ubuntu-24.04 `
  -Disc1 'D:\DS2\Disc 1' `
  -Disc2 'D:\DS2\Disc 2' `
  -UpdateDir 'D:\DS2\Updates' `
  -DlcDir 'D:\DS2\DLC' `
  -Jobs 6
```

A saída padrão é `build/ps5-package/<execução>/PPSA99205`. O script imprime o caminho final depois de validar a pasta. Com `-BuildOnly`, a pasta contém somente os arquivos do título, sem os discos e o TU2.

Use `Get-Help .\scripts\Build-DeadSpace2-PS5.ps1 -Full` para ver as opções de build e os caminhos para reaproveitar dependências locais.
