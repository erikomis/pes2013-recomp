# Roadmap

🌐 [English](ROADMAP.md) · **Português (BR)**

Estado do porte nativo do PES 2013 (`BLUS31029`, atualização 01.04) para
macOS/arm64 e o que vem depois. `[x]` = feito e verificado; `[ ]` = a fazer. A
lista de trabalho do dia a dia está em [docs/O_QUE_FALTA.md](docs/O_QUE_FALTA.md).

## Resumo (19/12/2026, launcher 0.1.14)

- **Roda:** boot, logos, título, configuração inicial, menus em português,
  seleção de times, escalações, hino e amistosos completos com o Data Pack 6 e um
  Option File. Um amistoso já foi jogado até o fim em janela.
- **Velocidade:** desde a 0.1.7 o toolkit é o ps3recomp `e85647a3` com o patch
  deste port, e as cenas que o jogo desenha a 30 fps (replays, cenas curtas) são
  desenhadas a 60 (`PES_FPS60`, 0 desliga). Partida sem janela, Mac livre: 57-60
  fps com 128-143% de um núcleo, uns 24% menos CPU que a 0.1.6 no mesmo trajeto.
  Memória estável em 22 minutos de partida.
- **Imagem:** `PS3_RES_SCALE=auto` (a opção "Automática" do launcher) escolhe o
  maior passo de 0,25 que cabe na tela em que o jogo aparece, então um monitor
  1440p fica com 2 (1:1) em vez de um 2,5 borrado; nitidez padrão 0,6. Desde a
  0.1.8 o desfoque atrás dos closes e o gramado não têm mais listras acima da
  escala 1.
- **Correções da 0.1.8:** travamento ao carregar a partida (a reciclagem do anel
  FIFO perdia uma volta de comandos, flips incluídos); engasgos quando as
  texturas HD dos packs aparecem pela primeira vez (agora decodificadas antes,
  numa thread de fundo, uns 870 MB de RAM com todos os packs); chiado na caixa
  de som (a fila de áudio e a espera pelo bloco atrasado se perderam na mudança
  para o e85647a: 32 falhas numa partida sem janela antes, 1 depois).
- **Correção da 0.1.12:** travamento na seleção de times ao trocar de clube
  rápido (issue #7). A tabela de semáforos do runtime tinha só 256 vagas; com a
  rolagem rápida o jogo passava disso, a criação falhava em silêncio e um pedido
  de arquivo ficava com um "semáforo" que era lixo de memória. Agora são 8192,
  como os mutex.
- **Correção da 0.1.13:** depois de umas 1000 trocas de clube na seleção
  de times, o jogador 3D do time da casa sumia de vez. O PES cria uma thread
  curta "saveDataLoad" para cada uniforme e escudo que carrega, e o runtime nunca
  devolvia a pilha de uma thread que terminou: depois de 3045 delas a região de
  pilhas (240 MB) acabava e as novas threads falhavam em silêncio. Agora as
  pilhas são reaproveitadas (20 minutos de rolagem rápida, 8147 threads: o
  modelo continua carregando).
- **0.1.14 (Android):** o backend Vulkan copia só as linhas de constantes que
  cada vertex program lê (quadros fora do ritmo de 30 fps no tablet: 18-23% ->
  10-12%), e os controles na tela seguem o estilo dos jogos de futebol de celular
  (corrida automática, ações de ataque/defesa escritas, deslizar para cima para a
  versão com L1 do passe ou chute). A release agora traz um zip com o código para
  Android.
- **Ainda não testado no toolkit novo:** uma partida longa inteira, a Master
  League, controle físico.
- **Próximo:** o pico de áudio no início do replay; um teste de modo carreira no
  toolkit novo.
- **Windows x64 (experimental, Vulkan):** menus, treino e partidas a 60 fps, resolução
  interna até 4K, SMAA e CAS (27/11/2026). [Guia do Windows](docs/WINDOWS.pt-BR.md)
- **Android arm64 (experimental, Vulkan):** abre, chega aos menus e joga partidas,
  testado num único aparelho (Lenovo Idea Tab Pro Gen 2, Adreno 825, 12/12/2026).
  Perto da velocidade cheia nas partidas: pipelines salvos em disco (compilação de
  shaders 8,3 s -> 0,2 s numa segunda execução), esperas pela GPU por quadro de umas
  7 para 1-1,6, alguns quadros ainda acima de 40 ms; buracos curtos na mixagem de
  som do próprio jogo nos momentos pesados; 720p com SMAA e filtro
  anisotrópico 8x; pacotes de texturas; o crash do compilador de shaders da Adreno
  foi corrigido e está em confirmação; controles na tela no estilo futebol, em teste. [Android](README.pt-BR.md#android-experimental)
- **Ainda não:** Linux, online.

---

## O que falta para ficar 100% jogável

### Bloqueios

- [ ] O pico de um quadro (112-207 ms) quando começa um replay ou troca a cena,
  que é onde estão os buracos de áudio que sobraram. Não é compilação de shader
  (3 shaders novos numa partida inteira). Perfilado em 2026-11-06 (`PES_SPIKE_MS`,
  `PS3_FTRACE`): nas janelas em que o áudio atrasa, o pico é o próprio jogo ocupado
  (130-535 ms sem pedir quadro) e o mixer de áudio dele sem CPU; não é textura, shader nem
  pipeline. Duas saídas prontas, desligadas até uma medição com a máquina livre:
  `PS3_PPU_BOOST_BELOW=700` (prioridade maior para as threads de áudio do jogo) e
  `AUDIO_ELASTIC=12` (64 ms de fila em vez de 43). O A/B feito com outros jogos abertos não
  serviu para decidir.
- [x] Estalos e chiado no começo das partidas (14/11/2026): os threads de áudio do jogo
  (`_cellsurMixerMain` e os da CRI) perdiam a CPU para os de carregamento, e o mixer esperava o
  bloco atrasado até esvaziar a fila do Mac sem mandar ao jogo o aviso de que ele precisa para
  escrevê-lo. Agora `PS3_PPU_BOOST_BELOW=450` vem ligado no `tools/run.sh` e a espera para na
  metade da fila. Início de partida sem janela, Mac ocupado: 49 e 22 buracos na mixagem antes,
  1 e 0 depois. Falta ouvir em janela.
- [x] Estalos na narração e na torcida durante a partida (08/11/2026): o mixer mandava blocos
  em rajadas conforme o CoreAudio liberava espaço, e com a partida pesando o jogo os escrevia
  fora de ordem. Agora cada bloco sai pelo relógio, a cada 5,33 ms. Gravação da mesma partida:
  centenas de saltos nas emendas a cada 10 s antes, 4 em 6 minutos depois.
- [ ] Confirmar em janela, com a build final e a máquina livre: 60 fps na partida
  e som limpo. Corrigido em 11/11/2026, não testado em janela: com a janela coberta, minimizada ou
  em outro Space, o macOS segurava cada quadro por até 1 s (`present` de 525-1055 ms no log de
  08/11) e o som falhava junto; agora o quadro é desenhado e só a apresentação é pulada
  (`PS3_PRESENT_WHEN_HIDDEN=1` volta ao antigo). Sobra o pico do próprio jogo (589 ms numa troca
  de cena), que a folga de 43 ms do áudio não cobre. Outros processos pesados no Mac derrubam para 15-20 fps.
- [x] Uma execução de teste sem janela terminou por volta de 490 s sem relatório
  de crash e sem código de saída gravado; a seguinte passou de 590 s. Os scripts
  de teste agora gravam o código de saída. Em 2026-11-06, 9 partidas sem janela (uma de
  15 min, as outras de 7-10 min) terminaram sem queda; só pelo encerramento pedido.

### Modos de jogo

- [x] Master League na América Latina com o perfil 2026: criar, salvar, carregar (13/11/2026,
  sem janela). Fechava o jogo porque a Libertadores 2026 passava do limite de 8000 jogadores do
  save da ML; as seleções agora usam jogadores de clube (`tools/fix_national_squads_2026.py`).
- [x] Rumo ao Estrelato: criar, salvar, carregar (15/11/2026, sem janela).
- [x] Master League: partidas até o fim e volta ao menu sem travar (15/11/2026: um semáforo já
  destruído fazia o jogo esperar o semáforo de outro thread; 3 de 3 depois da correção).
- [ ] Master League: jogar uma temporada inteira.
- [ ] Salvar e carregar um Option File editado dentro do jogo. Feito em 13/11/2026, sem janela:
  Editar > Salvar grava o EDIT inteiro (7,9 MB), idêntico byte a byte ao que as ferramentas
  geram, e o jogo o lê de volta a cada abertura. Falta salvar depois de uma edição feita no jogo.
- [x] Modos online falham sem travar, sem internet (sem janela, 11/11/2026): Comunidade Online >
  Minhas comunidades volta ao menu sem mensagem e sem travar. O diálogo de rede responde
  "conectado" e o jogo depois vê a PSN offline; responder "sem conexão" deixaria o jogo mostrar a
  mensagem dele.
- [x] Troféus: o contexto de troféus é criado e registrado, e os dados salvos carregam, sem erro.
  Desbloquear um troféu não foi testado.

### Janela

- [x] Saída limpa: fechar a janela, Cmd-Q ou SIGTERM encerram o processo (depois de um save em andamento); antes ele continuava rodando sem janela (2026-11-06, SIGTERM testado sem janela; o botão de fechar ainda não visto).

### Controles

- [x] Teclado (Enter = START, Espaço = CROSS) e DualSense pelo SDL.
- [x] DualSense na partida (14/11/2026): gol (luz, três pulsos, som no alto-falante pelo USB) e
  apito do intervalo e do fim, lidos do placar e do relógio do jogo. Visto sem janela: dois gols
  e o intervalo detectados na hora certa. Falta: a luz na cor do time do jogador.
- [ ] Mapear todo o esquema de controle do PES no launcher e testar em janela.
- [ ] Teclado virtual: com janela, quando o jogo pede um texto (o nome do perfil, de um jogador),
  abre uma caixa do macOS com o texto inicial preenchido, e o que for digitado volta ao jogo, com
  acentos (13/11/2026). Sem janela, ou com `PS3_OSK_TEXT`, a resposta é automática, como antes
  (visto no assistente de primeira vez). Falta ver a caixa em janela.

### Vídeo

- [ ] Vídeos `.sfd`: a abertura (`pes12ci.sfd`, a animação com a logo do PES) e o fundo do
  menu (`pes_topBG_*`) decodificam: quadros gravados a cada 2 s mudam (13/11/2026). Faltam as
  aberturas das competições (`pes13cl_*`, `pes13el_*`, `pes13lb_*`), que tocam ao entrar nelas.

---

## Depois de jogável (melhorias)

### Gráficos e resolução

- [x] Resolução interna 1080p / 1440p / 4K (`PS3_RES_SCALE`): cerca de 59 fps em jogo em 1x, 1,5x e 2x (sem janela)
- [x] Supersampling: imagem interna maior que a janela reduzida para ela com filtro Lanczos
  (`PS3_DOWNSCALE`, ligado por padrão; 2560x1440 para 1920x1080 visto em janela)
- [x] Gramado HD: os dois gramados vistos nas partidas em 4096x2048 com grão de grama (`gramado-hd`, visto em 2560x1440).
- [x] Rostos HD: rostos de 2026 em 512x1024 ou 1024x2048 (`faces-2026`, 63 jogadores).
- [ ] HD dos gramados dos outros estádios, da bola, da torcida e das placas.
- [x] Modos de janela, tamanho, monitor, vsync (2026-11-05, na build; ainda não vistos em janela).
- [x] Filtros de imagem: vibração, contraste, vinheta, granulação, LUT de cor e presets (com testes).
- [x] Upscaling espacial MetalFX (com teste; ainda não visto em janela).
- [x] Pacotes de texturas (`PS3_MODS`) e exportação das texturas (um pacote de teste trocou texturas da tela de título sem janela).
- [ ] Ultrawide (visão mais larga, HUD em 16:9 no centro): precisa de um patch de projeção para este jogo.
- [x] Filtro anisotrópico 16x por padrão, FXAA, nitidez.

### Desempenho

- [x] Compilação otimizada: runtime em `-O2`, código convertido em `-O1`.
- [x] Log silencioso por padrão (`PS3_VERBOSE=0`).
- [x] Threads do jogo nos núcleos de desempenho (QoS); vblank de 59,94 Hz.
- [x] Profundidade das sombras convertida na GPU (sem espera pela GPU a cada quadro).
- [x] Constantes de vértice por faixa, memo por programa, pool de buffers, estado
  enviado só quando muda, leitura de vértices pela faixa inteira.
- [ ] Replays a 60: o próprio jogo roda os replays a 30; mudar isso arrisca deixá-los
  em velocidade dobrada. Investigar só depois do resto.

### Brasil 2026

- [x] Ler os elencos do Option File (jogadores, times, CRC) e gravar um save de teste.
- [x] Levantar os 40 clubes das Séries A e B e os participantes das copas de 2026,
  com fontes.
- [x] Séries A e B com 20 clubes cada, nomes em todos os idiomas, elencos de 2026
  dos 40 clubes (2026-11-05, visto sem janela).
- [x] Libertadores 2026 (38 clubes) e a liga sul-americana (18 clubes da
  Sul-Americana) com elencos de 2026; escudos da Wikimedia.
- [x] Uniformes 1 e 2 de 2026 dos 40 clubes, como pacote de texturas (vistos no seletor de times).
- [x] Nenhum jogador com o rosto de outro (14 rostos próprios, os outros fictícios).
- [x] Posições, posições que joga, habilidades, pé, pé fraco, forma, altura, idade e
  nacionalidade gravados nos 2.265 jogadores renomeados (2026-11-06; visto em Editar >
  Jogadores). Habilidades calibradas para a escala do PES 2013.
- [x] Desses, 977 de 2.265 têm a carta do eFootball 2026 (os 89 clubes pesquisados, 11/11/2026); os outros
  1.288 não têm carta no eFootball (a maioria da Série B) e usam um modelo por posição.
- [x] Rostos reais de 2026 como pacote de texturas: 97 jogadores de 17 clubes, com 2 a 4
  vezes a resolução do PS3. Os 97 no Editar (chaves recapturadas em 07/11/2026 e conferidas
  na tela no Flamengo); 95 de 97 na partida (13/11/2026), com chaves tiradas de amistosos automáticos com os
  reservas escalados (11/11/2026). Alguns rostos mudam de bytes de uma execução para outra; o
  pacote leva cada variante vista (chaves alternativas).
- [ ] Os últimos 2 rostos na partida (Marçal e Allan: o rosto da partida não pareia com nenhum
  do Editar). Felipe Anderson e Khellven ganharam a chave em 13/11/2026, escalados no Flamengo
  numa cópia do save. 14 faces ligadas não carregam textura própria no Editar, nem depois de um
  segundo rosto especial livre (Arthur Dias, Gabriel Delfim, Jean Lucas, Everaldo...); 3 arquivos
  baixados não têm textura de rosto aproveitável. Dos 54 arquivos sem jogador de 2026, 4 agora
  batem por clube e nome (Dudu, Danilo, Nacho Sosa, Isidro Pitta) e esperam o mesmo problema do
  Editar.
- [x] Os 20 estádios do criador de estádios com nomes de 2026 (todo clube da Série A tem
  o nome do seu estádio); só os nomes, a aparência fica.
- [ ] Uniformes dos clubes estrangeiros: nenhuma fonte de 2026 encontrada.
- [ ] Estádios 3D novos (Bombonera, Allianz Parque...): exigiriam converter o modelo
  inteiro; o jogo só tem Maracanã, Morumbi, Vila Belmiro e o Monumental.
- [x] Uma partida, a Master League e uma Libertadores jogadas com o perfil (15/11/2026, sem janela).
- [x] Copa do Brasil 2026 como Copa KONAMI com os 32 clubes da 5ª fase: os 4 que
  não estão nas Séries A/B (Confiança, Jacuipense, Paysandu, Barra-SC) em vagas
  livres, com elencos das súmulas da CBF, rostos genéricos e escudos (13/11/2026).
  A copa é criada pelo jogador no jogo; ainda não jogada até o fim.
- [ ] Narração em português do Brasil: inventariada, não substituída.

### App para instalar e jogar (launcher)

- [x] App Tauri adaptado do launcher do Resistance 2, com extras do inFAMOUS 2.
- [x] Perfis de Option File (árvore padrão, cópias, pastas de save do PS3, .zip).
- [x] Ajustes honestos: um controle cuja variável não está na build avisa isso.
- [x] Primeira abertura do jogo pelo app, em janela (sessões de 06 a 08/11/2026 nos logs do launcher).
- [ ] `.dmg` de release, instalar e recompilar pelo app.
- [ ] RecompLauncher: o perfil (`recomplauncher.json`), o `--prepare` /
  `--play` sem janela do launcher e o `scripts/package-recomplauncher.sh` já
  estão aqui, e a release v0.1.0 tem esse zip; falta um prepare completo num Mac limpo
  e a listagem no recomplauncher.com (README do launcher, "RecompLauncher").

### Outras plataformas

- [x] Build Windows x64: clang-cl, backend Vulkan, toolkit sobre o sp00nznet/ps3recomp `e85647a3` com as mudanças deste port (`patches/ps3recomp-e85647a-pes13-windows.patch`), scripts em `tools/windows/`. O título de teste do toolkit roda pelo executável do port (27/11/2026).
- [x] Windows: iniciar o PES 2013 recompilado até o menu principal (27/11/2026).
- [x] Windows: partidas a 60 fps, em 1x e em 1440p/4K internos, com SMAA e CAS; áudio sem buracos no treino (27/11/2026).
- [x] Windows: resolução interna (`PS3_RES_SCALE`), anisotrópico 16x, SMAA, nitidez CAS, vibrância e contraste no Vulkan (27/11/2026).
- [ ] Windows: uma partida inteira, uma sessão longa e os controles verificados.
- [ ] Windows: uniformes quebrados com `VK_DRAW_BATCH_ASYNC`/`PES_SPLIT_PRESENT` (desligados por padrão; causa em aberto).
- [x] Windows: pacotes de texturas (`PS3_MODS`, o dump, relidos com o jogo aberto) e rostos em HD pelo Real-ESRGAN (28/11/2026).
- [ ] Windows: o que ainda é só do Metal (FXAA, LUT de cor, grão, MetalFX, teclado virtual, escolha do dispositivo de áudio) e o launcher.
- [x] Android arm64: build nativa em Vulkan com os scripts de `tools/android/` (NDK r27); abre, chega aos menus e joga partidas num Lenovo Idea Tab Pro Gen 2 (Snapdragon SM8735P, Adreno 825, Android 16), o único aparelho testado (12/12/2026).
- [ ] Android: confirmar a correção do compilador de shaders da Adreno (legalização e otimização do SPIRV-Tools) em sessões longas; variáveis por registrador nos shaders como proteção definitiva.
- [x] Android: pacotes de texturas; 720p com SMAA e filtro anisotrópico 8x por padrão; a imagem volta quando o app sai do segundo plano (corrigido, em confirmação).
- [x] Android: pipelines do Vulkan salvos em disco (compilação de shaders numa segunda execução 8,3 s -> 0,2 s); esperas pela GPU por quadro de umas 7 para 1-1,6 (framebuffers destruídos quando a GPU termina, profundidade auxiliar crescida uma vez, cópias de cor no lote aberto); janela limitada a 1920x1200 (apresentação 11 ms -> 2-7 ms); desenhos seguidos no mesmo alvo dividem uma passada de render (12/12/2026).
- [ ] Android: velocidade cheia nas partidas. Sustentar `PES_FPS=30` (sobram 2-14 quadros acima de 40 ms a cada 10 s, trabalho do próprio jogo), depois 60. Em medição: clears dentro da passada seguinte; depois, quadros em paralelo em vez de uma espera por quadro.
- [x] Android: a prioridade das threads de som funciona no Linux/Android (nice -16, confirmado no aparelho); a saída do aparelho nunca fica sem áudio.
- [ ] Android: som limpo. Sobram buracos curtos na mixagem do próprio jogo nos momentos pesados: o renderizador de som da CRI (SPU) gasta uns 4 ms de cada bloco de 5,3 ms no tablet. Agora ele acorda quando o bloco é pedido, em vez de checar a cada 1 ms (em medição); depois, deixar o trabalho dele mais leve.
- [x] Android: constantes dos vertex programs copiadas pela faixa de linhas que cada programa lê, como o Metal já fazia (quadros fora do ritmo 18-23% -> 10-12%, quadros acima de 37 ms na partida de demonstração 268-617 -> 72-118; 18/12/2026).
- [x] Android: controles na tela no estilo futebol: corrida automática na borda do analógico, ações de ataque/defesa dentro dos botões, deslizar para cima = versão com L1, toque vai para o botão mais próximo, editor de layout (0.1.14).
- [ ] Android: controles na tela confirmados em partidas inteiras; outros aparelhos e GPUs (Mali, Adreno mais antigas). Sem APK nas releases: ele contém código compilado do jogo; a release traz o código.
- [ ] Linux.

---

## Feito e concluído

### Boot e pipeline

- [x] Disco e atualização inventariados; 01.04 decifrado (NPDRM rev 0x19, licença livre).
- [x] 23.462 funções PPU convertidas; 9 imagens SPU e 2 jobs SPURS convertidos.
- [x] `stop 0x110` (evento recebido pela SPU): a tela preta no boot.
- [x] `PS3_HDD1_ROOT` para o cache do sistema: o carregamento parado.
- [x] Callbacks aninhados do jogo na própria pilha: o fechamento depois do título.
- [x] Eventos do teclado virtual: a página de dificuldade parada.
- [x] Job SPURS sem conversão carregado onde o kernel não o apaga.

### Gráficos

- [x] Jogadores distantes e árbitro (tabela de superfícies, volta para a memória principal).
- [x] Fragment programs completos (envio em linha do NV308A).
- [x] Uniformes sem faixas (pitch dos mipmaps).
- [x] Animação (`JOBLIST` do SPURS).
- [x] Travamento aleatório na partida (reciclar o anel da FIFO exige 250 ms sem progresso).

### Toolkit

Tudo isso está no toolkit compartilhado e ajuda os outros portes também. Vai em
`patches/` e é aplicado pelo `tools/setup_toolkit.sh`.
