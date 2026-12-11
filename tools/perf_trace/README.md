# Trace de desempenho por quadro (análise no PC)

Esta pasta contém o formato de captura, o analisador e uma captura **sintética** de exemplo. A captura
sintética tem valores inventados para testar a ferramenta. **Não são medições do console.**

## Estado

| Parte | Estado |
|---|---|
| Formato binário de captura (`format.py`) | Pronto, testado |
| Analisador: resumo, piores quadros, explicação, Perfetto, comparação (`analyze.py`) | Pronto, testado no host |
| Captura sintética de exemplo (`synth.py`, `examples/`) | Pronta |
| Gravação no SDK (`rexglue-sdk-ps5`, branch `feature/perf-frame-trace` a partir de `485e7006`) | Implementada e testada no host (self-test C++) |
| Compilação para PS5 com a gravação | Ver a seção **Validação** abaixo |
| Captura real no PS5 Fat e Pro | **Pendente.** Depende de rodar no console e enviar o arquivo |

Pontos instrumentados: quadro guest (swap), preparação de submissão, espera de fence bloqueante,
tempo de GPU por submissão, criação de pipeline (síncrona ou em worker), leitura de streaming com
espera do mutex, aquisição de imagem do swapchain e apresentação com a flag de frame blend.
**Não instrumentados:** tradução de shader (tipo reservado) e o caminho de placeholder de pipeline.
Quando uma medição falta, o relatório diz isso em vez de tratar como zero.

## Como ativar no PS5

```text
REX_PERF_TRACE=1
REX_PERF_TRACE_DIR=<pasta gravável no PS5>      (padrão: perf_trace)
REX_PERF_TRACE_TITLE_BUILD=<identificação do build>
REX_PERF_TRACE_CACHES=cold | warm
REX_PERF_TRACE_FRAME_BLEND=on | off
REX_PERF_TRACE_CONSOLE=fat | pro
```

Com `REX_PERF_TRACE` ausente ou diferente de `1`, nada é gravado e o caminho de desenho não lê o relógio.
O arquivo aparece como `trace_<unix>.ds2trace` na pasta indicada. Ele é fechado quando o processador
gráfico é desligado. Se o jogo travar antes disso, os blocos já escritos continuam válidos.

## SDK usado

O script de build do PS5 fixa o SDK em `485e70067f90`
(`scripts/Build-DeadSpace2-PS5.ps1`, variável `rex_revision`). Esse é o SHA que deve aparecer no
cabeçalho de cada captura. Pontos já existentes nesse commit e que a gravação deve reaproveitar:

- `src/graphics/vulkan/command_processor.cpp`: pool de timestamps Vulkan (`InitializeGpuTimer`,
  `CollectGpuTimer`, `gpu_timer_ns_per_tick_`) e `submission_completed_`.
- `include/rex/graphics/vulkan/command_processor.h`: tempo de GPU por submissão
  (`rex::host_stats::gpu_busy_ns`).
- `src/graphics/command_processor.cpp`: o trace **R1-28** que já existe grava comandos e draws para
  depuração. Ele não mede tempo e não substitui o trace de desempenho.

## Formato

Cabeçalho: `DS2PTRC1`, versão, tamanho do registro e um JSON com a configuração (SDK SHA, build do
título, workers, estado dos caches, resolução interna, frame blend). Depois, registros fixos de 48
bytes com `t_ns`, `dur_ns`, `value`, `thread`, `type`, `guest_frame`, `submission`, `present` e
`flags`. Detalhes estão em `format.py`.

Identificadores:

- `guest_frame`: quadro do jogo, delimitado pelo evento `GUEST_FRAME`. Zero significa desconhecido.
- `submission`: lote submetido à fila Vulkan.
- `present`: tentativa de apresentação.

## Como usar (no PC, com Python da WSL)

```bash
cd tools/perf_trace
python3 -m unittest -v test_perf_trace                 # testes
python3 analyze.py summary examples/synthetic_example.ds2trace
python3 analyze.py worst   examples/synthetic_example.ds2trace 10
python3 analyze.py explain examples/synthetic_example.ds2trace 120
python3 analyze.py perfetto examples/synthetic_example.ds2trace out.json   # abrir em ui.perfetto.dev
python3 analyze.py compare a.ds2trace b.ds2trace
```

Regras do analisador:

- Categorias são somadas como união de intervalos dentro da janela do quadro. Eventos sobrepostos
  em threads diferentes não são contados duas vezes.
- Tempo de GPU aparece separado, porque é tempo de dispositivo, não tempo de parede.
- Medição ausente aparece como "gap", nunca como zero.
- Quadro com eventos perdidos é marcado como incompleto, e a interpretação é omitida.
- Apresentação é medida como intervalo entre chamadas de apresentação, não como tempo de exibição
  na tela.

## Exemplo de saída (sintética)

```
guest frame 120: 62.0 ms wall time
largest CPU-side category: pso_create (22.0 ms, merged intervals)
  pipelines: 1 synchronous, 0 placeholder draws
  streamed bytes in frame: 4194304
  GPU busy (device time, not wall time): 9.0 ms
  evidence: pso_create is the largest recorded CPU interval in this frame.
```

## Validação

Feita no host:
- Self-test C++ da gravação (`tests/perf/frame_trace_selftest.cpp` no SDK): trace desligado não
  escreve nada; captura com duas threads mantém todos os registros; overflow de anel conserva a
  invariante "escritos + LOST = emitidos" (20000 emitidos: 16 escritos, 19984 em LOST).
- O analisador Python lê o arquivo escrito pelo C++ (validação cruzada do formato).
- 15 testes do analisador passam.

Pendente, e precisa do console:
1. Compilar o DS2 para PS5 com o SDK de `feature/perf-frame-trace`.
2. Rodar no PS5 com `REX_PERF_TRACE=1`, no mesmo save e no mesmo trecho, com trace desligado e ligado
   (várias repetições), cache frio e quente, frame blend desligado para a comparação principal, e
   Fat versus Pro com a mesma resolução interna.
3. Medir o custo do próprio trace (diferença de tempo de quadro, memória reservada, taxa de escrita,
   eventos perdidos).

Até a validação no console, os números de qualquer captura real devem ser tratados como não medidos.
