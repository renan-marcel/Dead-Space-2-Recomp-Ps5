# Conquistas no menu PS5

Este documento descreve a aba **Conquistas** do menu de configurações e o estado da integração com RetroAchievements.

## Fontes separadas

| Fonte | Origem dos dados | Estado |
|---|---|---|
| Conquistas do jogo | Catálogo do runtime ReXGlue (`rex::system::AchievementManager`), alimentado pelo XAM | Implementado |
| RetroAchievements | Serviço externo, via `rcheevos` | Indisponível (ver abaixo) |

As conquistas do jogo não são troféus da PlayStation Network, e não devem ser apresentadas como tal.

## Arquitetura (conquistas do jogo)

- **Catálogo:** `ListAchievements()` devolve as entradas (id, nome, descrição, descrição não desbloqueada, pontuação, ícone, flags). O SDK carrega o catálogo de `achievements.toml` ou do XDBF do título, no idioma do usuário.
- **Estado:** `IsUnlocked(id)` e `GetUnlockTime(id)`. O XAM marca as conquistas desbloqueadas pelo jogo.
- **Atualização:** `RegisterUnlockCallback` avisa quando o jogo desbloqueia uma conquista. O callback roda na thread do jogo, e o menu só reconstrói a lista na thread de UI, via `post_to_ui`. O listener é invalidado e removido em `Stop()`.
- **Ícones:** `rex::ui::AchievementIconCache` (SDK) carrega a imagem do XDBF ou um ícone de metadados. Só as faixas visíveis pedem o ícone.
- **Modelo testável:** `src/app/ds2_achievement_list.h` converte entradas do catálogo em linhas e resumo. Testes em `tests/cpp/ds2_achievement_list_test.cpp`.
- A UI só lê dados. Ela não concede conquistas nem chama a lógica de desbloqueio do jogo.

## Limitações das conquistas do jogo

- Conquistas ocultas: o SDK não expõe um flag confirmado para isso. Nome e descrição são mostrados normalmente.
- Progresso parcial: o runtime não fornece um valor confiável. Não é exibido.
- A validação no console ainda está pendente.

## RetroAchievements: bloqueado

A integração não foi implementada. Motivos comprovados:

1. **Conjunto oficial não confirmado.** Não encontramos um conjunto oficial do RetroAchievements para Dead Space 2 na versão Xbox 360. Sem ele, não há como validar o jogo.
2. **Identificação por hash não validada.** Não existe hash de referência confirmado para esta versão. Não reutilizar o Game ID `3535` de materiais anteriores.
3. **Sem mapa de memória.** Os endereços de conquistas não foram levantados para esta versão, e não serão inventados.
4. **Sem transporte validado no PS5.** Nenhuma chamada de rede do `rcheevos` foi testada neste projeto.

Enquanto isso, a aba mostra RetroAchievements como indisponível e não faz login nem chamadas de rede.

Referência consultada: `renan-marcel/mgs-snakes-ps5`, `docs/retroachievements-integration.md` (commit `5b59a08`). Nada foi copiado.

## Pendências

- Camada de integração com RetroAchievements (`src/app/ds2_ra_protocol.h`, PR #21): requisições de login e de identificação por hash, armazenamento do token, mapeamento de IDs e fila de respostas. Não está ligada à tela.
- Ainda falta: parse JSON da resposta e máquina de estados `rc_client`, que exigem vendorar o rcheevos; transporte HTTP no PC e no PS5; ligação com a aba.
- Pausa do jogo enquanto o popup está aberto: Issue #20.
