# Medições mobile (Fase 0) — arena e shaders do deko3d

**Data:** 2026-12-15
**Alvo:** BLUS31029 01.04, lift atual, executável `../pes13-up/build/BLUS31029/PES2013Recomp`.
**Complementa:** `docs/PORTES_ANDROID_SWITCH.md` (§5.1 e §8.3) e `docs/ANDROID_PREPARO.md` (§3).

Nada aqui alterou `port/`, `tools/`, o toolkit ou os saves do dono. As execuções usaram raízes
isoladas (`PS3_GAMEDATA_ROOT`, `PS3_HDD1_ROOT`, `PS3_EDAT_CACHE`, `PS3RECOMP_MSL_CACHE` próprios)
e só pararam os próprios PIDs.

---

## 1. Pegada da arena (já medido; resumo)

Vem de `docs/ANDROID_PREPARO.md` §3, com o mesmo alvo e a sonda `PES_VMPROBE`:

| Sessão | Comprometido (residente + swap, `vmmap`) | Pico `mincore` |
|---|---|---|
| Treino | 282,8 MB | — |
| Amistoso | 305,2 MB | ~431 MB residente, ~512 MB já tocado |
| Vão total | 3,5 GiB mapeados | `low=0x00010000`, `high=0xDF4BC000`, span 3572 MB |

Conclusão para o Switch (que não tem `MAP_NORESERVE` nem fault-and-continue): o uso real é
~0,3 GB, mas o **vão** de 3,5 GiB não pode ser comprometido inteiro. Precisa mover as bases do
runtime (`VM_STACK_BASE`, `VM_SYS_VM_BASE`, `VM_HLE_HEAP_BASE`, `VM_AUDIO_BASE`,
`ppu_hle_inject_base`) para perto do topo das janelas de SPU, reduzindo o vão para ~1,2 GB.
O modelo de tradução (`vm_base + addr`) não muda.

---

## 2. Censo de shaders (amostra: partida + replay)

Caminhada headless (`PS3RECOMP_METAL_HEADLESS=1`, `PAD_SCRIPT` para: título → menu → recusar a
dica de treino → Exhibition → escalações → partida; 300 s), com `RSX_ENGINE_SHADER_DUMP`
ligado. O frame final (1280x720) mostra o replay da partida com o HUD "Replay".

- **475 pipelines** desenhados (arquivos `pipe<N>.{vs,ps}.hlsl`, `.fp.bin`, `.fp.txt`).
- **273 pares (VS, PS) únicos** e **284 shaders únicos** por hash do texto HLSL
  (196 de fragmento, 88 de vértice).
- Dump: 12 MB (só HLSL/ucode; sem texturas).
- Unidades de textura usadas: 0..15. Nenhum índice dinâmico: todas as ocorrências de
  `rsx_tex[...]` e `rsx_samp[...]` têm índice constante no corpus.

Esse é o **recorte de uma partida com replay**, não o corpus completo do jogo. A caminhada
longa já contou 2.653 programas distintos (todos os modos); o censo completo continua sendo
necessário antes do pacote final, mas a amostra já cobre gameplay e replay.

---

## 3. Gate do `uam` (deko3d) — **284/284 compilam**

### Cadeia testada

```
HLSL do decompilador
  └─ transform local (só no offline)        → arrays constantes viram Texture2D/SamplerState individuais
     └─ rsx_hlsl_to_spirv() do toolkit      → SPIR-V 1.0 (glslang 16.6, mesmas opções do Vulkan)
        ├─ spirv-cross --version 450 --combined-samplers-inherit-bindings → GLSL 450 combinado
        └─ uam -s vert|frag                   → .dksh (SASS Maxwell + control section)
```

- `uam` 1.1.0 (`devkitPro/uam`, master) compilado no Mac com `meson 1.11.2`, `mako 1.3.12` e
  **bison 3.8 do Homebrew** (o `/usr/bin/bison` 2.3 do macOS falha em `%define api.pure`).
  `ninja -j2`, 187 alvos, sem patch no código do `uam`.
- Saída: 284 `.dksh`, **1.180.416 bytes** (média 4,2 KB, mínimo 768 B, máximo 17.152 B),
  cabeça `DKSH`. Tempo da cadeia inteira para os 284 únicos: **12,9 s** (~45 ms/shaders).
- **Resultado: 284 ok, 0 avisos, 0 falhas (100%)**. A meta do gate era ≥ 95%.

### Achados de dialeto (importantes para o backend)

1. **Arrays de textura/sampler:** o HLSL do decompilador declara
   `Texture2D rsx_tex[16]` e `SamplerState rsx_samp[16]`; o spirv-cross se recusa a converter
   arrays de imagens/samplers separados para GLSL (`Attempting to use arrays or structs of
   separate samplers`). Como **todo índice é constante** neste corpus, o pré-processamento
   offline troca os arrays por declarações individuais `rsx_texN` / `rsx_sampN`; cada par vira
   um `sampler2D` combinado. Se aparecer índice dinâmico num shader novo, esse shader precisa de
   outro tratamento (ou o gerador de HLSL muda).
2. **Bindings:** `--combined-samplers-inherit-bindings` dá ao sampler combinado o binding da
   textura: `16 + N` (16..31), dentro do limite de 32 samplers do `uam` (as unidades usadas
   foram 0..15). Os UBOs ficam em `b0` (VPConst) e `b1` (PSConstants). Esse é o contrato de
   binding que o backend deko3d deve seguir.
3. **Avisos do `uam` não apareceram** (divisão/módulo inteiro não constante, 64 bits). O
   detector de avisos foi conferido com um GLSL sintético que dispara o aviso de divisão inteira.

### Artefatos

Ficam no diretório temporário da sessão (fora do repositório):
`.../T/opencode/deko3d-gate/` com `hlsl2spv`, `transform_hlsl.py`, `run_gate.py`,
`gate-results.json` e `gate-out/{hlsl,spv,glsl,dksh}`.

---

## 4. Conclusão do gate

- **O deko3d continua viável e é a rota do Switch.** A cadeia offline fecha no Mac sem
  dependência nova de terceiros (glslang e spirv-cross já são do toolkit; `uam` compila no Mac).
- O custo do corpus não é problema: 284 shaders únicos = 1,18 MB de `.dksh`; o corpus completo
  (ordem de milhares de programas) deve ficar em poucos MB.
- O que falta antes de escrever o backend deko3d:
  1. Censo completo dos modos (Master League, Libertadores, treino, Edit, replays) com
     `RSX_ENGINE_SHADER_DUMP` e rodar o mesmo gate no corpus inteiro.
  2. Decidir o empacotamento (`romfs:/shaders/pes13.pak`, hash → offsets de VS/PS) e o par de
     fallback para `miss`.
  3. Mover as bases do runtime e medir o vão real da arena depois disso (item de memória do
     Switch, §8.4 do plano).
