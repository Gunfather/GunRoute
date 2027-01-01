# GunRoute

GunRoute e uma aplicacao gratuita e de codigo aberto (PT/EN) que cria um tunel de saida anonimo no seu computador. Funciona em Windows, Linux e macOS a partir do mesmo codigo (C++17 + SDL2 + NanoVG).

> GunRoute is a free, open-source (PT/EN) desktop app that builds an anonymous outbound tunnel on your computer. It runs on Windows, Linux and macOS from the same code base (C++17 + SDL2 + NanoVG).

## Como funciona (PT)

A app abre dois proxies locais em `127.0.0.1`:

- **HTTP**: `127.0.0.1:8080` (CONNECT e HTTP simples)
- **SOCKS5**: `127.0.0.1:1080` (sem autenticacao)

Configure o browser ou qualquer programa para usar um destes proxies. O trafego nunca sai diretamente para a Internet enquanto nao estiver ligado: a protecao e **fail-closed** (se a cadeia falhar, a ligacao e recusada).

### Modos

| Modo | Cadeia | Notas |
|---|---|---|
| **Mundial** | VPN -> Tor -> proxy gratuito mundial -> destino | Saida sempre pelo proxy (nunca VPN nem Tor); DNS remoto; "Novo IP" troca o proxy |
| **Portugal** | VPN -> proxy gratuito PT -> destino | **Sem Tor**; usa a lista publica de proxies portugueses gratuitos |
| **Rotativo** | VPN -> Tor -> proxy gratuito mundial | So para IP rotativo; o IP muda a cada N minutos (5 por omissao, configuravel) ou em "Novo IP". Nao e anonimo |

### Escolhas do utilizador (Definicoes)

- **VPN**: Proton VPN (verificada automaticamente), Outra VPN (liga-a tu) ou Sem VPN.
- **Proxy**: Automatico (listas publicas gratuitas validadas pela app) ou Manual (`host:porta`).
- **Idioma**: Automatico (pelo idioma do sistema), Portugues ou English.
- **Portas**: HTTP, SOCKS5, Tor SOCKS e Tor Controlo.
- **Rotacao**: intervalo em minutos do modo Rotativo (1 a 1440).
- **Iniciar com o Windows** (arranque automatico na bandeja).
- **Proxy do sistema (navegadores)** (ligado por omissao): ao ligar, o Windows passa a encaminhar os navegadores por `127.0.0.1:<porta HTTP>` e a configuracao anterior e restaurada ao desligar. Sem isto os navegadores ignoram a app e mostram o IP da VPN, nao o IP de saida do Tor/proxy.

Sites .onion (Tor): sao servicos ocultos dentro do Tor; o GunRoute encaminha .onion diretamente pelo Tor (sem proxy). O restante trafego continua a sair pelo proxy. No modo Portugal (sem Tor) .onion nao abre.

O IP real e mostrado no canto superior direito; o IP de saida, pais e fornecedor no rodape. Com a VPN ligada, o IP real do ISP e obtido ao router por UPnP (GetExternalIPAddress) e fica guardado; o IP de saida e sempre o da ultima camada (Tor no Mundial, proxy no Portugal e no Rotativo).

## Instalar (Windows)

1. Execute `GunRoute-Setup.exe`.
2. O instalador instala em `%LOCALAPPDATA%\Programs\GunRoute`, sem pedir administrador e sem escrever em `HKLM`/`Program Files`.
3. A instalacao inclui o Tor (Tor Expert Bundle) e as fontes; nao e preciso instalar mais nada.

**Aviso do Windows (SmartScreen)**: como o programa nao tem assinatura digital paga (um certificado de assinatura de codigo custa dinheiro e exige empresa), o Windows pode mostrar "O Windows protegeu o seu PC". Clique em **Mais informacoes -> Executar mesmo assim**. Isto nao e um bloqueio do instalador: o instalador nao pede UAC nem privilegios de administrador.

## Build

### Windows (w64devkit/MinGW, sem MSVC)

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1
```

Gera `dist\GunRoute.exe` (e copia `SDL2.dll`, `fonts\`, `tor\tor.exe`, `data\geoip*`). O script usa `D:\Master\tools\w64devkit\bin` e `D:\Master\tools\sdl2` por omissao; ajuste os caminhos se necessario.

Instalador NSIS:

```powershell
& "D:\Master\tools\w64devkit\bin\makensis.exe" installer\setup.nsi
```

Gera `dist\GunRoute-Setup.exe` (sem admin, bilingue PT/EN).

### Linux / macOS

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Precisa de: SDL2, OpenGL, libcurl (Linux), fontes em `assets/fonts` (copiadas para junto do executavel), `tor` e `data/geoip*` em `tor/` e `data/` ao lado do binario.

O workflow `.github/workflows/build.yml` compila e empacota para Windows, Linux e macOS.

## English

GunRoute exposes local HTTP (`127.0.0.1:8080`) and SOCKS5 (`127.0.0.1:1080`) proxies. Point your browser/apps at them. Everything is **fail-closed**: if the chain (VPN -> Tor -> proxy/destination) fails, requests are refused instead of leaking.

- **Worldwide**: VPN -> Tor -> free worldwide proxy -> destination. Exit is always the proxy IP (never VPN or Tor); remote DNS; "New IP" changes the proxy.
- **Portugal**: VPN -> free Portuguese proxy -> destination. No Tor.
- **Rotating**: VPN -> Tor -> free worldwide proxy. Exit IP changes every N minutes (5 by default, configurable) or on "New IP". IP rotation only, not anonymity.

Settings let you pick your **VPN** (Proton VPN detected, another VPN, or none), **proxy** (automatic free lists or manual `host:port`), **language** (system, Portuguese, English), ports, rotation interval and autostart.

**Windows installer**: `GunRoute-Setup.exe` installs per-user in `%LOCALAPPDATA%\Programs\GunRoute`, no admin/UAC and nothing written to `HKLM`/`Program Files`. Because the binary is not code-signed (code-signing certificates are paid), SmartScreen may show "Windows protected your PC" -> **More info -> Run anyway**. That is expected for unsigned open-source builds.

## Screenshots

Capturas da aplicação (a adicionar em `docs/screenshots/`):

| Vista | Ficheiro |
|---|---|
| Janela principal | `docs/screenshots/main.png` |
| Definições | `docs/screenshots/settings.png` |
| Modos | `docs/screenshots/modes.png` |
| Bandeja | `docs/screenshots/tray.png` |

Quando as imagens estiverem presentes, descomente as linhas abaixo no README:

<!--
![Janela principal](docs/screenshots/main.png)
![Definições](docs/screenshots/settings.png)
![Modos](docs/screenshots/modes.png)
![Bandeja](docs/screenshots/tray.png)
-->

## Estrutura

- `src/` - codigo C++ (nucleo portatil + UI SDL2/NanoVG)
- `third_party/nanovg/` - NanoVG (zlib)
- `assets/` - icone e fontes Inter (SIL OFL)
- `installer/` - instalador NSIS
- `scripts/` - utilitarios de build e assets
- `docs/` - mockup e capturas
- `dist/` - saida do build (Windows)
