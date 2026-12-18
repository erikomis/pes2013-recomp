# Plano de ação — PES 2013 recomp em Android e Nintendo Switch

**Data:** 2026-12-09 · **Revisão 2 (mesmo dia):** o Switch passa a ser **deko3d** por decisão do dono
(a rota OpenGL/`switch-mesa` da revisão 1 saiu).
**Estado:** proposta (nada foi compilado ou rodado para escrever isto)
**Alvo atual:** BLUS31029 com a atualização 01.04, o mesmo lift usado no macOS/Metal e no Windows/Vulkan.

---

## 1. Resumo executivo

| Alvo | Viabilidade | Caminho gráfico | Esforço estimado | Meta de desempenho |
|---|---|---|---|---|
| **Android** (arm64, Vulkan) | **Alta** — o backend Vulkan do toolkit já existe e usa só Vulkan 1.0 + SDL2 | `rsx_vulkan_backend.c` (o mesmo do Windows) | **8 a 13 semanas** de uma pessoa para um alfa jogável | 45–60 fps em topo de linha (8 Gen 2/3, Dimensity 9200+); 25–40 em intermediário |
| **Switch** (homebrew/Atmosphère) | **Média** — o caminho gráfico nativo (deko3d) é o mais leve que existe na X1, mas exige todos os shaders pré-compilados; a CPU (A57 a 1,02 GHz) e a memória são os limites | **deko3d** (rota escolhida): API nativa da Maxwell, estado mutável como o RSX, sem compilador de shader em runtime — os programas do jogo são compilados no PC e viajam no NRO | **15 a 20 semanas** e risco alto na memória | 15–22 fps a 1,02 GHz; **25–35 fps com overclock (~1,8 GHz)** e cortes. 60 fps não é realista |

**Recomendação de ordem:** Android primeiro. Ele reusa o backend que já roda no Windows, valida toda a camada
portátil (memória, threads, arquivos, áudio, input) e produz um build útil. O Switch herda essa camada, mas
precisa de um backend gráfico novo — **deko3d**, decidido pelo dono — e de um trabalho de desempenho que só
faz sentido depois de medido.

> **Sobre Vulkan no Switch:** existe sim, por fora do devkitPro — o NVK (Mesa) foi portado para a X1 em builds
> da comunidade (`jhuz0/nvk-switch`, `libvulkan.a` estático, API 1.3 verificado em Switch V1; `kkozhelin/turbo-switch-vulkan`
> com Mesa 26.x), e há ports que usam (`UprisingRecompiled`). Não é caminho bloqueado: é o **plano B**. Ele
> traz o Mesa inteiro (dezenas de MB) e compila SPIR-V na A57 em runtime — segundos por shader no primeiro
> uso — exatamente o problema que o deko3d resolve compilando antes. Fica como referência de comparação e
> como saída se o cache offline do deko3d não fechar; não é a rota principal.

> Nada aqui muda o alvo atual. O plano assume que macOS/Metal e Windows/Vulkan continuam funcionando e que
> as mudanças vão para o toolkit compartilhado (`../ps3recomp-pes-up`) via
> `patches/ps3recomp-e85647a-pes13.patch`, como já é feito.

> **Atualização 2026-12-11:** a Fase 1 é menor do que este texto supõe. O toolkit já compila e
> roda em Linux (x64, gcc e clang) e o backend Vulkan já é testado em Linux no CI, então a
> camada portátil existe; Android é Linux/bionic mais a casca do app. O que falta, com
> `arquivo:linha`, está em `docs/ANDROID_PREPARO.md`, junto com a medição da arena. Três itens
> não previstos aqui: **glslang tem de ser cross-compilado para arm64** (o backend compila
> HLSL→SPIR-V em runtime, ligado ao glslang); a janela Vulkan, fora do Windows, só abre com
> `PS3RECOMP_VK_WINDOW=1`; e **nenhum dos dois backends de fiber do `cellFiber` existe no
> Android** — `ucontext` não está no bionic e `host_fiber_aarch64.S` é Apple-only. A medição da
> arena deu **305 MB comprometidos** num amistoso, com 3,5 GiB apenas mapeados: a memória não é
> o problema do Android, o binário de 414 MB é.

---

## 2. O que o código atual já entrega a favor

Fatos verificados no repositório e no toolkit (não são estimativas):

- **Recompilação estática, sem JIT.** O jogo é C++ nativo; não há tradutor em tempo de execução, nem
  problema de W^X/páginas executáveis. Em Android isso evita as restrições de JIT e em Switch evita
  `svcMapProcessCodeMemory`. É a maior vantagem para mobile.
- **arm64 já é alvo.** O build do macOS é Apple Silicon: o lift (66.772 funções, 2,4 GB de C++, 441,5 MB de
  executável) já compila e roda em AArch64, e `runtime/ppu/ppu_vmx.h` tem caminho NEON para o SIMD do
  Cell (VMX), além do escalar.
- **Vulkan 1.0 núcleo, carregado por `dlopen`, com janela SDL2** em todo host que não seja Windows
  (`rsx_vulkan_backend.c`). Só a janela do Windows é Win32. O README do backend diz explicitamente que ele
  roda em driver "1.2-level" como o L4T do Tegra X1 — ou seja, foi escrito para ser conservador.
- **SDL2 já é dependência obrigatória fora do Windows** (cellPad e cellAudio). Android tem SDL2 oficial e
  herda o caminho de input/áudio do macOS. O Switch **não** usa SDL (o do devkitPro arrasta EGL/GL e um
  runtime grande): `pad` e `audout` do libnx entram por `runtime/platform/switch_compat.c`, com o mesmo
  contrato de `cellPad`/`cellAudio`.
- **O motor de desenho é compartilhado** (`rsx_draw_engine.c`) entre Metal e Vulkan: superfícies, MRT,
  texturas de profundidade, compactação de vértices, chaves de pipeline, write-back de alvos pequenos. Um
  backend novo implementa a "superfície do host", não o jogo.
- **Desempenho medido:** 60,0 fps no jogo com **~133 % de um núcleo** de Apple Silicon (p95 17,6 ms), 1,15 GB
  de RSS depois de 22 min, 0 vazamento. O gargalo é CPU, não GPU — o que define a estratégia para mobile.
- **Diálogo de shaders resolvido:** HLSL gerado pelos decompiladores → SPIR-V (glslang) no Vulkan;
  SPIR-V → MSL (spirv-cross) no Metal. Existe cache e prefetch de pacotes de textura.
- **Saves, Option File, cache e VFS** já são caminhos de host configuráveis
  (`PS3_VFS_ROOT`, `PS3_HDD1_ROOT`, `PS3_GAMEDATA_ROOT`, `PS3_EDAT_CACHE`).

---

## 3. O que muda em cada plataforma

| Área | Android | Switch |
|---|---|---|
| **GPU** | Vulkan 1.0 em Adreno/Mali/PowerVR; só precisa de superfície `VK_KHR_android_surface` | **deko3d** (nativo, `switch-dev`): SASS Maxwell pronto no NRO, sem compilador em runtime — o `uam` (devkitPro/uam) roda no PC. Vulkan/NVK existe como plano B |
| **Memória** | `mmap` de 3,5 GiB `PROT_READ\|WRITE \| MAP_NORESERVE` funciona (só VA; páginas sob demanda) | Sem `MAP_NORESERVE` e sem *fault-and-continue*: a arena tem de ser **reservada de verdade**, então o vão tem de encolher (ver §8.4). Modo *application* obrigatório |
| **Memória do processo** | 1,2–1,6 GB de RSS é normal em celular moderno | Modo *applet* (hbmenu normal) tem poucas centenas de MB: **não serve**. Precisa de modo *application* (truque do R+álbum / forwarder NSP) para ~3 GB |
| **Threads** | `pthread` bionic: falta `pthread_setaffinity_np` (usar `sched_setaffinity`), `pthread_set_qos_class_self_np` (usar `setpriority`/`sched_setscheduler`) | `pthread` do newlib/libnx; **prioridade invertida** (`svcSetThreadPriority`, 0 = mais alta); a pilha de 256 MB do thread principal vira alocação de heap |
| **Sinais** | `SIGSEGV/SIGBUS` para acesso desalinhado do convidado: funciona (PPSSPP/Dolphin fazem), mas o debuggerd do Android também os usa — instalar com `sigaction` e encadear | **não existe fault-and-continue**: o handler do libnx imprime e encerra. Nada de commit por `mprotect` (§8.4) |
| **`ucontext`** | bionic: suporte limitado; provável usar o switch AArch64 escrito à mão (`host_fiber_aarch64.S`, ABI AAPCS64) | o mesmo asm serve (AAPCS64), mas **x18 é TLS do Horizon** e a pilha tem de ficar alinhada a 16 |
| **Arquivos** | Sem `hdiutil`: ler o ISO (UDF 2.50) no app ou instalar os arquivos. SAF/`MANAGE_EXTERNAL_STORAGE`, armazenamento privado para saves | `sdmc:`/newlib; **ISO tem 7,9 GB** → exFAT obrigatório se ler o ISO direto; extraído, o maior arquivo é 949 MB (FAT32 serve), total ~7,5 GB |
| **Chaves/PKG** | `decrypt_self.py` é Python: precisa de versão C/C++ no app (AES + chaves fornecidas pelo usuário) ou pré-preparo no PC | idem |
| **Input** | Toque obrigatório (analógico virtual + botões) além de controle SDL | `pad` do libnx (Joy-Con/Pro Controller/handheld), A/B trocados; toque opcional |
| **Áudio** | SDL/AAudio: latência 20–40 ms, foco de áudio, pausa | `audout`/`audren` do libnx; latência maior; mesma fila elástica |
| **Ciclo de vida** | Pausa/retomada, troca de superfície, térmica, tela apagada, rotação travada | Docked/handheld muda resolução e clocks; suspensão do console |
| **Empacotamento** | `.so` de 441 MB, arm64-v8a, páginas de 16 KB (Android 15+), `extractNativeLibs=false` | NRO/NSP de ~250–300 MB com `-Os` + *section GC*; carregar do cartão SD leva segundos |
| **Legal** | Nenhum dado do jogo nem chave no APK; sideload (não serve para a Play Store) | CFW obrigatório; só libnx/mesa (open source); nada do SDK da Nintendo |

---

## 4. Metas e critérios de aceite

| Métrica | Android (topo) | Android (intermediário) | Switch (1,02 GHz) | Switch (OC 1,8 GHz) |
|---|---|---|---|---|
| Jogo (720p interno) | 55–60 fps | 30–45 fps | 15–22 fps | 25–35 fps |
| Menus/carregamento | 60 fps | 60 fps | ≥ 30 fps | 45–60 fps |
| Boot até o título | ≤ 20 s | ≤ 30 s | ≤ 60 s | ≤ 40 s |
| RSS | ≤ 2,0 GB | ≤ 2,0 GB | ≤ 2,4 GB | ≤ 2,4 GB |
| Áudio | sem estalo em partida | idem | idem (com fila maior) | idem |
| Saves | gravar/carregar Option File e ML | idem | idem | idem |

Critério de "alfa jogável": amistoso completo (do apito ao apito), com áudio, controle e save, sem travar,
com o placar/relógio corretos e o placar de eventos do DualSense desligado por padrão.

---

## 5. Fase 0 — a medição que decide (1 a 2 semanas)

**Objetivo:** saber o teto de CPU em arm64 antes de escrever qualquer backend gráfico, e fechar as duas
incógnitas do Switch (memória e shaders) sem precisar do console.

### 5.1 Medições que não precisam do console (3 a 5 dias, só no Mac)

1. **Pegada real da arena de convidado.** Uma varredura de `mincore()` sobre os 3,5 GiB depois de uma
   sessão completa (título → menu → treino → partida → replay) dá o mapa exato de páginas tocadas, o total
   e **o maior endereço de convidado tocado**. É o número que decide o §8.4: se o vão real (main + RSX +
   janelas do runtime) couber em ~1,2 GB, o Switch não precisa de tabela de páginas.
2. **Censo de shaders.** Rodar as caminhadas de hoje com `RSX_ENGINE_SHADER_DUMP=<dir>` ligado. O motor já
   grava `pipe<N>.vs.hlsl`, `.ps.hlsl`, `.fp.bin` e `.fp.txt` por pipeline novo — a pasta **é** o corpus.
   Contar programas distintos por hash, somar bytes e listar quais formatos de render target aparecem.
3. **Ensaio do compilador de shader do deko3d, no PC.** Pegar 20–30 desses HLSL, passar por
   HLSL → SPIR-V (glslang, já no toolkit) → GLSL (spirv-cross, já no toolkit) → `uam` (devkitPro/uam,
   compila no Mac) e medir: quantos compilam, quantos emitem aviso (`integer division`, `64-bit div`),
   quantos falham e por quê. **Isso decide o deko3d** sem escrever uma linha do backend.

**Resultado (2026-12-15) — gate aprovado.** Detalhes e método em `docs/MEDICOES_MOBILE.md`.
A amostra (partida + replay, 300 s headless) deu 475 pipelines, **284 shaders únicos** (196 frag,
88 vert), e a cadeia **HLSL → SPIR-V → GLSL → `.dksh` compilou 284/284 (100 %), com 0 avisos e
0 falhas**, gerando 1,18 MB de `.dksh` em 13 s. O `uam` 1.1.0 compila no Mac (precisa de bison 3.8
do Homebrew, não o 2.3 do macOS). Dois achados que o backend já assume: o HLSL do decompilador usa
arrays `rsx_tex[16]`/`rsx_samp[16]` com índice **sempre constante** (o pré-processamento offline os
troca por declarações individuais, pois o spirv-cross não combina arrays de samplers) e o binding do
sampler combinado é `16 + N` (`--combined-samplers-inherit-bindings`), dentro dos 32 do `uam`. O
censo completo de todos os modos continua pendente.

### 5.2 Medições no aparelho (1 semana)

4. Criar um backend **headless que roda o motor de desenho e descarta a GPU** (equivalente ao
   `PS3RECOMP_METAL_HEADLESS=1` do Mac; o *null backend* atual é Win32 e não executa o motor — mediria de
   menos).
5. Compilar o `port/` com o NDK para `arm64-v8a` e rodar por `adb shell` num celular real, com o mesmo save
   e o mesmo roteiro de `PAD_SCRIPT` que já é usado nas capturas.
6. Medir: fps de *frame* do convidado, CPU por thread, RSS, tempo de boot, quantidade de shaders compilados.
7. Repetir no Switch com devkitPro, **em modo application**, com o mesmo binário null/headless. Se ainda não
   houver Switch disponível, usar um Raspberry Pi 5 (A76 @ 2,4 GHz) como limite superior e um celular antigo
   (A55/A76 @ 2,0 GHz) como referência de "A57 rápido".

**Decisão (gate):**

| Resultado | Ação |
|---|---|
| Android ≥ 45 fps headless em celular topo | seguir para a Fase 2 com meta 60 fps |
| Android 25–45 fps | seguir, com meta 30 fps e `PS3_RES_SCALE=1` |
| Android < 25 fps | parar e fazer primeiro otimização de codegen PPU (ver §9, plano B) |
| Switch ≥ 20 fps a 1,02 GHz | Fase 3 (deko3d) com meta 30 fps + overclock documentado |
| Switch < 20 fps | deko3d continua (é o backend mais barato), meta 30 fps interno + overclock; sem OC, só treino/menus |
| ≥ 95 % dos shaders do censo compilam no `uam` | cronograma do §8.3 vale |
| < 95 % compilam | parar e resolver o dialeto antes do backend (§8.3, plano B com NAK) |
| Vão de convidado tocado ≤ 1,3 GB com as bases do runtime juntas | arena plana no Switch (§8.4, item 1) |
| Vão > 1,3 GB | descer mais as bases ou partir para tabela de páginas (§8.4, item 3, caro) |


**Entregável:** `docs/MEDICOES_MOBILE.md` com a tabela e a decisão.

---

## 6. Fase 1 — camada portátil no toolkit (2 a 3 semanas)

Objetivo: o mesmo código compilar para `arm64-android` e `aarch64-none-elf` sem `#ifdef` espalhado.

| Item | Onde | O que fazer |
|---|---|---|
| Compat de plataforma | `runtime/platform/` | `android_compat.h`, `switch_compat.h`: afinidade (`sched_setaffinity`), prioridade (`setpriority`/`sched_setscheduler`), nome de thread, `pthread_cond_timedwait` com `CLOCK_MONOTONIC` |
| Fiber | `runtime/platform/host_fiber*` | generalizar o switch AArch64 do Apple (ABI AAPCS64); `ucontext` só onde existir |
| Arena de convidado | `port/main.cpp` (`alloc_guest_vm`), `runtime/memory/vm.*` | tamanho e estratégia parametrizados: `mmap` NORESERVE + commit por `mprotect` (Android/Linux) × **alocação única** no Switch, com as bases do runtime reposicionadas (§8.4) |
| Build | `port/CMakeLists.txt`, `cmake/toolchain-android.cmake`, `cmake/toolchain-switch.cmake` | tirar flags de macOS; flags de tamanho (`-Os` no Switch), exceções e RTTI controlados |
| CI | `.github/workflows/` | cross-compile arm64-linux (null) e NDK em cada push; Switch num runner com devkitPro (container) |
| Diagnóstico | `runtime/ps3_log.h` | `PS3_LOG_*` sem `FILE*` bloqueante em Android (logcat opcional) |

Critério de aceite: `cmake --build` para os dois alvos sem warnings novos, e o teste headless da Fase 0
rodando a partir do CI.

---

## 7. Fase 2 — Android (6 a 9 semanas)

### 7.1 Base e empacotamento (1 semana)
- Projeto Gradle + `CMakeLists.txt` externo; `main.cpp` como `SDL_main`, `arm64-v8a` apenas.
- `android:extractNativeLibs=false`, `.so` alinhado a 16 KB, `largeHeap`, `screenOrientation=landscape`,
  `configChanges` para não recriar a Activity.
- APK/AAB **sem** dados do jogo e **sem** chaves; instalação por sideload/GitHub, nunca Play Store.

### 7.2 Superfície Vulkan (1,5 semana)
- `rsx_vulkan_backend.c`: no Android, `SDL_Vulkan_CreateSurface` (o caminho SDL já existe), extensão
  `VK_KHR_android_surface`, escolha de formato pela `VkSurfaceFormatKHR`, `VK_PRESENT_MODE_FIFO`.
- Recriar a swapchain em `SDL_APP_WILLENTERBACKGROUND/DIDENTERFOREGROUND`, `SDL_WINDOWEVENT_SIZE_CHANGED` e
  `VK_ERROR_OUT_OF_DATE_KHR`/`SUBOPTIMAL`.
- **Presente direto** (blit para a swapchain, sem `vkCmdCopyImageToBuffer`); o readback fica só para
  `PS3RECOMP_VK_DUMP`/testes.
- `VkPipelineCache` persistido em `filesDir` (o Android recompila centenas de pipelines no primeiro boot).
- Validar com `vkEnumerateInstanceExtensionProperties`: `VK_KHR_swapchain`, `VK_KHR_maintenance1`.

### 7.3 Dados do jogo (2 semanas) — o maior item "de produto"
Duas opções, ambas válidas; a segunda é mais rápida:
- **A. Ler o ISO no app** com `libudfread` (LGPL, biblioteca separada) sobre o `ParcelFileDescriptor` do SAF;
  o VFS serve `/PS3_GAME/USRDIR/...` direto do ISO. Não copia 7,9 GB; precisa de exFAT no cartão.
- **B. Instalar uma vez**: o app copia `PS3_GAME` para o armazenamento privado (7,5 GB) e usa o mesmo VFS
  do desktop. Simples, mas ocupa espaço e demora ~1 min.
- Decriptar o `EBOOT.BIN` 01.04 no aparelho: portar `decrypt_self.py` para C (AES-CBC + tabela de chaves do
  arquivo do usuário), ou aceitar `EBOOT.elf` já decifrado pelo usuário.
- Saves em `filesDir/savedata`; importar Option File por SAF (`.zip`/pasta) e reaproveitar a lógica de
  `tools/install_savedata.py`; `PS3_EDAT_CACHE` e `PS3RECOMP_MSL_CACHE` no cache do app.

### 7.4 Entrada (1 semana)
- Controle físico via SDL2 (DualSense/DualShock/Xbox) com vibração; mapear o mesmo `cellPad`.
- **Toque obrigatório**: analógico esquerdo virtual, botões X/O/quadrado/triângulo, L1/R1/L2/R2, START,
  direcional; áreas configuráveis e transparência; usar `SDL_Finger`/IME desligado.
- Teclado Bluetooth opcional (depurar sem controle).

### 7.5 Áudio (3 dias)
- SDL/AAudio com `AUDIO_ELASTIC=16` (mesma fila do desktop); `PS3_AUDIO_LATE_WAIT` mantido.
- Foco de áudio (`AAudioStream` pause/resume), mudo quando o app vai para segundo plano, `PS3_AUDIO_VOLUME`.

### 7.6 Ciclo de vida, energia e térmica (1 semana)
- Pausa: parar o frame clock, drenar a FIFO, pausar o mixer; retomar sem perder o estado do jogo.
- `Window.setSustainedPerformanceMode(true)`, `PowerManager` + `ThermalService` (API 29+) para reduzir
  `PS3_RES_SCALE`/desligar SMAA quando o aparelho aquecer.
- Afinidade: threads do convidado nos núcleos "big" (`sched_setaffinity`), áudio com prioridade acima dos
  carregadores (equivalente ao `PS3_PPU_BOOST_BELOW` do macOS).
- Bateria: 60 fps custa 6–9 W; documentar modo 30 fps.

### 7.7 Desempenho (1 a 2 semanas, contínuo)
- Perfilar no aparelho (`simpleperf`, `Perfetto`) e atacar o que o Mac já mostrou: motor de desenho,
  compactação de vértices, upload de constantes, `eng_readback` das bakes 128×128 no carregamento da partida.
- Cache de shader (SPIR-V + pipeline) em disco; prefetch dos pacotes de textura (`PS3_MODS_PREFETCH`).
- Desligar por padrão: LUT/vibração/vinheta/grain, SMAA, MetalFX (não existe), `PS3_RES_SCALE>1`.
- Meta: 60 fps em topo de linha, 30 em intermediário, sem quedas abaixo de 25 em partida.

**Critério de aceite da Fase 2:** amistoso completo em janela, com áudio, toque + controle e save, em dois
aparelhos (um topo, um intermediário), com log de `RSX_PACE_LOG` anexado.

---

## 8. Fase 3 — Switch nativo com deko3d (15 a 20 semanas, com gate próprio)

### 8.0 Por que deko3d, e o que ele cobra

- **O motor de desenho já está isolado atrás de uma vtable** (`rsx_draw_backend`, ~35 funções, em
  `rsx_draw_engine.h`). Metal, Vulkan, D3D12 e o null implementam a mesma. Um backend novo é uma
  implementação dessa vtable — não um port do jogo.
- **deko3d tem o mesmo formato de estado do RSX.** É a API caseira feita a partir da engenharia reversa do
  NVN, para a Maxwell da X1, e o estado dela é *bind* mutável: rasterizer, blend, depth-stencil, atributos e
  buffers de vértice, viewport, scissor. É exatamente o que o motor já carrega em `rsx_be_render_state`. No
  Vulkan esse estado precisa ser cozido numa pipeline imutável e entra na chave de cache; no deko3d ele é
  apenas bindado por desenho. Resultado: **o backend deko3d é menos trabalho que o Vulkan**, e o número de
  variantes de shader cai para "pares (VS, PS)".
- **Ganhos sobre o mesa/nouveau:** Zcull, tiled cache, render targets comprimidos, codegen próprio com dual
  issue, biblioteca de ~500 KB em vez dos ~8 MB+ do Mesa, e overhead de CPU abaixo do OpenGL — que é
  justamente o gargalo deste jogo (60 fps a ~133 % de um núcleo).
- **O preço:** `dkShader` só aceita **SASS Maxwell nativo** em container DKSH. Não existe compilador de
  GLSL/SPIR-V em runtime; é decisão de projeto do deko3d (o PAQ do README responde "the short answer is no").
  O compilador é o `uam`, ferramenta de PC (devkitPro/uam: parser GLSL do Mesa 19.0.8 + backend nv50_ir).
- **Por que isso serve neste jogo:** os shaders vêm do microcódigo do EBOOT, que é estático e finito — dá para
  enumerar todos e compilar antes. Números medidos: os diagnósticos já contaram **298 programas distintos** no
  run que chegou a uma partida e **2.653** num run longo (o teto do corpus, incluindo tudo que o jogo carrega).
  A alguns KB por `.dksh`, isso é um pacote de poucos MB. Um jogo com shader procedural não teria essa saída;
  este tem, e é isso que torna o deko3d viável em vez de teórico.

### 8.1 Base e toolchain (2 semanas)

| Item | O que fazer |
|---|---|
| Toolchain | devkitPro (`dkp-pacman -S switch-dev`), `cmake/toolchain-switch.cmake` (`aarch64-none-elf`/newlib), `-Os -ffunction-sections -Wl,--gc-sections` |
| Tamanho | o lift em `-O1` dá 441 MB no Mac; meta de NRO ~250–300 MB com `-Os` + GC. Medir antes de prometer boot rápido |
| Janela | libnx direto (`nwindowGetDefault`, `nwindowSetDimensions`). **Sem SDL2** no build do Switch: o SDL do Switch arrasta EGL/GL e um runtime grande. Novo `runtime/platform/switch_compat.c` |
| Threads | pthread do newlib. Prioridade é **invertida** em relação ao POSIX (`svcSetThreadPriority`, 0 = mais alta): `PS3_PPU_BOOST_BELOW` mapeia para isso. A pilha de 256 MB do thread principal do `port/main.cpp` vira alocação de heap e precisa encolher |
| Fibers | `host_fiber_aarch64.S` serve (AAPCS64 é o mesmo ABI), mas **x18 é TLS do Horizon e não pode ser tocado**, e a pilha tem de ficar alinhada a 16 bytes |
| Faults | não existe *fault-and-continue*: o handler do libnx imprime e encerra. O `vm_commit()` por `mprotect` (commit sob demanda) **não se aplica** — ver §8.4 |
| Build | `tools/build.sh` ganha o alvo `switch`; o lift continua sendo feito no Mac e o mesmo `recompiled/` é compilado pelo `aarch64-none-elf-g++` |

### 8.2 Backend deko3d (4 a 6 semanas)

Novo `libs/video/rsx_deko3d_backend.c`, implementando a vtable que Metal/Vulkan/D3D12 implementam:

| Vtable do motor | deko3d |
|---|---|
| `init` / `shutdown` | `dk::Device` (origem no canto superior esquerdo, `YAxisPointsUp` — igual ao D3D, então o HLSL não precisa do flip de Y que o Vulkan faz), `dk::Queue`, `DkSwapchain` a partir do `nwindow` |
| `submit_and_wait` | `dkQueueSubmitCommands` + `dkQueueSignalFence` + `dkFenceWait` (o contrato do motor já é síncrono) |
| `pipeline_create/release` | **não compila nada**: hash do par (VS, PS) → `.dksh` pré-compilado (§8.3). O estado vai por bind, não pela pipeline |
| `bind_targets`, clears | um `DkImage` por superfície do motor (`UsageRender\|UsageSample`), `dkCmdBufBindRenderTargets`, `dkCmdBufClearColor/DepthStencil` |
| `bind_textures`, samplers | `DkSampler` + `DkResHandle`. O motor já entrega os formatos decodificados (A8R8G8B8, DXT1/23/45, B8, RGBA16F), todos nativos no deko3d |
| `draw` | `dkCmdBufBindVtxAttribState/BindVtxBufferState`, `dkCmdBufDrawIndexed` |
| `set_viewport/scissor/stencil_ref/blend_color/depth_bias/depth_bounds` | um `dkCmdBufSet*` cada — é onde o deko3d é nitidamente mais simples que a pipeline imutável do Vulkan |
| `readback`, `depth_readback` | cópia para um bloco *staging* + fence + memcpy. É o caminho do write-back das camisas 128×128, cujo custo já existe hoje |
| `present` | blit full-screen para a imagem da swapchain (serve também para o upscale 720p→1080p no dock) + `dkQueuePresentImage` |

- **Memória de GPU:** comprar **um** `DkMemBlock` grande do sistema e subdividir em software — o Primer avisa
  que cada bloco consome recurso limitado do SO. O `storage` explícito do `DkMemBlockMaker` permite apontar
  para memória nossa.
- **A RAM de convidado não precisa ser visível à GPU.** O motor já sobe texturas e vértices por upload
  explícito, que é o que o Metal faz. Isso evita o pior beco do deko3d (residência e sincronização de cache
  gerenciadas à mão) e mantém a arena simples.
- **Fora da v1:** `PS3_RES_SCALE` > 1, filtros, SMAA, LUT, MetalFX. Escala 1, sem pós-processamento,
  `PS3_RES_SCALE_SMALL=native`.

### 8.3 Shaders offline (4 a 6 semanas) — o item que decide

```
ucode do convidado (FP/VP)
  └─ decompilador do toolkit        → HLSL        (já existe)
     └─ glslang (já no toolkit)     → SPIR-V      (mesmo caminho do Vulkan)
        └─ spirv-cross (já no toolkit) → GLSL 4.50 (dialeto do uam)
           └─ uam (PC, devkitPro/uam) → .dksh     (SASS Maxwell + control section)
```

- **Nenhuma dependência nova de terceiros:** glslang e spirv-cross já são dependências do toolkit (Vulkan e
  Metal). O único binário novo é o `uam`, que compila no Mac (C++, sem nada de Switch) ou num container.
- **O dialeto do `uam` impõe três regras ao gerador de GLSL:** bindings explícitos (`layout(binding=N)`),
  **image+sampler combinados** e nenhum uniform fora de UBO. Verificado no gate (2026-12-15): o
  spirv-cross precisa de `--combined-samplers-inherit-bindings` e não converte arrays de samplers; como
  todo índice de `rsx_tex[N]`/`rsx_samp[N]` no corpus é constante, o pré-processamento offline troca os
  arrays por declarações individuais. O sampler combinado herda o binding da textura (`16 + N`, 16..31,
  dentro dos 32 do `uam`); UBOs em `b0`/`b1`. É o contrato que o backend deko3d deve seguir. O gate
  compilou 284/284 shaders únicos da partida + replay, 0 avisos (`docs/MEDICOES_MOBILE.md`).
- **Empacotamento:** `romfs:/shaders/pes13.pak`, índice hash-64 → (offset do VS, offset do PS). O runtime só
  faz busca em tabela; nenhum parsing de shader em tempo de execução.
- **Miss não derruba o desenho:** par embutido (texturizado, sem iluminação) + contador + linha
  `[deko3d] shader miss <hash>`. A cena continua jogável e o hash entra no próximo passe do `uam`, que só
  reescreve o pacote — não exige recompilar o NRO.
- **Avisos a triar:** divisão/módulo inteiro com divisor não constante decai para float, e divisão/raiz de
  64 bits é aproximada. O HLSL do decompilador usa inteiros em alguns pontos; comparar as imagens de Vulkan e
  deko3d nos programas que avisarem.
- **Plano B** se o dialeto brigar: o `NAK` (compilador Maxwell do Mesa/NVK) lê SPIR-V direto e emite SASS;
  faltaria montar a *control section* do DKSH, que é formato do deko3d (documentado no `deko3d.h` e no
  Primer). Elimina duas traduções, mas troca trabalho de shader por trabalho de ferramenta — só compensa se o
  `uam` travar.
- **Censo:** `RSX_ENGINE_SHADER_DUMP` já grava `pipe<N>.vs.hlsl`, `.ps.hlsl`, `.fp.bin` e `.fp.txt` por
  pipeline novo. Uma caminhada completa no Mac com isso ligado **é** o corpus; deduplicar por hash e gerar o
  pacote. Rodar de novo a cada modo de jogo novo coberto.

### 8.4 Memória (2 a 3 semanas) — o risco de verdade

- No Horizon não há `MAP_NORESERVE` nem retomada depois de fault: a arena **é** memória comprometida. Os
  3,5 GiB de hoje (`0x00010000..0xE0000000`, planos) não cabem: o modo application dá ~3,2 GB e o código
  sozinho ocupa centenas de MB.
- **O modelo de tradução não muda** (`vm_base + addr`, que é o que mantém o código recompilado rápido). O que
  muda é o *vão*:
  - **1. Mover as bases do runtime (preferida).** Só três faixas são fixadas pelo jogo: memória principal
    (`0x00010000..0x10000000`), RSX (`0x10000000..0x20000000`) e as janelas de SPU (`0x30000000`). Todo o
    resto é escolha nossa: `VM_STACK_BASE` (0xD0000000), `VM_SYS_VM_BASE` (0x60000000), `VM_HLE_HEAP_BASE`,
    `VM_AUDIO_BASE`, pilhas de callback e `ppu_hle_inject_base` — que já é variável justamente porque o mapa
    do título muda. Aproximando essas bases do topo das janelas de SPU, o vão cai para ~1,2 GB, que cabe ao
    lado do código.
  - **2. O tamanho do vão é medido, não estimado.** A varredura de `mincore()` do §5.1 dá o maior endereço
    realmente tocado e o total. Se o jogo usa ~500 MB de RAM de convidado (a PS3 tem 256 + 256 MB), 1,2 GB
    deixa folga; se o maior endereço tocado passar disso, as bases descem mais.
  - **3. Tabela de páginas** só se 1 e 2 falharem. Custa no caminho quente de toda leitura de memória do
    convidado — último recurso, não primeiro.
- **Modo application obrigatório** (R+álbum ou forwarder NSP): no modo applet o processo recebe uma fração da
  memória e o jogo nem inicializa. O build tem de detectar e avisar na tela, não travar.
- Log de boot: `[mem] arena %u MB, %u tocados, pico %u`, para o dono ver o consumo.

### 8.5 Sistema (2 semanas)

| Área | O que fazer |
|---|---|
| Input | libnx `pad` (Pro Controller, Joy-Con, handheld); trocar A/B; `padUpdate` no laço de frames; toque opcional no handheld |
| Áudio | `audout` (48 kHz estéreo, 2–4 buffers de ~1024 quadros) mantendo a fila elástica; medir com `AUDIO_GAPLOG=1`; `audren` só se a latência incomodar |
| Armazenamento | `sdmc:/switch/pes13/` para saves, cache e pacote de shader; o ISO tem 7,9 GB (exFAT obrigatório) ou a árvore extraída (~7,5 GB, maior arquivo 949 MB, cabe em FAT32) |
| Dock/handheld | `appletGetOperationMode` → 720p no handheld, 1080p no dock; recriar a swapchain; resolução interna continua 720p ou menor |
| Suspensão | `appletMainLoop` + `appletGetFocusState`; pausar o frame clock como no Android |
| Vídeo do jogo | os `.sfd` (intro/menu) rodam em PPU/SPU; nada a portar, só conferir que o caminho não depende de codec do host |

### 8.6 Desempenho (3 a 5 semanas)

- **Orçamento honesto:** 133 % de um núcleo Apple Silicon a 60 fps. A A57 a 1,02 GHz tem uma fração do IPC e
  da frequência; a conta fecha em **15–22 fps** sem overclock. Com `sys-clk` (CPU 1,8 GHz, GPU 921 MHz, RAM
  1600) e corte para 30 fps interno, **25–35 fps** é o alvo realista.
- **Alavancas, na ordem:** `PES_FPS60=0` (cenas de 30 fps desenhadas a 30), `-Os` + *section GC* no lift,
  cortar filtros/AA/escala, e só depois otimização de codegen.
- Perfilar com `RSX_PACE_LOG`, `PES_SPIKE_MS` e `AUDIO_GAPLOG`; separar convidado × motor × deko3d. O deko3d
  deve sumir do perfil: se aparecer, o problema é upload/estado redundante, não a API.
- Overclock documentado como requisito do modo 30 fps; sem OC o build avisa e fica nos menus/treino.

**Critério de aceite da Fase 3:**

- Boot até o título em ≤ 60 s a partir do cartão SD.
- Treino e amistoso a **≥ 25 fps no dock com overclock** (≥ 18 stock), com áudio e controle, 30 min sem
  travar, placar/relógio corretos, save e Option File gravando.
- **Zero `shader miss` numa partida inteira**; toda falta aparece no log com o hash.
- Documentar o que fica fora (60 fps, replays, 4K, filtros).

---

## 9. Riscos e planos B

| Risco | Prob. | Impacto | Mitigação |
|---|---|---|---|
| CPU do Switch insuficiente (< 20 fps a 1,02 GHz) | alta | mata a meta de 60 fps | overclock, 30 fps interno, otimização de codegen |
| Um shader do jogo não passa no `uam` (dialeto Mesa 19.0.8) | média | cena com visual errado | par embutido + log do hash; ajustar o gerador de GLSL; plano B com NAK (SPIR-V → SASS) |
| `uam` decai divisão inteira para float | média | diferença sutil de cor/índice | comparar com Vulkan nos programas que avisarem; emitir GLSL alternativo para eles |
| Shader novo aparece depois do lançamento (modo não coberto) | média | visual errado naquele modo | miss não derruba o desenho; pacote de shader é atualizável sem recompilar o jogo |
| Arena de convidado não cabe (sem `NORESERVE`) | alta | não inicia | §8.4: encolher o vão movendo as bases do runtime; medir com `mincore()` antes |
| Modo applet sem memória | certa | não inicia pelo hbmenu | exigir modo application (forwarder NSP) |
| Drives Vulkan Android com bugs (Adreno/Mali) | média | artefatos/crash | testar 3 famílias; `VkPipelineCache`; evitar extensões |
| `SIGSEGV` do convidado × debuggerd | média | crash sem log | encadear handlers; `PS3_FAULT_LOG` em logcat |
| Térmica Android (throttle em 10–20 min) | alta | fps cai com o tempo | `sustainedPerformanceMode`, reduzir escala/AA por temperatura |
| 441 MB de `.so`/NRO | certa | boot lento, instalação grande | `-Os` no lift, split por ABI, cache de página |
| `.img`/ISO > 4 GB no FAT32 | certa | não copia | exFAT, ou árvore extraída |
| Deriva do patch do toolkit | média | quebra macOS/Windows | mesma disciplina atual: patch re-exportado e verificado byte a byte |

**Planos B:**
1. **Vulkan/NVK no Switch (plano B gráfico):** `jhuz0/nvk-switch` entrega `libvulkan.a` estático com API 1.3
   na X1 e o backend Vulkan do toolkit roda nele; custa o Mesa inteiro e compila SPIR-V na A57 em runtime
   (segundos por shader no primeiro uso, cache em disco depois). Serve para provar o jogo no hardware antes
   do deko3d e como saída se o `uam` não fechar o corpus — não como destino.
2. **Switch via Switchroot (Android/Linux no Switch):** roda o build Android no próprio console. Não é
   homebrew nativo, mas valida o jogo no hardware Tegra X1 antes de escrever o backend deko3d. Checar se o
   Vulkan do Switchroot funciona no aparelho do dono.
3. **Otimização de codegen PPU (ajuda todos os alvos):** perfil de instruções, flags preguiçosas, blocos
   encadeados, menos *spills* de contexto. Um ganho de 1,5–2× no lift resolveria o Switch e daria folga no
   Android intermediário. É o investimento de maior retorno se a Fase 0 reprovar.
4. **Streaming** (jogar no celular via Moonlight/Sunshine do PC): não é porte, mas resolve o uso imediato.

---

## 10. Cronograma e esforço (uma pessoa)

| Fase | Duração | Depende de | Entrega |
|---|---|---|---|
| 0 — medição | 1–2 sem | — | `docs/MEDICOES_MOBILE.md` + decisão (inclui censo de shaders e pegada da arena) |
| 1 — toolkit portátil | 2–3 sem | 0 | build arm64 Android + Switch no CI |
| 2 — Android alfa | 6–9 sem | 1 | APK jogável em 2 aparelhos |
| 2b — Android polimento | 2–4 sem | 2 | 60 fps, térmica, saves, pacotes |
| 3 — Switch: base + backend deko3d | 5–7 sem | 1 | NRO abre janela, desenha menus e treino com shader de fallback |
| 3b — Switch: shaders offline + memória | 4–6 sem | 3 | corpus compilado no NRO, partida sem `shader miss`, arena cabendo |
| 3c — Switch: sistema e desempenho | 3–5 sem | 3b | 25–35 fps com OC, áudio, controle, save, dock/handheld |

**Android: ~2,5 a 4 meses. Switch: +3,5 a 5 meses.** Com duas pessoas, o censo/compilador de shaders (§8.3)
corre em paralelo com o backend (§8.2) e com a Fase 2 — é o único par realmente independente do cronograma.

---

## 11. Regras do projeto que valem para os dois alvos

- Nada de dados do jogo, firmware, chaves ou código traduzido no repositório, no APK ou no NRO.
- Chaves só do arquivo do usuário, lidas em tempo de execução; nunca empacotadas.
- Distribuição por sideload/GitHub Releases, não por lojas (conteúdo de terceiros + descriptografia).
- Switch exige CFW; documentar isso e não distribuir nada do SDK oficial.
- Compilar só por `tools/build.sh`/`rebuild.sh` no Mac; conferir `df -g .` antes (o disco está com ~6 GB
  livres — um build Android/Switch pede ~15–20 GB, então limpar cache antes da Fase 1).
- Nada de commit/push sem o dono pedir; `AGENTS.md` continua valendo.

---

## 12. Decisões pendentes (para o dono)

1. **Ordem:** Android primeiro (recomendado) ou Switch em paralelo? O deko3d não depende do Android, mas o
   backend Vulkan do Android é o que valida a camada portátil com menos risco.
2. **Aparelho de teste Android:** qual celular? Há um topo de linha e um intermediário?
3. **Switch:** há console com Atmosphère para testar? `sys-clk` (1,8 GHz) é aceitável? Pode instalar um
   *forwarder* NSP, já que o modo applet não serve?
4. **Censo de shaders:** alguém precisa jogar todos os modos (amistoso, Libertadores, Master League, treino,
   replays, Edit) com `RSX_ENGINE_SHADER_DUMP` ligado, umas poucas horas. É insumo obrigatório do §8.3 —
   o dono joga, ou eu rodo as caminhadas automáticas que já existem (`ml_season.py`, `match_driver.py`) e
   cobrimos só o que elas alcançam?
5. **Mods no Switch:** os pacotes de textura/uniformes/escudos 2026 devem ir para o NRO também (ocupam
   memória e tempo de prefetch), ou o build do Switch fica só com o jogo base?
6. **Dados:** ler o ISO direto (exFAT obrigatório) ou "instalar" uma vez (7,5 GB no cartão)?
7. **Distribuição:** build privado ou releases públicas como o desktop?
8. **Fase 0:** autoriza o build headless arm64 e a instalação num celular de teste (sem tocar no `rpcs3/`)?

---

## 13. Primeiro passo concreto (esta semana)

Nenhum deles precisa de console, de SDK instalado ou de compilar o jogo — só do Mac e do que já existe:

1. ~~`df -g .` e liberar ~20 GB~~ — feito (35 GB livres em 2026-12-15).
2. ~~**Pegada da arena**~~ — feito (`docs/ANDROID_PREPARO.md` §3: 305 MB comprometidos, span 3572 MB;
   `docs/MEDICOES_MOBILE.md` §1).
3. **Censo de shaders:** feito na amostra partida + replay (475 pipelines, 284 shaders únicos). Falta o
   censo completo de todos os modos para o pacote final.
4. ~~**Ensaio do `uam`**~~ — **feito e aprovado em 2026-12-15:** 284/284 compilam, 0 avisos, 1,18 MB de
   `.dksh` (`docs/MEDICOES_MOBILE.md` §3). O deko3d segue autorizado.
5. Próximo: fechar o censo completo dos modos; mover as bases do runtime e medir o vão da arena
   (§8.4); backend headless arm64 + NDK no celular (Fase 0.2) e a decisão de cronograma.
