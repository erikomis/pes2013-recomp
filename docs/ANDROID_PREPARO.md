# Android — o que já está adiantado

**Data:** 2026-12-11
**Estado:** nenhum build, instalação ou execução para Android — não há aparelho, SDK nem NDK
nesta máquina. O que este documento registra é leitura de código, uma medição feita no Mac e
uma sonda que fica no port para repetir a medição.

Complementa `PORTES_ANDROID_SWITCH.md` (o plano). Este é o recorte do **Android** e o que dá
para fazer sem o aparelho.

---

## 1. A conclusão que muda o plano

O plano trata a "camada portátil" (Fase 1) como 2–3 semanas de trabalho novo. Lendo o
toolkit, **boa parte dela já existe e já roda em CI**, porque o toolkit tem alvo Linux:

| Fato | Onde |
|---|---|
| A runtime compila e roda os testes em Linux x64, com gcc **e** clang | `.github/workflows/linux.yml` |
| O backend Vulkan compila e roda todas as cenas em Linux no lavapipe, sob a camada de validação | `.github/workflows/linux-vulkan.yml` |
| O shim que sustenta Win32 sobre POSIX já tem ramos `__linux__`, inclusive **contexto de registradores arm64** | `runtime/platform/win32_compat.c:34`, `:780`, `:813` |
| Página de host de 16 KB (exigência do Android 15+) já é tratada: `mprotect` alinha na página do host, o convidado fica em 4 KB | `runtime/memory/vm.h:111-152`, `vm_watch.c:41` |
| A arena do convidado é um `mmap` anônimo `NORESERVE` de 3,5 GiB, comitado sob demanda | `port/main.cpp:765` |
| O backend Vulkan carrega `libvulkan.so.1` e cai para `libvulkan.so` — o nome do Android | `libs/video/rsx_vulkan_backend.c:314` |
| As extensões de instância vêm de `SDL_Vulkan_GetInstanceExtensions`, que no Android devolve `VK_KHR_android_surface` | `rsx_vulkan_backend.c:1969` |
| A swapchain já é recriada em `OUT_OF_DATE`/`SUBOPTIMAL` e em `SIZE_CHANGED`/`RESTORED` | `rsx_vulkan_backend.c:2276`, `:5747` |
| A superfície é `SDL_Vulkan_CreateSurface`, sem código de plataforma | `rsx_vulkan_backend.c:1984` |
| Áudio e controle já passam por SDL (AAudio e GameController no Android) | `cellAudio.c:215`, `cellPad.c:936` |

Android não é uma plataforma nova para o runtime: é o **mesmo kernel, as mesmas syscalls e o
mesmo pthread**. O que muda é (a) bionic em vez de glibc, (b) empacotamento — uma `.so` dentro
de um APK, com `fork/exec` bloqueado, (c) o ciclo de vida da Activity em volta da superfície
Vulkan e (d) uma dependência de build que o plano não menciona (glslang, §3).

**Correção de uma linha que eu mesmo escrevi antes:** o switch de fiber AArch64 *não* é uma
saída para o Android. `host_fiber_aarch64.S` tem `#error` para quem não é Apple (`:6-7`), usa
símbolo Mach-O com sublinhado (`_ps3_host_ctx_switch`) e `.private_extern`, e o CMake recusa
qualquer coisa que não seja um build Apple arm64 (`CMakeLists.txt:39`). Do outro lado,
`libs/spurs/cellFiber.c` usa `getcontext`/`makecontext`/`swapcontext`, que o **bionic não
exporta** — conferido no `libc.map.txt` do bionic: 1735 símbolos, nenhum desses quatro. Ou
seja: **nenhum dos dois backends de fiber existia no Android** (§2, item 13). É o achado que
mais mudava o cronograma, e o plano não o tinha.

**Resolvido em 2026-12-11 na árvore de trabalho do toolkit** (não commitado): o
`host_fiber_aarch64.S` passou a emitir ELF além de Mach-O, o `CMakeLists.txt` liga o backend
`aarch64` por padrão no Android arm64-v8a, e `cellFiber.c` compila contra ele. O `.o` ELF sai com
`-target aarch64-linux-android` e tem **as mesmas instruções** do Mach-O (conferido com
`llvm-objdump`, byte a byte); no Mac, os 22 modos de `tests/host_fiber` passam. O que não dá para
provar sem aparelho é só o link final da `.so` do NDK e a execução.

---

## 2. O que falta para o Android, item por item

Tudo abaixo foi lido no código; nada foi compilado para Android. "Só no aparelho" marca o
que não dá para validar no Mac.

| # | Item | Onde | O que fazer | Testável no Mac? |
|---|---|---|---|---|
| 1 | **Entrada do app** | `port/main.cpp:805` (`int main`) | Android carrega a `.so` pela `SDLActivity` e chama **`SDL_main`**. Renomear/alias com `SDL_MAIN_HANDLED`, e definir por código os caminhos que hoje vêm do shell (`PS3_VFS_ROOT`, `PS3_GAMEDATA_ROOT`, `PS3_HDD1_ROOT`, `PS3_EDAT_CACHE`, `PS3RECOMP_SPIRV_CACHE`) para `filesDir`. O `argv[1]` (EBOOT.elf) passa a ser fixo. | compila no NDK; comportamento só no aparelho |
| 2 | **Build** | nenhum `ANDROID` em CMake algum | `cmake/toolchain-android.cmake` do NDK, `-DANDROID_ABI=arm64-v8a`, `-DANDROID_PLATFORM=24`, alvo **shared library** `libmain.so` com `SDL_main`, `-Wl,-z,max-page-size=16384` (Android 15+ exige página de 16 KB; a runtime já alinha `mprotect` na página do host, mas o linker precisa da flag), SDL2 do Gradle (não Homebrew). | precisa do NDK (~2,5 GB) |
| 3 | **glslang para arm64** | `libs/video/rsx_shader_spirv.cpp:36` inclui `<glslang/...>` e linka | O backend Vulkan compila HLSL→SPIR-V **em runtime**, com glslang linkado. No Android é preciso **cross-compilar glslang** (é C++, compila com o NDK, mas não é trivial). O plano não cita isso — é o item de build mais pesado. O cache em disco (`PS3RECOMP_SPIRV_CACHE`, `rsx_shader_spirv.cpp:146`) já existe e evita recompilar. | não |
| 4 | **Janela** | `rsx_vulkan_backend.c:1945` | Fora do Windows a janela só abre com `PS3RECOMP_VK_WINDOW=1`; padrão é headless. No Android tem de ser sempre ligada. | não |
| 5 | **Ciclo de vida** | `rsx_vulkan_backend.c:5735` (bomba de eventos) | Não trata `SDL_APP_WILLENTERBACKGROUND` / `DIDENTERFOREGROUND` / `TERMINATING`. No Android isso é obrigatório: a `ANativeWindow` morre, a `VkSurfaceKHR` fica inválida, e o jogo continua desenhando em segundo plano (bateria e térmica). Falta também pausar o frame clock e o mixer. | parcial: pause/resume não existe no desktop |
| 6 | **Toque** | nada em `libs/input` | Analógico esquerdo virtual, botões, START e direcional. Decisão de arquitetura: desenhar o overlay no passe de present (Vulkan) e ler `SDL_Finger`, ou um `View` Android por cima do `SurfaceView` que injeta eventos. Sem toque não se joga no celular. | não |
| 7 | **Log** | `runtime/ps3_log.h` (`stderr`, `isatty`) | Num app Android o stderr é descartado. Encaminhar para `__android_log_print` (tag própria) atrás de `#ifdef __ANDROID__`; `PS3_VERBOSE=0` já silencia o volume alto. | compila; ver no logcat |
| 8 | **Prioridade de thread** | `runtime/syscalls/sys_ppu_thread.c:641` | O boost faz `pthread_setschedparam` com política `SCHED_OTHER` e `sched_priority = sched_get_priority_max(SCHED_OTHER)` — que no Linux/Android vale **0**, ou seja, é um no-op ali (no macOS vale 47 e funciona). No Android, além disso, o app não consegue baixar nice abaixo do próprio cgroup; o áudio de tempo real vem do AAudio, não do app. Ou seja: o `PS3_PPU_BOOST_BELOW` precisa ser reimplementado (nice/`setpriority` no que couber) e o resto é medir com a fila elástica maior. | não |
| 9 | **Dados do jogo** | `tools/rebuild.sh`, `decrypt_self.py` | Instalar uma vez (`PS3_GAME` copiado para `filesDir`, ~7,5 GB) ou ler o ISO com `libudfread` (exFAT). O `EBOOT.BIN` 01.04 precisa ser decifrado no aparelho: `decrypt_self.py` é Python — portar o AES-CBC para C/C++ (testável no Mac contra o `EBOOT.elf` que já existe) ou exigir o `EBOOT.elf` já decifrado. | **sim**, a parte de C |
| 10 | **Saves / Option File** | `libs/system/cellSaveData.c` | Já escreve em `PS3_GAMEDATA_ROOT`; basta apontar para `filesDir`. Importar o Option File por SAF reaproveita `tools/install_savedata.py` (regra do PFD/CRC já validada). | lógica sim; SAF não |
| 11 | **Tamanho** | — | Lift em `-O1` = 441 MB de `.so`; com `-Os` + *section GC* dá para baixar. APK/AAB só por sideload (sem dados do jogo, sem chaves). Instalar/atualizar 400–500 MB é aceitável? É decisão do dono. | build sim |
| 12 | **Térmica / refresh** | — | `sustainedPerformanceMode`, reduzir `PS3_RES_SCALE`/SMAA com calor, e travar a orientação. | não |
| 13 | **Fiber do `cellFiber` (bloqueia o link)** | `libs/spurs/cellFiber.c:250,255,268` | Dois backends e **nenhum serve**: `ucontext` não existe no bionic (nem `getcontext`, nem `makecontext`, nem `swapcontext` — ausentes do `libc.map.txt`), e `host_fiber_aarch64.S` é Apple-only (`#error`, símbolo `_`, `.private_extern`, CMake exige build Apple). Caminho curto: versão ELF do `.S` de ~40 linhas (sem `_`, `.hidden` no lugar de `.private_extern`, tirar o `#error`) e liberar o `CMakeLists.txt:39` para `ANDROID arm64`. Alternativa: `setjmp`/`longjmp` + troca de pilha. | compila no NDK; provar no aparelho |

Nada nessa lista põe em risco o macOS ou o Windows: tudo é `#ifdef __ANDROID__`, arquivo novo
ou CMake novo, exceto os itens 1 e 7, que tocam `port/main.cpp` e `runtime/ps3_log.h`, e o 13,
que mexe em `cellFiber.c`/`CMakeLists.txt` do toolkit (os dois backends atuais continuam
iguais nos outros hosts).

---

## 3. Medição feita agora: quanto de memória o jogo realmente usa

O plano pede esta medição antes de qualquer backend (§5.1). Ela decide o RSS no Android e se
a arena cabe no Switch. Foi feita com uma sonda nova, `port/pes_vmprobe.cpp`, que abre uma
thread e amostra `mincore()` sobre os 3,5 GiB da arena — sem tocar em página nenhuma.

Ligar com `PES_VMPROBE=<segundos>`; `PES_VMPROBE_OUT=<arquivo>` também grava em disco (a
última linha sobrevive ao `kill`). Saída por amostra, com uma faixa por região do mapa:

```
[vmp] t=245s now=431.2MB ever=512.6MB low=0x00010000 high=0xDF3FC000
      span=3571.9MB main=388.1MB rsx=24.2MB inject=3.1MB spu=0.4MB
      heap=81.3MB audio=1.2MB sysvm=9.0MB stack=0.9MB other=0.1MB page=16384 scan=11ms
```

`now` é o residente agora, `ever` o que já esteve, `low`/`high` o endereço mais baixo e o mais
alto já tocados. `main` < 0x10000000, `rsx` < 0x20000000, `inject` é a janela do GCM em
0x20000000, `spu` as janelas em 0x30000000, `heap` o heap HLE (0x50000000, 128 MB), `audio`
0x58000000, `sysvm` 0x60000000, `stack` 0xD0000000 em diante.

### 3.1 Método e limite da medição

Duas fontes por execução:

- **A sonda (`mincore`)**: vê o que está residente agora (`now`) e o que já esteve (`ever`), e o
  endereço mais alto já tocado. ~30 ms por amostra, numa thread própria.
- **residente + swap por região da arena (`vmmap`)**, por `analysis/arena_committed.py`. É o
  número **autoritativo**: `mincore` não enxerga a página que o host já mandou para o swap, e
  este Mac tinha **16 GB de swap em uso por outras sessões**. Nas execuções abaixo o `ever` ficou
  48–99 MB abaixo do comprometido exatamente por isso (os 28 MB do EBOOT, por exemplo, são
  tocados no boot e voltam do swap antes de uma amostra pegá-los residentes).

O que **não** está nesses números: os buffers do backend gráfico (Metal aqui, Vulkan no Android),
o código das 12 partes liftadas (o binário tem 441 MB, mapeado por arquivo) e o cache de MSL/SPIR-V.
A memória total do processo é maior; o que se mede aqui é a **arena do convidado** — o que o §5.1
do plano pede e o que limita Switch e Android.

A arena é mapeada com `mmap(NULL, …)` (`port/main.cpp`, `alloc_guest_vm`): a base é escolhida pelo
kernel e o Darwin quebra os 3,5 GiB em vários blocos de 128 MB no `vmmap`, então não dá para achar
"a arena" pelo tamanho. A sonda imprime a base uma vez (`[vmp] arena host base=0x…`) e o
`arena_committed.py` a recebe como argumento; sem argumento ele cai em 0x7000000000 e pode mentir
zero. Validação em 2026-12-11 (smoke de 120 s, base 0x7000000000): a sonda imprimiu a base, o
script a encontrou (`seen=3584MB`, antes 0,0) e a soma bateu com uma leitura independente do mesmo
`vmmap` (195,8 MB vs 195,9 MB). A diferença para o `now` da sonda nesse smoke (77,6 MB) é o
subconto por swap descrito acima.

Execuções: headless, raízes `PS3_GAMEDATA_ROOT`/`PS3_HDD1_ROOT` próprias, PID próprio, sonda de
15 s, `analysis/mobile-probe-run.sh` (treino) e `analysis/mobile-match-run.sh` (amistoso).

### 3.2 Resultados

| Execução | Pico comprometido | `ever` (sonda) | `now` | `span` | `high` |
|---|---|---|---|---|---|
| Treino ("Deft Touch Dribble"), 645 s | **282,8 MB** | 184,0 MB | 16–135 MB | 3572,5 MB | 0xDF47C000 |
| Amistoso País de Gales x Venezuela, apito aos ~270 s, 420 s | **305,2 MB** | 256,8 MB | 42–95 MB | 3572,7 MB | 0xDF4BC000 |

Por região da arena (sonda, num estágio de seleção de times — logo, **piso** de cada faixa, não
o pico da partida):

| Região | Faixa | Tocado |
|---|---|---|
| Memória principal do convidado | 0x00000000–0x0FFFFFFF | 29,0 MB |
| Memória mapeada do RSX | 0x10000000–0x1FFFFFFF | 123,2 MB |
| Janela do GCM (`ppu_hle_inject_base`) | 0x20000000 | 0,0 MB |
| Janelas de LS das SPU | 0x30000000 | 0,0 MB |
| Heap HLE (janela de 128 MB) | 0x50000000 | **0,1 MB** |
| Áudio | 0x58000000 | 0,1 MB |
| `sys_vm` (janela de 256 MB) | 0x60000000 | 0,0 MB |
| Pilhas | 0xD0000000 | 0,8 MB |
| Resto (mapeado por `sys_mmapper` acima de 0x21000000) | — | 72,8 MB |

### 3.3 O que isso decide

1. **A arena é virtual, não comprometida.** 3,5 GiB mapeados, ~0,30 GB usados numa partida — 8,7%.
   Com VA de 39 bits no Android e 3,2 GB de RAM no Switch, o mapa cabe; o que pesa é o
   comprometido, e ele cabe até num telefone modesto.
2. **O `span` de 3572 MB não é memória, é distância de endereço.** A região de pilhas em
   0xD0000000 fica 3,4 GB acima da memória principal, e é isso que faz o convidado "espalhar" pelo
   espaço. Confirma o motivo de mover as bases (§8.4 do plano) e mostra que o custo de movê-las é
   só de endereço: lá em cima estão 0,8 MB.
3. **O heap HLE de 128 MB praticamente não é usado** (0,1 MB em todo o run): PES não aloca por ele.
   Quem dimensionar memória no Android pode ignorá-lo; o grosso está na memória principal
   (29 MB), na memória do RSX (123 MB) e nas regiões mapeadas acima de 0x21000000 (73 MB).
4. **O que pesa no aparelho não é a arena, é o binário**: 441 MB de código liftado mapeado, mais
   os buffers gráficos do Vulkan e o cache de SPIR-V. Isso é argumento para `-Os` com *section
   GC*, e para o APK ser por ABI (arm64-v8a só).

---

## 4. O que eu já fiz

- `port/pes_vmprobe.cpp` (novo, nas duas árvores: `pes13-recomp/port` e `pes13-up/port`) e a
  linha dele em `port/CMakeLists.txt`. Desligado por padrão; não altera nada quando
  `PES_VMPROBE` não está definido. Compila e linka no build atual (2 passos, 0 chunks). A última
  versão separa a arena por região (`heap`, `audio`, `sysvm`, `inject`, `spu`).
- Este documento.
- `analysis/arena_committed.py` (em `pes13-up`, derivado): soma residente + swap da arena com
  `vmmap`, porque `mincore` não vê o que o host trocou.
- `analysis/mobile-probe-run.sh` (treino), `analysis/mobile-match-run.sh` (amistoso) e
  `analysis/mobile-menu-probe.sh` (mapear o menu): passeios headless reprodutíveis, raízes e PID
  próprios, frames para conferir. O do amistoso usa o roteiro que se aprendeu aqui — START, START,
  CIRCLE na dica de Treinamento, MATCH e as telas de exibição.
- Auditoria de código que **muda** o que estava escrito no plano: ucontext não existe no bionic
  (item 13), `libvulkan.so` já é tentado, 16 KB já é tratado, e não há um único `__ANDROID__` na
  árvore.

---

## 5. Próximos passos que ainda não precisam do aparelho

Em ordem de retorno, com o custo honesto:

1. **Fiber do `cellFiber`** (item 13). Virou o bloqueio número um: sem ele a `.so` não linka no
   bionic. É a versão ELF do assembly de ~40 linhas (sem `_`, `.hidden`, sem o `#error`) mais a
   liberação do guarda no `CMakeLists.txt:39`. Compila e roda no Mac (o mesmo teste de fiber da
   árvore) antes de qualquer aparelho.
2. **Trazer o glslang para o NDK** (item 3). Sem ele o backend Vulkan não compila no Android.
   Dá para preparar o `ExternalProject`/submódulo agora e compilar assim que houver NDK.
3. **`decrypt_self.py` em C** (item 9). Teste de aceitação pronto: o resultado tem de ser
   byte a byte igual ao `game/EBOOT.elf` (SHA-256 `7cc8f4aa…`). Roda no Mac, sem NDK.
4. **Casca do app**: toolchain NDK + Gradle + `SDL_main` + caminhos em `filesDir` (itens 1, 2).
   Compila no Mac com o NDK; abre no aparelho quando ele chegar.
5. **Ciclo de vida e janela** (itens 4, 5): pequenos, mas só se provam no aparelho.
6. **Censo de shaders** (`RSX_ENGINE_SHADER_DUMP`): não é gate do Android (o SPIR-V é compilado
   no aparelho e cacheado), mas é insumo do Switch e mede o custo do primeiro boot. Dá para
   rodar as caminhadas automáticas no Mac, a qualquer momento.

O que **não** dá para adiantar: toque, térmica, prioridade de thread, ciclo de vida real,
desempenho em Adreno/Mali e o comportamento da `ANativeWindow`. São todos "só no aparelho".

---

## 6. O que eu preciso saber do dono

1. **Dados:** instalar uma vez (~7,5 GB no armazenamento do app) ou ler o ISO direto (exFAT)?
   Muda o item 9 e o tamanho da instalação.
2. **NDK:** posso baixar o NDK (~2,5 GB de download, ~4–6 GB em disco) para começar o build
   cruzado? Hoje há 8 GB livres; o build em si pede mais.
3. **Aparelho:** qual celular? É o número que falta para a meta de fps.
4. **Distribuição:** sideload/release privada (é o único caminho legal, sem dados do jogo no
   APK), certo?
