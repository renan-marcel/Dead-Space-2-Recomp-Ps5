# Trace de desempenho por quadro (análise no PC)

Esta pasta contém o formato de captura, o analisador e uma captura **sintética** de exemplo. A captura
sintética tem valores inventados para testar a ferramenta. **Não são medições do console.**

## Estado

| Parte | Estado |
|---|---|
| Formato binário de captura (`format.py`) | Pronto, testado |
| Analisador: resumo, piores quadros, explicação, Perfetto, comparação (`analyze.py`) | Pronto, testado no host |
| Captura sintética de exemplo (`synth.py`, `examples/`) | Pronta |
| Gravação real no SDK (`rexglue-sdk-ps5`, SHA `485e7006`) | **Não feita.** Depende de instrumentar o SDK e de uma branch própria dele |
| Captura no PS5 Fat e Pro | **Não feita.** Depende da gravação no SDK e do hardware |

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

## O que falta para medir o console

1. Gravar os eventos no SDK, em uma branch a partir de `485e7006`, com buffers pré-alocados e
   consumidor assíncrono. Com o trace desligado, o caminho de draw não deve consultar relógio nem
   alocar memória.
2. Definir como ativar a captura (variável de ambiente ou configuração) e o diretório de saída no PS5.
3. Validar no console: trace desligado versus ligado, cache frio versus quente, frame blend desligado
   para a comparação principal, e Fat versus Pro com a mesma resolução interna.

Até isso existir, o analisador lê apenas capturas do formato acima, como a sintética.
