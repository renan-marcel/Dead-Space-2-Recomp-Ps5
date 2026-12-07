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

Enquanto o menu está aberto, o jogo não recebe os comandos do controle.

## Opções

| Aba | O que você pode ajustar |
| --- | --- |
| **Gráficos** (*Graphics*) | **Resolução de saída** (*Output resolution*): 720p, 1080p, 1440p ou 4K. **Escala de renderização** (*Render scale*): 1x a 3x. **Upscaler** e **Nitidez** (*Sharpness*): só aparecem em builds com AMD FidelityFX (CAS ou FSR); o build atual do PS5 não tem. **Taxa de quadros** (*Frame rate*): 30 FPS (original) ou 60 FPS (experimental), vale na hora. **VSync**. |
| **Áudio** (*Audio*) | **Volume**, de 0 a 100%. **Mudo** (*Mute*). Valem na hora. |
| **Jogo** (*Gameplay*) | **Idioma do jogo** (*Game language*): English, Français ou Español, os idiomas do disco. **Idioma do menu** (*Menu language*): Português ou English, vale na hora. |
| **Conquistas** (*Achievements*) | Ainda em desenvolvimento: a aba existe e avisa que as conquistas aparecerão ali. |
| **Desempenho** (*Performance*) | Indicadores na tela, cada um ligado à parte e valendo na hora: **Contador de FPS** (*FPS counter*), **Uso de CPU** (*CPU usage*), **Uso de memória** (*Memory usage*) e **Uso de GPU** (*GPU usage*). **Posição dos indicadores** (*Indicator position*): um dos quatro cantos da tela. |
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
- Ainda não há remapeamento de botões, intensidade de vibração, mods (como o FOV), geração de
  quadros nem HDR.
