<p align="center">
  <img src="assets/icon.png" width="96" alt="Ícone do PSTudo">
</p>

<h1 align="center">PSTudo</h1>

<p align="center">
  Gerencie seu PS3 com HEN direto do PC: envie jogos pela rede, mexa nos arquivos do console,
  ative plugins, configure controles, converta jogos para ISO e espelhe a tela da placa de captura.
</p>

<p align="center">
  <img src="docs/imagens/inicio.png" width="720" alt="Tela inicial do PSTudo">
</p>

> Feito por **MrKitanoX** usando o **Claude**.

---

## O que ele faz

| | |
|---|---|
| **Enviar jogos** | Envia jogos em pasta (BLUS, BLES…), ISOs e PKGs pela rede. Encontra o PS3 sozinho, mostra o nome real do jogo, escolhe a pasta certa (GAMES, PS3ISO, packages) e não reenvia o que já está no console. Os `.pkg` são instalados na hora pelo webMAN, um de cada vez. Dá para usar as outras abas durante o envio, um som avisa quando termina e um botão atualiza a lista de jogos e recarrega o XMB. |
| **Converter para ISO** | Transforma jogos em pasta em ISO (com o `makeps3iso`) e, de forma experimental, PKGs de jogos de disco em ISO. |
| **Arquivos** | Gerenciador de arquivos do PS3: navegar, pesquisar (na pasta ou também nas subpastas), marcar vários itens de uma vez, enviar, baixar, renomear, criar pastas, apagar e editar arquivos de texto, como o `boot_plugins.txt`. As pastas do sistema ficam protegidas. |
| **Licenças** | Envia arquivos `.rap` direto para `/dev_hdd0/exdata`, ignorando arquivos inválidos. |
| **Updates** | Lê os jogos do PS3 (pastas `GAMES`, ISOs e o que está em `/dev_hdd0/game`) ou aceita o código digitado (ex.: `BLUS30443`), busca os updates no mesmo servidor da Sony que o PS3 usa, confere o SHA-1 de cada `.pkg` e instala no PS3 pelo webMAN, um de cada vez, do mais antigo para o mais novo. No PC também dá para só baixar os `.pkg`. |
| **Controle remoto** | Botão 🎮 no topo: liga e desliga quando quiser o uso do controle ligado no PC (Xbox/XInput, DualShock 4, DualSense…) para controlar o PS3 pela rede, pelo controle virtual do webMAN MOD. Funciona no XMB e nos jogos. Limite do webMAN: o analógico vai inclinado até o fim (8 direções), um por vez. |
| **Troféus** | Abre sozinho no perfil que está em uso no PS3 (e mostra se ele tem conta PSN ligada), com o total de platinas, ouros, pratas e bronzes. Cada jogo aparece com a capa e cada troféu com a foto, do mais raro (Platina) ao mais comum (Bronze), com filtro **Todos / Liberados / Não liberados**. Destrava localmente os troféus marcados; jogos cuja lista veio da PSN e nunca foram abertos no PS3 pedem para abrir o jogo uma vez antes. O botão **Data e hora** muda a data e a hora dos troféus ganhos que ainda não foram para a PSN, só no console. Antes de gravar, faz backup no PC (ou no celular) e confere se a assinatura atual dos troféus bate com o cálculo do PSTudo; se não bater, não mexe em nada. O botão **Desfazer** volta ao backup. **Não sincronize com a PSN depois de destravar**: a Sony pode banir a conta. |
| **Console** | Reiniciar e desligar o PS3. Ativar e desativar plugins **só até reiniciar**, sem mexer no `boot_plugins.txt`. Instalar o [XPAD Revolution](https://github.com/GabaRSk/XPAD-Revolution) e deixá-lo ligando sozinho 15 s depois do HEN (pelo `autoexec.bat` do webMAN), ajustar o analógico, ver e registrar controles no `xpad_devices.txt` (registrados à esquerda, disponíveis no PC à direita) e desinstalar o XPAD por completo se algo der errado. |
| **Tela** | Espelha a placa de captura com áudio, que continua ligada enquanto você usa as outras abas. A tela cheia é desenhada pela placa de vídeo em **DirectX 12**, sincronizada com o monitor (sem rasgos), com ampliação **FSR 1** completo (EASU + nitidez RCAS) ou **RTX Video Super Resolution** nas GeForce RTX, **RTX Video HDR** nos monitores HDR, correção automática da faixa de cor (RGB limitado do PS3) e captura sem compressão quando a placa aguenta. O botão ⏺ **grava** o que chega da placa (vídeo e áudio) num `.mp4` em `Vídeos\PSTudo`, usando o codificador da placa de vídeo (NVIDIA NVENC, AMD AMF ou Intel Quick Sync). A placa pode ser lida pelo **Media Foundation**, a leitura mais nova do Windows, com menos atraso. A **fluidez com IA** usa a rede neural **RIFE** rodando na própria placa de vídeo para criar os quadros que faltam (x2 a x6 os quadros do jogo, ou no Hz nativo do monitor). Não trava quando você transmite no Discord ou no OBS. |

<p align="center">
  <img src="docs/imagens/enviando.png" width="400" alt="Enviando jogos">
  <img src="docs/imagens/arquivos.png" width="400" alt="Gerenciador de arquivos">
  <img src="docs/imagens/console.png" width="400" alt="Aba Console">
  <img src="docs/imagens/tela.png" width="400" alt="Espelho da placa de captura">
</p>

## Idiomas

Português, inglês e espanhol: escolha no ⚙ (Configurações › Idioma). O idioma muda na hora, no PC e no Android. As traduções ficam em [`assets/idiomas`](assets/idiomas).

## Android

Também existe o **PSTudo para Android** (`PSTudo.apk` na página de [Releases](../../releases)), com as abas **Enviar jogos**, **Arquivos**, **Licenças**, **Console**, **Updates**, **Controle** (controle remoto na tela ou com um controle Bluetooth ligado no celular) e **Troféus**. A aba Tela (placa de captura) e a conversão para ISO ficam só no PC.

- Instale o APK no celular (o Android pede para permitir "instalar apps desconhecidos" para o app que abriu o arquivo).
- O celular precisa estar no mesmo Wi-Fi do PS3. Durante um envio, deixe o app aberto: a tela fica ligada sozinha.
- Em **Console › Controles**, os controles ligados no celular (cabo OTG ou Bluetooth) podem ser registrados no `xpad_devices.txt`.
- Para gerar o APK: `android/build_apk.sh` (Linux, com os pacotes do Ubuntu listados no começo do script).

## Requisitos

- **PS3 com HEN** e o **[webMAN MOD](https://github.com/aldostools/webMAN-MOD)** instalado. O PSTudo conversa com o console pelo FTP e pelos comandos web do webMAN.
- PC com **Windows 10 ou 11**, na **mesma rede** do PS3. O cabo de rede no PS3 deixa os envios bem mais rápidos.
- Opcional, para a aba **Tela**: uma placa de captura ligada no PC e uma placa de vídeo com DirectX 12 para a tela cheia (sem ela, o PSTudo usa o OpenGL 3.3). A fluidez com IA ainda roda no OpenGL (4.3 deixa ela mais rápida). A fluidez com IA pede uma placa de vídeo dedicada; nas mais simples, use a precisão **Leve**.

## Como usar

1. Na página de [Releases](../../releases), baixe uma das versões:
   - **Instalador** (`PSTudo-Setup-<versão>.exe`): instala só para o seu usuário, sem pedir administrador, e cria o atalho no menu Iniciar.
   - **Portátil** (`PSTudo-<versão>-Portatil.zip`): descompacte onde quiser (até num pendrive) e abra o `PSTudo.exe`. As configurações, o registro, o ffmpeg e os backups ficam na pasta `dados`, ao lado do programa.
   - O Windows pode mostrar "O Windows protegeu o computador", porque o programa não tem assinatura digital. Clique em **Mais informações** e depois em **Executar assim mesmo**.
2. Ligue o PS3, ative o HEN e espere o webMAN carregar. O PSTudo encontra o console sozinho e mostra **PS3 conectado**.
3. Escolha uma pasta de jogo, uma ISO ou um PKG e clique em **Enviar para o PS3**.

Se o PS3 não for encontrado, clique no ⚙ e digite o IP do console.

A janela pode ser maximizada: a interface aumenta junto.

As janelas que o PSTudo abre (Converter para ISO, editor de arquivos, controles) ficam sempre do tamanho normal, abrem no canto direito e não travam o resto: dá para trocar de aba e acompanhar a aba **Tela** enquanto o jogo converte. Elas podem ser minimizadas.

Na aba **Tela**, as opções de **Imagem** (ampliação, nitidez, HDR, fluidez, cor, formato da placa) ficam num painel no canto esquerdo. A seta **‹** esconde o painel e a prévia cresce; a seta **›** traz ele de volta. Pare o mouse no **ⓘ** para ver a explicação de cada opção.

O PSTudo procura uma versão nova no GitHub uma vez por dia ao abrir (dá para desligar no ⚙). Quando sai uma, ele pergunta, baixa, confere o arquivo, fecha e abre de novo já atualizado, tanto no instalador quanto no portátil. O ⚙ abre as **Configurações** dentro da própria janela, numa página que desce com tudo: conexão com o PS3, envio, idioma, atalhos, atualizações (com o botão **Procurar atualização agora**) e **Sobre o PSTudo**. Cada mudança é salva na hora.

### Atalhos (todos dá para trocar no ⚙)

| Tecla | O que faz |
|---|---|
| `F11` | Abre e fecha a tela cheia (aba Tela) |
| `Esc` | Sai da tela cheia (o clique duplo também) |
| `F` | Liga e desliga a ampliação (FSR 1 ou RTX Video, na tela cheia da aba Tela) |
| `I` | Troca a fluidez com IA (na tela cheia da aba Tela) |
| `R` | Começa e para a gravação (aba Tela) |
| `C` | Comparador: divide a tela cheia, metade sem filtros e metade com filtros |
| `Ctrl` + `Shift` + `F` / `I` / `R` / `C` | O mesmo, mas funciona com qualquer janela em foco (Discord, navegador…). A combinação pode ser `Ctrl` + `Shift`, `Ctrl` + `Alt`, `Alt` + `Shift` ou desligada |

## Rodar pelo código ou gerar o .exe

Precisa do **Python 3.12** no Windows.

```bat
git clone https://github.com/MrKitanoX/PSTudo.git
cd PSTudo
python -m pip install -r requirements.txt
python pstudo.py
```

Para gerar o instalador e a versão portátil, rode o `build.bat`. Ele precisa também do **Visual Studio 2022** com C++ (para o motor DirectX 12 da tela cheia, em `tela/`) e do **[Inno Setup 6](https://jrsoftware.org/isdl.php)**. Saem na pasta `dist`:

- `PSTudo-Setup-<versão>.exe`: o instalador;
- `PSTudo-<versão>-Portatil.zip`: a versão portátil;
- `PSTudo\`: a pasta do programa, a mesma das duas.

Para publicar uma versão nova, mude `APP_VERSAO` no `pstudo.py` e anexe os dois arquivos à release no GitHub (tag `v<versão>`). A atualização de dentro do app procura exatamente esses nomes.

## Perguntas comuns

**A aba Tela diz que não conseguiu abrir a placa.**
A placa de captura só funciona com um programa por vez. Feche o OBS ou qualquer outro programa que esteja usando a placa.

**A transmissão no Discord trava quando a tela cheia está em foco.**
Deixe ligada a opção **Compatível com Discord e OBS** (aba Tela, painel Imagem). Ela já vem ligada. Para trocar o FSR ou a interpolação sem tirar o foco do Discord, use `Ctrl` + `Shift` + a tecla do atalho.

**Onde ficam as gravações? Por que baixou algo ao gravar a primeira vez?**
Em `Vídeos\PSTudo`. Para gravar, o PSTudo usa o **ffmpeg**, que é baixado uma única vez (cerca de 31 MB, do pacote `imageio-ffmpeg` no PyPI, com o SHA-256 conferido) e fica em `PSTudo\ffmpeg` na sua pasta de usuário. A gravação é do vídeo da placa como ele chega (sem FSR nem fluidez), em 60 quadros por segundo.

**Posso transformar qualquer PKG em ISO?**
Não. Só jogos de disco que foram empacotados em PKG. Jogos da PSN (IDs que começam com `NP`) não têm versão de disco, e atualizações não são o jogo completo. Nesses casos, instale o PKG pelo PS3.

**O que a fluidez com IA faz?**
Uma rede neural de interpolação de quadros (RIFE 4.6) roda direto na placa de vídeo, pelo OpenGL, sem instalar nada. Entre dois quadros diferentes do jogo ela calcula o movimento de cada pixel nos dois sentidos e uma máscara que resolve o que aparece e o que some, e o PSTudo monta o quadro intermediário em resolução cheia. Os quadros repetidos (jogo a 30 numa saída de 60 Hz) são ignorados e cada quadro vai para a tela numa linha do tempo com atraso constante, sincronizada com o monitor. `x2` dobra os quadros do jogo (30 → 60), `x4` quadruplica e `Nativo` acompanha o Hz do monitor: é o mais suave. A precisão **Automática** ajusta o tamanho da rede conforme a folga da placa de vídeo. Acrescenta cerca de 1 quadro do jogo de atraso, então para jogos competitivos é melhor deixá-la desligada.

**A imagem está com preto acinzentado ou cores lavadas.**
O PS3 manda RGB Limitado por padrão. Em **Imagem › Faixa de cor**, deixe **Automática** (o PSTudo detecta sozinho) ou escolha **Limitada**.

**A imagem tem quadradinhos ou borrões nas bordas.**
É a compressão MJPEG da placa. Em **Imagem › Formato da placa de captura**, use **Automático** ou **Sem compressão** (precisa de placa USB 3.0). Se o PS3 estiver em 720p, escolha o modo **720p 60** na aba Tela: a ampliação do FSR fica melhor que a da placa.

## Créditos

- **[makeps3iso](https://github.com/bucanero/ps3iso-utils)**, por Estwald, com builds mantidos por bucanero (GPLv3). O código e o executável estão em [`third_party/ps3iso-utils`](third_party/ps3iso-utils).
- **AMD FidelityFX FSR 1** (MIT): EASU e RCAS adaptados para a ampliação e a nitidez da tela cheia (GLSL e HLSL).
- **NVIDIA RTX Video**: Super Resolution e HDR ligados pelo driver da NVIDIA (nenhum arquivo da NVIDIA vem junto).
- **[RIFE](https://github.com/hzwer/Practical-RIFE)** (Real-Time Intermediate Flow Estimation), por hzwer (MIT), com os pesos da versão 4.6 convertidos do **[rife-ncnn-vulkan](https://github.com/nihui/rife-ncnn-vulkan)** de nihui (MIT). A rede roda em shaders OpenGL escritos para o PSTudo (`pstudo_ia.py`).
- **[XPAD Revolution](https://github.com/GabaRSk/XPAD-Revolution)**, por GabaRSk. É baixado do GitHub oficial na hora da instalação e não vem junto com o PSTudo.
- **[webMAN MOD](https://github.com/aldostools/webMAN-MOD)**, por aldostools, que é o que roda no PS3.
- Formato dos troféus: **[PS3TrophyIsGood / TROPHYParser](https://github.com/darkautism/PS3TrophyIsGood)**, por darkautism, e **[Apollo Save Tool](https://github.com/bucanero/apollo-ps3)**, por bucanero (GPLv3). Assinatura do `PARAM.PFD` baseada no **pfdtool** de flatz.
- Bibliotecas Python: customtkinter, Pillow, OpenCV, NumPy, sounddevice, pygrabber, pygame-ce, ModernGL e PyCryptodome.

Os detalhes de cada licença estão em [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Aviso

O PSTudo não tem nenhuma ligação com a Sony Interactive Entertainment. "PlayStation" e "PS3" são marcas da Sony. Use o programa apenas com jogos e licenças que você tem.

## Licença

[GNU General Public License v3.0](LICENSE): você pode usar, estudar, modificar e redistribuir o PSTudo, desde que as versões modificadas também sejam abertas sob a mesma licença.
