# Menu de configurações do Dead Space 2 Recomp no PS5

O menu permite ajustar a imagem, o som e o idioma durante o jogo, usando só o DualSense. Os nomes em
inglês abaixo ajudam a localizar as opções quando o menu está em inglês.

## Abrir e navegar

| Ação | DualSense |
| --- | --- |
| Abrir ou fechar o menu | Pressione o touchpad e **Options** ao mesmo tempo. |
| Alternar entre abas | Use **L1** e **R1**. |
| Selecionar uma opção | Use **↑** e **↓** no direcional. Segure para repetir. |
| Alterar o valor | Use **←** e **→** no direcional. **✕** também avança o valor. |
| Voltar ou fechar | Use **○**. |
| Restaurar padrões | Use **△** (Y). As opções do menu voltam ao padrão na hora, sem confirmação; o idioma do menu não muda. |

Enquanto o menu está aberto, o jogo não recebe os comandos do controle.

## Opções

| Aba | O que você pode ajustar |
| --- | --- |
| **Gráficos** (*Graphics*) | **Resolução de saída** (*Output resolution*): 720p, 1080p, 1440p ou 4K. **Escala de renderização** (*Render scale*): 1x a 3x. **Upscaler** (*Upscaler*): **Bilinear** (padrão), **CAS** ou **FSR** (AMD FidelityFX 1: EASU para ampliar e RCAS para nitidez). **Nitidez** (*Sharpness*) ajusta o RCAS do FSR ou o CAS, e some com o Bilinear. Valem após reiniciar. **Taxa de quadros** (*Frame rate*): 30 FPS (original) ou 60 FPS (experimental), vale na hora. **Geração de quadros (2x)** (*Frame generation (2x)*): mostra, antes de cada quadro novo do jogo, a mistura dele com o anterior. Vale na hora; atrasa a imagem em um quadro. **VSync**. **Cache de texturas** (*Texture cache*): limite leve (256 a 1024 MB, padrão 384) e máximo (1024 a 2048 MB, padrão 768) da memória de texturas da GPU; mais memória reduz recargas e travadas, ao custo de RAM. Valem após reiniciar. |
| **Áudio** (*Audio*) | **Volume**, de 0 a 100%. **Mudo** (*Mute*). Valem na hora. |
| **Jogo** (*Gameplay*) | **Idioma do jogo** (*Game language*): English, Français ou Español, os idiomas do disco. **Idioma do menu** (*Menu language*): Português ou English, vale na hora. |
| **Conquistas** (*Achievements*) | Lista as conquistas do jogo (catálogo do runtime, desbloqueadas e bloqueadas, com pontos). Atualiza ao desbloquear durante a sessão. Ícones e conquistas ocultas ainda não aparecem. A seção RetroAchievements mostra "indisponível": não há conjunto oficial para este jogo. Use ↑ e ↓ para percorrer a lista. |
| **Desempenho** (*Performance*) | Indicadores na tela, cada um ligado à parte e valendo na hora: **Contador de FPS** (*FPS counter*), **Uso de CPU** (*CPU usage*), **Uso de memória** (*Memory usage*) e **Uso de GPU** (*GPU usage*). **Posição dos indicadores** (*Indicator position*): um dos quatro cantos da tela. |
| **Texturas** (*Textures*) | Texturas personalizadas, experimental (veja [Texturas personalizadas](#texturas-personalizadas)). **Exportar texturas** (*Dump textures*), **Prévia PNG dos dumps** (*PNG dump previews*), **Usar pack de texturas** (*Use texture pack*), **Memória para texturas** (*Texture memory*): 256, 512, 1024 ou 2048 MB, **Tamanho máximo** (*Maximum size*): 2048, 4096 ou 8192. Valem após reiniciar. **Diagnóstico de texturas** (*Texture diagnostics*) vale na hora. A aba só aparece em builds cujo SDK tem texturas personalizadas. |
| **Depuração** (*Debug*) | **Overlay de depuração** (*Debug overlay*): mostra ou oculta. **Nível de log** (*Log level*): Info, Debug ou Trace. |

## Indicadores de desempenho

Os indicadores aparecem num painel no canto escolhido, uma linha por indicador ligado. Os números
são médias de meio segundo.

| Linha | O que mostra |
| --- | --- |
| `FPS  30  (33.3 ms)` | Quadros que o jogo entrega por segundo e o tempo médio entre eles. |
| `CPU  42%` | Tempo de processador usado pelo jogo inteiro, em porcentagem de todos os núcleos que ele pode usar. |
| `MEM  312 / 512 MB` | Memória do Xbox 360 emulado que o jogo ocupa, dos 512 MB do console original. |
| `GPU  71%  (11.8 ms)` | Parte do tempo em que a GPU está desenhando o jogo e o tempo de GPU por quadro. O desenho do menu e a apresentação na tela não entram. Mostra `n/d` se a GPU não informa tempos. |

## Texturas personalizadas

Experimental. O jogo pode exportar as texturas que carrega e trocar qualquer uma delas por uma
versão editada ou em resolução maior, sem alterar os arquivos do disco. Os formatos são os do
ReXGlue (`docs/CUSTOM_TEXTURES.md` do SDK), iguais aos do PC: dumps e packs servem nas duas
plataformas. Este repositório não traz texturas nem packs do jogo.

### Pastas

| Pasta no console | Conteúdo |
| --- | --- |
| `/data/ds2/custom_textures/dump` | As texturas exportadas: `<id>.dds`, `<id>.png` (prévia) e `<id>.toml` (manifesto) para cada uma. |
| `/data/ds2/custom_textures/pack` | O pack em uso: `pack.toml` e a pasta `textures/`. |

`/app0` é só leitura, então o jogo usa essas pastas em `/data/ds2` no lugar das pastas relativas
do SDK. Para usar outras pastas, defina `custom_textures_dump_path` e `custom_textures_pack_path`
no `ds2.toml` da pasta do título ou em `/data/ds2/ds2.toml`. Os caminhos não aparecem no menu.

### Do dump ao pack

1. Na aba **Texturas**, ligue **Exportar texturas** e reinicie o jogo.
2. Jogue pelos trechos cujas texturas você quer trocar. Cada textura é exportada uma vez, mesmo
   entre sessões. Desligue a exportação ao terminar e reinicie.
3. Copie `/data/ds2/custom_textures/dump` para o PC pelo FTP.
4. Edite ou amplie as texturas, salvando cada uma com o mesmo nome (o ID) e a mesma proporção, em
   `.png`, `.tga`, `.dds`, `.hdr`, `.jpg` ou `.bmp`, numa pasta à parte, por exemplo `editadas`.
5. No PC, monte o pack com o `rex-texpack` do SDK (do branch `main` ou do branch do PS5):

   ```
   rex-texpack verify-dump --dump dump
   rex-texpack build --dump dump --input editadas --output pack --name "Meu pack"
   rex-texpack verify-pack --pack pack
   ```

6. Copie o conteúdo da pasta `pack` para `/data/ds2/custom_textures/pack` pelo FTP.
7. Ligue **Usar pack de texturas** e reinicie o jogo.

Com **Diagnóstico de texturas** ligado, o log registra cada textura exportada, trocada ou recusada
e, a cada 10 segundos, os contadores e o tempo gasto no hash, na exportação e na leitura dos DDS.
Uma textura do pack que não serve (formato, tamanho, memória ou arquivo inválido) é registrada no
log e o jogo usa a original.

### Limites

- **Memória para texturas** é o máximo de memória de GPU que as substituições usam; a textura
  original continua carregada ao lado de cada substituição. O PS5 divide a memória entre o jogo e
  a GPU, então prefira 512 MB ou 1024 MB.
- **Tamanho máximo** é a maior largura ou altura aceita para uma substituição.
- Exportar texturas e usar um pack custam tempo no processador a cada textura carregada (o hash) e
  na primeira vez que uma substituição é usada (a leitura do DDS): podem aparecer travadas curtas.
- Texturas 3D e render targets não são exportados nem trocados.
- Uma textura que o jogo reescreve muda de ID a cada vez, e só as versões que estão no pack são
  trocadas.
- Ainda não foi testado num console.

## Salvar e aplicar mudanças

O menu salva cada mudança na hora em `/data/ds2/ds2.toml`, que guarda só as opções do menu. Ao
iniciar, o jogo lê o `ds2.toml` da pasta do título e depois aplica esse arquivo por cima; o resto da
configuração continua vindo da pasta do título. As opções marcadas **Após reiniciar** (*After restart*)
entram em vigor na próxima vez que você iniciar o jogo, e um aviso aparece ao fechar o menu.

Para voltar às configurações originais, apague `/data/ds2/ds2.toml` pelo FTP.

## Limitações conhecidas

- Pressione o touchpad e **Options** juntos. Se um deles for pressionado antes do outro, o jogo
  pode receber esse primeiro botão sozinho (por exemplo, o Options abre a pausa do jogo).
- **60 FPS** é experimental, como o mod `framerate` do PC: a lógica, a física, as animações e as
  cenas do jogo não foram testadas a 60, e em cenas pesadas a taxa pode cair abaixo de 60.
- **Geração de quadros (2x)** é uma mistura simples de dois quadros do jogo, sem movimento: objetos
  em movimento aparecem duplicados (fantasma). Não há estimativa de movimento, e ainda não foi
  testada num console.
- Ainda não há remapeamento de botões, intensidade de vibração, mods (como o FOV) nem HDR.
