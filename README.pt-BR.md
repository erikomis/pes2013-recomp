# PES 2013 — recompilação estática para macOS, Windows e Android (experimental)

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

🌐 [English](README.md) · **Português (BR)**

Um porte nativo de **Pro Evolution Soccer 2013** (PS3, disco americano
`BLUS31029`, atualizado para 01.04) para **macOS/arm64** e **Windows x64**, feito
com recompilação estática: o código PowerPC e SPU do jogo é traduzido para C/C++ e
compilado num executável nativo, com gráficos em Metal no Mac e em Vulkan no
Windows. Não é um emulador. Uma build nativa experimental para **Android arm64**
(Vulkan) também roda; foi testada num único tablet
([Android](#android-experimental)).

**Ele abre, mostra os menus em português e joga partidas completas**, a 60 fps
estáveis no jogo (medido sem janela num Mac Apple Silicon, nos 1280×720 do jogo),
com o Data Pack 6 e um Option File carregados. Um amistoso já foi jogado até o fim
em janela.

| | |
| --- | --- |
| [<img src="docs/screenshots/01-gameplay-camera.jpg" width="420" alt="Câmera de jogo, os dois times em campo">](docs/screenshots/01-gameplay-camera.jpg)<br>Câmera de jogo | [<img src="docs/screenshots/02-replay.jpg" width="420" alt="Replay de perto">](docs/screenshots/02-replay.jpg)<br>Replay |
| [<img src="docs/screenshots/03-goal-kick-shadows.jpg" width="420" alt="Tiro de meta com as sombras dos jogadores">](docs/screenshots/03-goal-kick-shadows.jpg)<br>Tiro de meta, sombras no gramado | [<img src="docs/screenshots/04-match-card.jpg" width="420" alt="Cartão da partida antes do apito">](docs/screenshots/04-match-card.jpg)<br>Cartão da partida |

<sub>Quadros do próprio porte (a captura RSX de uma execução sem janela) num Mac
Apple Silicon, compilado a partir da cópia do jogador, nos 1280×720 do jogo.
PES 2013 © Konami Digital Entertainment; nomes e uniformes dos clubes vêm do
Option File do próprio jogador. Mostrados só para documentar o porte.</sub>

Feito sobre o [ps3recomp](https://github.com/sp00nznet/ps3recomp) e sobre as
correções do toolkit feitas para os portes de inFAMOUS, Resistance e Deadpool. Ver
[CREDITS.pt-BR.md](CREDITS.pt-BR.md).

> [!WARNING]
> **Alfa.** Roda no macOS em Apple Silicon e, experimental, no Windows x64
> ([guia do Windows](docs/WINDOWS.pt-BR.md)) e no Android arm64, testado num único
> tablet ([Android](#android-experimental)). Master League e Rumo ao Estrelato já
> foram testados sem janela no Mac; uma temporada inteira, os modos online e sessões
> longas ainda não. O que falta está em [ROADMAP.pt-BR.md](ROADMAP.pt-BR.md).

> **Este repositório não contém dados do jogo, firmware, chaves da Sony nem nada
> traduzido deles.** Cada um gera tudo isso localmente a partir da própria cópia
> legítima. Projeto de fã, sem afiliação com a Konami ou a Sony Interactive
> Entertainment.

## Metadados do projeto

Os metadados do projeto para catálogos e ferramentas ficam em [`.recomp.json`](.recomp.json),
conforme a [especificação do recomp.board](https://recomp.fyi/spec). Mantenha o arquivo
atualizado quando mudar o estado do projeto, a versão do jogo suportada ou as plataformas de destino.

## Estado

| | |
| --- | --- |
| Boot, logos, tela de título, configuração inicial, menus em português | ✅ |
| Atualização 01.04, Data Pack 6, Option File (1106 saves: uniformes, escudos, rostos) | ✅ |
| Seleção de times, escalações, hino, pontapé inicial | ✅ |
| Amistoso completo, em janela | ✅ jogado até o fim pelo Erik |
| Jogadores na câmera de jogo (uniformes, goleiros, árbitro) | ✅ desde 2026-11-04 |
| Partida a 60 fps | ✅ 60,0 fps, p95 17,6 ms, ~133% de CPU (sem janela, máquina livre, 2026-11-05) |
| Replays | ✅ 30 fps, que parece ser o ritmo do próprio jogo (a thread de vídeo fica metade do tempo parada) |
| Som (48 kHz, mixer do jogo) | ✅; 🧪 um quadro de 0,1-0,2 s no início do replay ainda perde alguns blocos de áudio |
| Modos de janela (janela, sem borda, tela cheia), tamanho, monitor, vsync, MetalFX | 🧪 na build desde 2026-11-05, ainda não vistos em janela |
| Filtros de imagem (vibração, contraste, vinheta, granulação, LUT de cor) e pacotes de texturas | 🧪 na build desde 2026-11-05: testes de unidade e execuções sem janela (um pacote de teste trocou texturas da tela de título) |
| Resolução interna 1080p / 1440p / 4K (`PS3_RES_SCALE`) | 🧪 cerca de 59 fps em jogo em 1x, 1,5x e 2x (sem janela, 13/11/2026). Acima do tamanho da janela a imagem é reduzida com filtro Lanczos (supersampling; `PS3_DOWNSCALE=0` desliga), visto em janela em 13/11/2026. Ultrawide: ⏳ precisa de um patch de projeção |
| O app (launcher): jogar, gráficos, controles, perfis de Option File, saves | 🧪 compilado; ainda não testado abrindo o jogo |
| Perfil temporada 2026: Séries A e B com 20 clubes cada, clubes da Libertadores e da Sul-Americana, nomes, elencos, uniformes, escudos | 🧪 visto sem janela nos menus e seletores; ainda sem uma partida com ele |
| Posições e habilidades de 2026 | ✅ gravadas em todo jogador renomeado; 🧪 977 das cartas do eFootball 2026, os outros por um modelo de posição por enquanto |
| Gramado HD (4096x2048) | 🧪 os dois gramados vistos nas partidas, num pacote de texturas (`gramado-hd`) |
| Rostos reais de 2026 | ✅ 97 jogadores de 17 clubes num pacote de texturas, todos no Editar, 93 na partida |
| Fechar a janela encerra o jogo | ✅ desde 2026-11-06 (antes continuava rodando sem janela) |
| Master League, Rumo ao Estrelato, salvar uma carreira | ✅ criar, salvar, carregar e jogar partidas até o fim (macOS, sem janela, 15/11/2026); 🧪 uma temporada inteira ainda não |
| Online, troféus | ❓ só offline, não testado |
| Windows x64 (Vulkan) | 🧪 menus, treino e partidas a 60 fps, resolução interna até 4K, SMAA e nitidez CAS (27/11/2026). Pacotes de texturas e rostos em HD (28/11/2026); ainda sem o launcher. [Guia para compilar e rodar no Windows](docs/WINDOWS.pt-BR.md) |
| Android arm64 (Vulkan) | 🧪 abre, chega aos menus e joga partidas, num único aparelho: Lenovo Idea Tab Pro Gen 2 (12/12/2026). Perto da velocidade cheia nas partidas (esperas pela GPU por quadro caíram de umas 7 para 1-1,6; alguns quadros ainda lentos), som com buracos curtos nos momentos pesados; trabalho em andamento. 720p com SMAA e filtro anisotrópico 8x, pacotes de texturas, controles na tela no estilo dos jogos de futebol de celular. Um crash no compilador de shaders da Adreno foi corrigido e está sendo confirmado. Sem APK pronto: a release traz o código para compilar um. [Android](#android-experimental) |
| Linux | ⏳ ainda sem plano |

Detalhes e próximos passos em [ROADMAP.pt-BR.md](ROADMAP.pt-BR.md). A lista de
trabalho do dia a dia está em [docs/O_QUE_FALTA.md](docs/O_QUE_FALTA.md).

## O que você precisa

- Um Mac Apple Silicon (desenvolvido em 24 GB; a compilação precisa de uns 25 GB livres),
  ou um PC com Windows 10/11 x64 e GPU com Vulkan ([guia do Windows](docs/WINDOWS.pt-BR.md)).
  Android (experimental): o Android NDK r27 para compilar e o aparelho; o controle
  é opcional ([Android](#android-experimental)).
- Sua própria cópia do PES 2013: a imagem do disco americano (`BLUS31029`), o PKG
  da atualização 01.04 e, se quiser, o Data Pack 6 e um Option File em formato de
  save de PS3.
- Xcode Command Line Tools, CMake, Ninja, SDL2 (Homebrew), Python 3.12.

## Como compilar

```sh
tools/setup_toolkit.sh                 # o toolkit em ../ps3recomp-pes-up
ln -s <pasta com a .iso> game_iso      # sua imagem do disco, montada só para leitura
# coloque EBOOT.BIN, PARAM.SFO, ICON0.PNG e PS3LOGO.DAT do PKG 01.04 em game/
tools/rebuild.sh                       # decifra, analisa, converte PPU/SPU/jobs e compila
```

No Windows são os scripts de `tools\windows\` (`install_deps.ps1`,
`setup_toolkit.ps1`, `rebuild.ps1`, `run.ps1`); passo a passo em
[docs/WINDOWS.pt-BR.md](docs/WINDOWS.pt-BR.md).

### Android (experimental)

Uma build nativa para Android arm64, com gráficos em Vulkan. Ela abre, chega aos
menus e joga partidas, mas foi testada em **um único aparelho**: um Lenovo Idea
Tab Pro Gen 2 (TB390FU; Snapdragon SM8735P, GPU Adreno 825, 12 GB de RAM,
Android 16). Outros celulares e tablets não foram testados, nem outras GPUs
(Mali, Adreno mais antigas).

- **Taxa de quadros:** perto da velocidade cheia, mas ainda não nela.
  `PES_FPS=30` pede todas as cenas a 30 fps com dois passos de jogo por quadro
  (como o jogo faz nos replays), e a partida mantém a velocidade quando os 30 se
  sustentam. Numa partida em 12/12/2026 a maioria dos quadros ficou dentro, mas
  2-14 quadros a cada 10 s ainda passaram de 40 ms (mais enquanto a partida
  carrega faces e uniformes); nesses quadros o tempo é trabalho do próprio jogo,
  não mais espera pela GPU. Medido no tablet nesse dia:
  - Os pipelines do Vulkan ficam salvos em disco entre sessões: a compilação de
    shaders numa segunda execução caiu de 8,3 s para 0,2 s.
  - As esperas pela GPU por quadro caíram de umas 7 para 1-1,6: os framebuffers
    são destruídos quando a GPU termina de usá-los, em vez de depois de uma
    espera; o alvo de profundidade auxiliar cresce uma vez até o maior tamanho;
    e as cópias de cor entram no lote de desenhos aberto.
  - A janela fica limitada a 1920x1200: apresentar um quadro caiu de 11 ms para
    2-7 ms.
  - Desenhos seguidos no mesmo alvo dividem uma passada de render, o que uma GPU
    de celular (por blocos) precisa.
  - Novo, em medição: os clears vão para dentro da passada seguinte em vez de
    serem comandos separados, e a GPU limpa os blocos na própria memória.
- **Constantes dos vertex programs (0.1.14):** só as linhas que cada vertex
  program lê vão para a GPU, em vez do bloco inteiro de 8 KB três vezes por
  desenho. No tablet (4 execuções alternadas do modo demonstração, 18/12/2026):
  os quadros fora do ritmo de 30 fps caíram de 18-23% para 10-12%, e os quadros
  acima de 37 ms na partida de demonstração de 268-617 para 72-118.
  `PS3RECOMP_VK_VPC_FULL=1` no `env.txt` desliga.
- **Som:** a saída do aparelho nunca fica sem áudio; o que sobra são buracos
  curtos na mixagem do próprio jogo nos momentos pesados.
  - As threads de som do jogo (o mixer, as threads de som da CRI e o
    renderizador de som da CRI na SPU) agora ganham prioridade maior no Android
    (lá isso não fazia nada; confirmado no aparelho).
  - O renderizador de som da CRI usa uns 77% de um núcleo numa partida, uns
    4 ms a cada bloco de áudio de 5,3 ms, e pegava cada bloco checando a cada
    1 ms. Agora ele é acordado na hora em que o bloco é pedido. Novo, em medição.
- **Imagem:** resolução interna 720p, SMAA e filtro anisotrópico 8x por padrão.
  Os pacotes de texturas (faces, bola, gramado, uniformes, escudos) também
  carregam no Android.
- **Corrigido, em confirmação:** a imagem não voltava depois que o app ia para
  segundo plano (o Android destrói a superfície da janela); agora ela é
  recriada.
- **Corrigido, em confirmação:** o compilador de shaders da Adreno travava em
  alguns efeitos (visto nos replays). O SPIR-V agora passa antes pela
  legalização e otimização do SPIRV-Tools, que remove os vetores de
  registradores que causavam o crash.
- **Controles na tela (em teste), no estilo dos jogos de futebol de celular
  (0.1.14):**
  - analógico de movimento flutuante: velocidade máxima com 70% do curso;
    empurrado até a borda ele corre sozinho (segura o R1), e o polegar direito
    fica livre para passe e chute;
  - os quatro botões em losango, cada um com a ação de ataque e de defesa
    escrita dentro (✕ Passe / Pressão, ○ Cruzar / Carrinho, ...);
  - deslizar para cima a partir do ✕, △ ou □ é o mesmo botão com L1: tabela,
    enfiada por cima, cavadinha;
  - L1 (trocar jogador) acima do R2 à direita, R1, R2, L2, direcional redondo
    de 8 direções, START/SELECT e um painel "Dribles" que funciona como o
    analógico direito (um deslize rápido é um toque);
  - um toque que cai um pouco fora de um botão aperta o mais próximo, e um toque
    muito rápido é segurado o bastante para o jogo ver.
  
  O olho no topo esconde os controles; segurar o olho abre o editor de layout
  (mover, tamanho, opacidade, corrida automática e deslizes ligados ou não).
  Eles só aparecem sem controle físico conectado.
- **Não há APK pronto nas releases:** um APK contém código compilado do jogo, e
  por isso não pode ser distribuído. Desde a 0.1.14 a release traz um zip com o
  código para Android. O APK é compilado a partir dele com os scripts de
  `tools/android/` (`build.sh`, `package_apk.sh`, `push_data.sh`), que precisam
  do Android NDK r27. Como no macOS e no Windows, você usa os arquivos da sua
  própria cópia do jogo.

- As chaves de decifração ficam fora do repositório, em
  `~/Library/Application Support/pes13-recomp/keys/`. O `tools/env.sh` diz o que vai lá.
- **Compile só com `tools/build.sh` ou `tools/rebuild.sh`.** Eles rodam uma
  compilação por vez e param com pouca memória ou disco; compilações paralelas sem
  controle do código convertido já travaram um Mac de 24 GB.
- Option File: `tools/install_savedata.py SAVEDATA rpcs3/dev_hdd0/home/00000001/savedata --keys <arquivo>`
  decifra o único arquivo protegido (`BLUS31029EEDIT/DATA.BIN`). O formato do
  arquivo de chaves está no início do script.

## Como jogar

```sh
tools/run.sh > cache/boot-meu.log 2>&1
```

O `run.sh` monta a imagem do disco só para leitura, monta a árvore de arquivos do
jogo em `rpcs3/` e abre o jogo. Passe ajustes como `VAR=valor` depois dele.

| Ajuste | O que faz |
| --- | --- |
| `PS3_LANG=PT` | Idioma do console (padrão `PT`; `pt-br` ou `17` para Brasil). A configuração inicial ainda pergunta o idioma do jogo |
| `PS3_ANISO=16` | Filtro anisotrópico (padrão 16; `0` = o do jogo) |
| `PS3_AA=fxaa` ou `smaa`, `PS3_SHARPEN=0..1`, `PS3_DISPLAY_GAMMA` | Antisserrilhado, nitidez, gama na apresentação |
| `AUDIO_ELASTIC=1` | Fila de áudio de 43 ms que espera um bloco atrasado (padrão; `0` = 21 ms) |
| `PS3_AUDIO_VOLUME=0..100`, `PS3_AUDIO_MUTE=1`, `PS3_AUDIO_DEVICE=<parte do nome>` | Volume, mudo e saída de som do Mac |
| `PS3_WINDOW_MODE=windowed\|borderless\|fullscreen`, `PS3_WINDOW_SIZE=LxA`, `PS3_DISPLAY=<n ou nome>`, `PS3_VSYNC=0` | A janela (Cmd+F alterna a tela cheia) |
| `PS3_UPSCALE=metalfx` | Upscaling espacial MetalFX até o tamanho em pixels da janela |
| `PS3_VIBRANCE`, `PS3_CONTRAST`, `PS3_VIGNETTE`, `PS3_GRAIN`, `PS3_LUT=<png>`, `PS3_LUT_STRENGTH`, `PS3_LUT_PRESET=warm\|cool\|film\|vivid` | Filtros de imagem (todos desligados por padrão) |
| `PS3_MODS_DIR=<pasta>`, `PS3_MODS=<pacote,pacote>`, `PS3_MODS_DUMP=<pasta>` | Pacotes de texturas (`<chave de 16 hex>.png`, o primeiro pacote vence) e a exportação das texturas para começar um |
| `PS3RECOMP_METAL_FPS=1` | Contador de fps |
| `RSX_PACE_LOG=5`, `AUDIO_RATE=1` | A cada 5 s: fps, tempos de quadro e buracos no áudio (o que mandar junto com um relato) |
| `PS3_VERBOSE=1` | O log completo do runtime (muito grande) |

Teclado: Enter é START, Espaço é CROSS. DualSense, DualShock 4 ou controle de Xbox
funcionam pelo SDL.

O DualSense também reage à partida (`port/pes_events.cpp` lê o placar e o relógio do jogo): no
gol a barra de luz pisca, o controle vibra em três pulsos e, pelo USB, o gol sai no alto-falante
dele; no intervalo e no fim do jogo, uma vibração longa. Feche a Steam antes: o Steam Input toma
a luz e o alto-falante. `PES_EVENTS=0` desliga, `PS3_PAD_SPEAKER=0` deixa o alto-falante mudo,
`PS3_PAD_LIGHT=#rrggbb` escolhe a cor da luz (`off` apaga).

## Perfil temporada 2026

Um perfil de teste (uma cópia; os saves do dono não são tocados), montado com os
scripts `tools/*_2026.py` a partir de fontes públicas (súmulas da CBF, elencos
da ESPN, escudos da Wikipédia/Wikimedia, pacotes de uniformes e faces da
comunidade):

- Séries A e B de 2026 com 20 clubes cada (o Option File original tem 18 vagas
  na Série B; `port/pes_leagues.cpp` lê o layout de 20).
- Nomes dos clubes em todos os idiomas do jogo; elencos de 2026 (nomes, nomes na
  camisa, números) dos 40 clubes brasileiros e de 49 clubes da Libertadores e da
  Sul-Americana; a lista da Libertadores e a liga sul-americana trocadas.
- Uniformes 1 e 2 de 2026 dos 40 clubes e escudos dos clubes que faltavam ou
  estavam na vaga de outro, como pacotes de texturas.
- Nenhum jogador usa mais o rosto de outro: 14 voltaram a ter o próprio rosto,
  os outros um rosto fictício; outros 63 usam o rosto real de 2026, de pacotes de
  faces do PES 2013 de PC, como pacote de texturas (`faces-2026`).
- Posições, habilidades, pé, altura, idade e nacionalidade gravadas em todo jogador
  renomeado, calibradas para a escala do PES 2013: das cartas de 2026 do eFootball
  (pesdb.net) onde já coletadas, um modelo por posição no resto.
- Os 20 estádios do criador de estádios têm nomes de 2026 (só os nomes).

Texturas em HD: a imagem de um pacote pode ser maior que a textura que ela
substitui (o pacote de escudos é 256x256 sobre 128x128). Então uniformes,
escudos, rostos e gramado podem entrar em resolução maior, vinda das fontes. Os
rostos dos pacotes do PES 2013 de PC (mesmo layout, 1024 ou 2048) entram em 512x1024
ou 1024x2048, de duas a quatro vezes os 256x512 do PS3.

## O app

O [`launcher/`](launcher/README.md) é um app de desktop (Tauri) que roda o
`tools/run.sh` com os seus ajustes: Início, Gráficos, Controles (com as ações de
futebol), Jogo, **Option File** (perfis de save: a árvore padrão `rpcs3/`, cópias,
perfis instalados de uma pasta de saves do PS3 ou de um .zip) e Avançado
(recompilar, log do jogo, modo de depuração). Um controle cuja função a build ainda
não tem avisa isso, em vez de não fazer nada.

```sh
cd launcher && npm install && npm run tauri build
```

## Correções feitas aqui

A maior parte do trabalho está no toolkit, compartilhado com os outros portes.
Principais:

- **Jogadores invisíveis na câmera de jogo:** os uniformes dos jogadores distantes
  são reduzidos para alvos pequenos na memória principal; os pixels ficavam na GPU,
  e a tabela de superfícies do motor (64) enchia antes do apito e descartava
  desenhos em silêncio. Agora esses alvos voltam para a memória e a tabela tem 512.
- **Pele neon e rostos pretos:** os envios em linha do NV308A paravam em 256 de
  1792 palavras, cortando todo fragment program depois de 1 KB.
- **Uniforme em faixas:** texturas lineares com mipmaps perdiam o pitch abaixo do nível 0.
- **Pose T:** o `JOBLIST` do SPURS não estava implementado, então a animação nunca rodava.
- **Fechamento depois da tela de título:** um callback de vblank entregue dentro de
  outro callback do jogo recomeçava no topo da mesma pilha.
- **Travamento aleatório na partida:** a saída de emergência da FIFO reciclava o
  anel do jogo com uma leitura feita no meio de uma atualização; agora exige 250 ms
  sem progresso.
- **Desempenho (2026-11-05):** a profundidade das sombras é convertida na GPU, em vez
  de duas esperas completas pela GPU por quadro; as constantes de vértice vão só com
  as linhas que o programa lê; memo por programa; pool de buffers; estado enviado só
  quando muda; QoS das threads para o jogo ficar nos núcleos de desempenho. De uns
  18 fps antes desse trabalho para 60.

## Organização

| Pasta | O que é |
| ------ | ---------- |
| `port/` | O projeto CMake: `main.cpp` (relógio de quadros, vblank, QoS), `stubs.cpp`, `config.toml` |
| `tools/` | Compilar, rodar, converter, instalar saves, ferramentas de Option File e elencos |
| [`launcher/`](launcher/README.md) | O app de desktop |
| `docs/` | Inventário, compatibilidade, lista de trabalho, dados Brasil 2026, capturas |
| `patches/` | As mudanças no toolkit de que este porte precisa, aplicadas pelo `tools/setup_toolkit.sh` |

## Licença

Código deste repositório: MIT ([LICENSE](LICENSE)). O toolkit é MIT pelos seus
autores. Pro Evolution Soccer 2013 © Konami Digital Entertainment; este projeto não
tem afiliação com a Konami nem com a Sony.
