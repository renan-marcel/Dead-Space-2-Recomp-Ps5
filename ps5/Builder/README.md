# PS5 Builder

Aplicativo Windows Forms em **.NET 10** para configurar e executar o [script de build do PS5](../../scripts/Build-DeadSpace2-PS5.ps1). Ele usa o mesmo fluxo de compilação, verificação de mídia e montagem do título do script.

## Executar no Windows

Instale o SDK do .NET 10, o PowerShell 7.2 ou superior e o Ubuntu 24.04 x64 no WSL 2. Os executáveis `dotnet` e `pwsh` precisam estar no PATH do Windows. Confira o nome cadastrado da distribuição com `wsl --list --verbose`.

Na raiz do repositório, execute:

```powershell
dotnet run --project .\ps5\Builder\Builder.csproj -c Release
```

Também é possível abrir `Builder.csproj` no Visual Studio com suporte a .NET 10 e à carga de trabalho de desenvolvimento para desktop.

## Rodar um build

1. Confirme o repositório e a distribuição na aba **Build**. O Builder procura o script de build entre a pasta atual e as pastas acima dela.
2. Mantenha **Compilar sem mídia** marcado para testar a toolchain. Desmarque para gerar a pasta com o Disco 1, o `default.xexp` do TU2 e, se disponível, o Disco 2. Escolha um arquivo ISO ou uma pasta extraída para cada disco. Para o TU2, informe o arquivo `default.xexp` ou a **Pasta de updates** com os pacotes `TU_…`: o script escolhe o pacote pelo Media ID do Disco 1.
   Em **Pasta de DLC**, indique a pasta com os pacotes de DLC (opcional, também vale com **Compilar sem mídia**). O DLC sai na pasta `ds2-data`, que vai para `/data/ds2` no console. Use **Abrir pasta do DLC** depois do build.
3. Use a aba **Dependências** para indicar instalações existentes, um **Cache de dependências** diferente de `~/.cache/ps5-deps` ou pular o APT. Os campos vazios usam os valores automáticos do script.
4. Clique em **Iniciar build**. O aplicativo mostra o log em tempo real e abre um terminal para a execução. A barra de status mostra a etapa atual e, durante as compilações, uma barra de progresso com feitos/total. Se o WSL pedir a senha do `sudo`, digite-a nesse terminal. Para interromper, use Ctrl+C no terminal.
5. Quando o build terminar, use **Abrir pasta do título** para acessar a saída. Os logs ficam em `%LOCALAPPDATA%\DeadSpace2Ps5Builder\Logs`.

Os campos aceitam caminhos absolutos do Windows e do WSL, conforme o [guia do script](../../scripts/README.md). O caminho para o repositório deve estar acessível no Windows.
