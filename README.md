<div align="center">

# 🪰 슈퍼 시프 파티 · Super Syp Party

**진짜 초파리 뇌(뉴런 138,639개)와 겨루는 터미널 멀티플레이 파티 게임**

2026 시스템프로그래밍(ELEC462) · 5팀(Team 5) · 서진석 · 강연우 · 김고은

<img alt="language: C (gnu11)" src="https://img.shields.io/badge/language-C_(gnu11)-00599C"> <img alt="platform: Linux / WSL2" src="https://img.shields.io/badge/platform-Linux_/_WSL2-FCC624"> <img alt="dependencies: none (syscalls + pthread)" src="https://img.shields.io/badge/dependencies-none_(syscalls_+_pthread)-2ea44f"> <img alt="system calls: 58" src="https://img.shields.io/badge/system_calls-58-8957e5"> <img alt="code: ~22k lines" src="https://img.shields.io/badge/code-%7E22k_lines-555">

<img src="docs/img/demo_boss.gif" width="720" alt="보스전: 경고 화면, 초파리가 도약해 달아나는 3D 보스전, 전멸, 랭킹">

<sub>실제 게임 화면을 녹화한 것(진짜 뇌). 경고 → 3D 보스전(다가가면 초파리가 뛰어올라 달아난다) → 전멸 → 랭킹</sub>

[과제 요건](#-과제-요건-한눈에-보기) · [게임 소개](#-게임-소개) · [핵심 기능](#-핵심-기능) · [빌드와 실행](#-빌드와-실행) · [조작](#️-조작과-규칙) · [구조와 흐름](#️-구조와-흐름) · [시스템 프로그래밍](#-시스템-프로그래밍-요소) · [초파리 뇌](#-초파리-뇌) · [팀](#-팀) · [English](#-english-summary)

</div>

## 📋 과제 요건 한눈에 보기

| 요건 | 충족 | 직접 확인 |
|---|---|---|
| C 언어로 작성 | ✅ 게임 전체(서버, 클라이언트, 미니게임, 뇌 시뮬레이터)가 C(gnu11). 외부 라이브러리 없이 리눅스 시스템 콜과 pthread만 쓴다 | `core/` `ui/` `boss/` `brain/` `stages/` |
| 시스템 콜 5종 이상 | ✅ **58종** | `make syscalls` (빌드된 목적 파일에서 센다) |
| 핵심 기능 3개 이상 | ✅ **6개** | [핵심 기능](#-핵심-기능) |
| 500줄 이상 | ✅ C 코드 **약 22,000줄**(주석과 빈 줄 제외, 검사 코드 2,800줄쯤 포함) | |
| 공개 코드 복사 없음 | ✅ 코드는 전부 직접 작성. 공개된 것에서는 데이터 파일과 논문의 식·수치만 가져왔다 | [인용한 연구와 쓴 방법](#인용한-연구와-쓴-방법) |
| Makefile | ✅ `make` 한 번으로 전부 빌드(경고 0). 명령 목록은 `make help` | `make` |
| README | ✅ 이 문서 | |
| 자동 검사 | 기능 검사 `make test`, 고장 상황 11가지 `make test-fail` | `make test` |

- 게임(서버, 클라이언트, 미니게임, 뇌 시뮬레이터)은 전부 C이고, 파이썬과 셸 스크립트는 뇌 자료와 글꼴을 변환하고 검사를 돌리는 도구에만 쓴다.

## 🎮 게임 소개

2026 시스템프로그래밍(ELEC462) 5팀(Team 5) 팀 프로젝트. 터미널에서 여럿이 접속해 하는 파티 게임이다. 참가자는 미니게임에서 **초파리 뇌 시뮬레이터가 움직이는 초파리**와 겨루고, 살아남은 사람들이 3D 화면에서 큰 초파리와 싸운다.

```mermaid
flowchart LR
    A["🏠 로비<br/>최대 3명 + 관전"] --> B["🎲 미니게임 4라운드<br/>라운드마다 20초, 초파리와 대결"]
    B --> C["🪰 3D 보스전<br/>살아남은 사람이 협동"]
    C -- "초파리 체력 절반 이하" --> D["🏃 2페이즈<br/>초파리 추격"]
    C --> E["🏆 랭킹"]
    D --> E
```

<p align="center"><img src="docs/img/demo_minigames.gif" width="720" alt="미니게임 여섯 가지를 차례로 녹화한 화면"></p>

미니게임 화면. 왼쪽 칸이 초파리, 노란 테두리가 내 칸, 오른쪽 위가 다른 참가자, 오른쪽 아래가 초파리 뇌의 지금 모습이다. 맨 위에 조작 키와 남은 시간, 맨 아래에 점수와 초파리와의 줄다리기 막대가 있다.

### 정지 화면

| 보스전: 걸어오는 초파리 | 보스전: 벽에 붙은 초파리 |
|---|---|
| ![걸어오는 초파리](docs/img/boss_fly.png) | ![벽에 붙은 초파리](docs/img/boss_wall.png) |

| 파리채 피하기 | 음식 골라 먹기 | 플래핑 플라이 |
|---|---|---|
| ![파리채 피하기](docs/img/game_swat.png) | ![음식 골라 먹기](docs/img/game_food.png) | ![플래핑 플라이](docs/img/game_flap.png) |
| **거미줄 탈출** | **보트 탈출 (협동)** | **초파리 추격 (보스전 2페이즈)** |
| ![거미줄 탈출](docs/img/game_web.png) | ![보트 탈출](docs/img/game_boat.png) | ![초파리 추격](docs/img/game_run.png) |

- 그림은 게임 코드가 그린 화면을 그대로 파일로 뽑은 것이다(진짜 뇌, 참가자는 키를 아무렇게나 누른다).
- 위의 움직이는 그림 두 개도 같은 방법으로 녹화했다. 진짜 뇌로 서버와 봇 둘을 띄우고, 클라이언트가 터미널에 보낸 Sixel 그림을 그대로 받아 GIF로 만들었다.

입장 화면, 로비, 랭킹. 배경은 화면을 글자 칸 400 x 134로 나눠 칸마다 밝기에 맞는 글자를 찍은 그림이고 계속 움직인다(입장 화면은 안개 낀 숲의 햇살, 로비는 눈 오는 밤의 방, 랭킹은 언 호수 위의 오로라). 시프봇과 초파리가 그 위에 서고 돈다.

| 입장 화면 | 로비 | 랭킹 |
|---|---|---|
| ![입장 화면](docs/img/screen_title.png) | ![로비](docs/img/screen_lobby.png) | ![랭킹](docs/img/screen_rank.png) |

- 이름과 점수는 예로 넣은 것이다. 이 배경은 픽셀 그림(Sixel)을 받는 터미널에서만 나온다.

## ✨ 핵심 기능

| | 기능 | 하는 일 | 쓴 시스템 프로그래밍 |
|---|---|---|---|
| 1 | **초파리 뇌와의 대결** | 실제 배선 자료 위에서 직접 구현한 뇌 시뮬레이터가 따로 도는 프로세스로 돌고, 자극과 반응을 공유 메모리로 주고받는다 | `shm_open` `mmap` `ftruncate`, 세마포어, seqlock |
| 2 | **다중 접속 로비와 관전** | 3명까지 참가하고 그 뒤로 들어온 사람은 관전한다. 게임 도중에 끊겨도 10초 안에 다시 붙으면 점수와 기회를 이어받는다 | `socket` `accept4` `poll` `eventfd`, pthread, mutex, 조건 변수 |
| 3 | **프로세스로 떼어 낸 미니게임** | 미니게임 하나가 프로세스 하나다. 미니게임이 죽거나 멈춰도 서버는 살아 있고 그 라운드만 무효로 한다 | `fork` `execv` `pipe` `waitpid` `kill`, `SIGCHLD`, `setitimer` |
| 4 | **3D 보스전과 2페이즈** | 레이캐스팅(광선 쏘기)으로 벽을 그린 3D 화면에서 큰 초파리와 싸우고, 초파리의 체력이 절반 이하가 되면 통로를 달려 초파리에게서 달아나는 2페이즈로 넘어간다 | 그리기 스레드와 일꾼 스레드, `termios` 원시 입력, `ioctl(TIOCGWINSZ)`, `SIGWINCH` |
| 5 | **장애 복구** | 뇌가 멈추거나 죽으면 감시 스레드가 알아채 다시 띄우고, 계속 실패하면 가짜 뇌로 바꾼다 | 감시 스레드, 시간 한도가 있는 세마포어 대기, `kill` `waitpid` |
| 6 | **그 밖에** | 전원이 나가도 남는 랭킹 파일, 같은 망의 서버 찾기(UDP), 다른 터미널에서 서버를 다루는 관리 창구(named pipe, FIFO), 데몬 | `flock` `fsync` `rename`, `SO_BROADCAST`, `mkfifo`, `setsid` |

기능마다 쓴 시스템 콜과 코드의 자리는 [시스템 프로그래밍 요소](#-시스템-프로그래밍-요소)에 있다.

## 🚀 빌드와 실행

Ubuntu 24.04(WSL2 포함), `gcc`, `make`가 있으면 된다.

```sh
make                      # 전부 빌드 (build/dev, 메모리 검사 켬. 검사 도구가 없으면 저절로 검사 없이 빌드)
make test                 # 자동 검사
make demo-local           # 한 컴퓨터에서 서버 + 봇 2명 + 나
```

> [!IMPORTANT]
> **터미널 크기는 240칸 x 67줄 이상**이어야 한다. 전체 화면으로 하고 `Ctrl` + `-`로 글자를 줄인다. 작으면 게임 대신 지금 몇 칸인지와 글자를 줄이라는 안내가 뜨고, 창을 키우면 바로 이어진다.

> [!TIP]
> **진짜 뇌**(`BRAIN=real`)는 자료가 필요하다. `make brain-data`를 한 번 돌리면 공개 자료를 받아 `data/`에 준비한다(파이썬 3 필요, 수 분). 자료가 없으면 규칙으로 만든 가짜 뇌(`BRAIN=fast`)로 돈다.

- 명령의 전체 목록은 `make help`로 본다(`Makefile` 맨 위에도 있다). 게임이 부르는 시스템 콜의 목록은 `make syscalls`로 본다.

### 빌드와 검사의 흐름

```mermaid
flowchart LR
    M["make"] --> P{"메모리 검사 도구<br/>(libasan) 있나?"}
    P -->|예| S1["검사 켜고 컴파일"]
    P -->|아니오| S2["검사 없이 컴파일"]
    S1 & S2 --> O["목적 파일 *.o<br/>(-MMD로 헤더 의존성 추적)"]
    O --> L1["server, client, brain_proc"]
    O --> L2["stage_이름<br/>stages/ 폴더마다 저절로"]
    O --> L3["도구<br/>screen_preview, termbench,<br/>brainprobe, bossbot, braintable"]
    L1 & L2 --> T["make test<br/>단위 검사 + 서버를 띄워 끝까지"]
    L1 & L2 --> TF["make test-fail<br/>고장 상황 11가지"]
    O --> SC["make syscalls<br/>시스템 콜 58종"]
    classDef proc fill:#e8f0fe,stroke:#4a6fd1,color:#111
    classDef ipc fill:#fff4d6,stroke:#c99a06,color:#111
    classDef file fill:#eef7ee,stroke:#3c8d40,color:#111
    classDef core fill:#fde8ef,stroke:#c43b6b,color:#111,font-weight:bold
    classDef bad fill:#fdecea,stroke:#c62828,color:#111
    class M core
    class S1,S2,O ipc
    class L1,L2,L3 proc
    class T,TF,SC file
```

### 여러 명이 같이 하기

서버는 한 사람만 띄우고 나머지는 그 서버에 접속한다. 참가자 자리는 3개이고 그 뒤로 들어온 사람은 관전한다. 자세한 것은 [`docs/network.md`](docs/network.md)에 있다.

리눅스에서만 돈다. 윈도우는 WSL 안의 우분투에서, 맥은 가상 머신 안의 우분투에서 한다(윈도우나 맥의 터미널에서 바로 빌드할 수는 없다).

| 순서 | 누가 | 할 것 |
|---|---|---|
| 0 | 모두 | 같은 Wi-Fi(또는 같은 휴대폰 핫스팟)에 붙는다 |
| 1 | 모두 | 설치와 빌드(처음 한 번) |
| 2 | 서버를 띄우는 사람 | 포트 열기, 주소 확인, 서버 띄우기, 자기도 입장 |
| 3 | 접속하는 사람 | 받은 주소로 입장 |
| 4 | 모두 | 준비하고 시작 |

**단계별 안내**

**1. 모두: 설치와 빌드 (처음 한 번)**

1. 윈도우라면 시작 버튼을 우클릭해 "터미널(관리자)"을 열고 아래를 친다. 재부팅하라고 나오면 재부팅한다.
   ```
   wsl --install -d Ubuntu-24.04
   ```
2. 우분투가 사용자 이름과 비밀번호를 물으면 정한다. 비밀번호는 칠 때 화면에 보이지 않는다.
3. 우분투 창에서 받고 빌드한다.
   ```sh
   sudo apt update && sudo apt install -y gcc make git
   git clone https://github.com/2026SuperSyp/2026_sysprog.git
   cd 2026_sysprog && make release
   ```
4. 서버를 띄우는 사람만 뇌 자료를 받는다(`make brain-data`, 130MB쯤).

전에 받아 둔 사람은 1~3 대신 새 버전만 받아 다시 빌드한다. 서버와 버전이 다르면 접속이 거절되므로 모이기 전에 모두 한다.

```sh
cd 2026_sysprog && git pull && make release
```

**2. 서버를 띄우는 사람**

1. "터미널(관리자)"에서 포트 4620을 연다. WSL은 윈도우 뒤에 숨어 있어서 이렇게 해야 다른 컴퓨터가 들어온다(컴퓨터를 다시 켜면 다시 해야 한다. 한 번만 해 두는 방법은 `docs/network.md`의 방법 1).
   ```powershell
   $ip = (wsl hostname -I).Trim().Split(' ')[0]
   netsh interface portproxy add v4tov4 listenport=4620 listenaddress=0.0.0.0 connectport=4620 connectaddress=$ip
   New-NetFirewallRule -DisplayName "Super Syp Party" -Direction Inbound -Protocol TCP -LocalPort 4620 -Action Allow
   ```
2. 같은 창에서 `ipconfig`를 치고 "무선 LAN 어댑터 Wi-Fi"의 IPv4 주소(예: 192.168.0.12)를 적어 둔다. "vEthernet (WSL)"의 주소는 쓰지 않는다.
3. 우분투 창 하나에 서버를 띄운다. 이 창은 끄지 않고 둔다.
   ```sh
   cd 2026_sysprog && make server MODE=release BRAIN=real
   ```
4. 우분투 창을 하나 더 열어 `F11`로 전체 화면을 만들고 자기도 입장한다.
   ```sh
   cd 2026_sysprog && make client MODE=release NAME=이름
   ```
5. 2번에서 적은 주소를 다른 사람에게 알려 준다.

**3. 접속하는 사람**

1. 우분투 창을 `F11`로 전체 화면으로 만든다.
2. 받은 주소를 `HOST=`에 넣어 입장한다.
   ```sh
   cd 2026_sysprog && make client MODE=release HOST=192.168.0.12 NAME=이름
   ```

**4. 모두: 시작**

1. 로비에 모두 보이면 각자 `스페이스`를 누른다(준비).
2. 로비에 방장으로 표시된 사람이 `R`을 누른다(시작).
3. 나갈 때는 `Q`를 누른다. 서버는 띄운 창에서 `Ctrl` + `C`로 끈다.
4. 다 끝나면 서버를 띄운 사람은 "터미널(관리자)"에서 열어 둔 포트를 닫는다.
   ```powershell
   netsh interface portproxy delete v4tov4 listenport=4620 listenaddress=0.0.0.0
   Remove-NetFirewallRule -DisplayName "Super Syp Party"
   ```

**5. 막힐 때**

| 증상 | 까닭 | 할 것 |
|---|---|---|
| 접속이 안 된다 | 다른 Wi-Fi에 있거나, 학교·카페의 Wi-Fi가 기기끼리의 접속을 막는다 | 모두 같은 휴대폰 핫스팟에 붙인다. 서버 쪽은 `ipconfig`로 주소를 다시 확인해 알려 준다 |
| "버전이 다릅니다" | 받은 코드가 서버와 다르다 | `git pull && make release` |
| 창이 작다는 안내가 뜬다 | 터미널이 240칸 x 67줄보다 작다 | `F11`로 전체 화면을 만들고 `Ctrl` + `-`로 글자를 줄인다 |
| 로비와 보스전이 다른 사람 화면보다 거칠고 단순하다 | 터미널이 픽셀 그림(Sixel)을 받지 못해 글자 칸으로 그린다. 게임 진행과 판정은 같다 | 아래 "그림을 받는 터미널" |
| `apt update`가 "is not valid yet"으로 실패한다 | 컴퓨터의 시계가 틀렸다(가상 머신에서 자주 그렇다) | `sudo date -s "2026-12-01 13:00:00"`처럼 지금 시각으로 맞추고 다시 한다 |

그림을 받는 터미널:

- **윈도우**: Windows Terminal 1.22 이상. Microsoft Store에서 업데이트하고, 시작 메뉴의 "터미널"을 열어 `wsl`을 친 뒤 접속한다(검은 "Ubuntu" 창은 그림을 받지 못할 수 있다).
- **리눅스, 맥의 가상 머신 안 우분투**: 기본 터미널은 그림을 받지 못한다. `sudo apt install -y foot`으로 깔고 `foot`을 치면 뜨는 새 창을 크게 키운 뒤 거기서 접속한다. `foot` 창이 뜨지 않으면 글자 칸 화면으로 그냥 한다.

맥의 가상 머신 같은 ARM 컴퓨터에서도 같은 명령으로 빌드된다.

### 터미널과 뇌 자료가 없을 때

화면을 터미널에 보내는 방법이 둘이고, 클라이언트가 시작할 때 터미널에 물어보고 고른다.

| 방법 | 언제 | 보이는 것 |
|---|---|---|
| 픽셀 그림(Sixel) | 터미널이 Sixel 그림을 받을 때. Windows Terminal은 1.22부터 받는다 | 실제 해상도의 그림. README의 화면 그림이 이것이다 |
| 글자 칸 | 그 밖의 터미널 | 글자 한 칸을 픽셀 가로 1개, 세로 2개로 쓴 그림. 게임은 똑같이 되고 그림만 거칠다. 로비와 보스전은 해상도가 낮아 더 단순한 그림으로 나온다 |

- 고르는 것을 직접 정하려면 `client --gfx=sixel` 또는 `--gfx=cell`을 준다.
- 터미널이 240칸 x 67줄보다 작으면 게임 대신 "지금 몇 칸인지"와 글자를 줄이라는 안내가 뜬다. 창을 키우면 바로 이어진다.
- 터미널이 화면을 제때 그리는지는 `make termbench`로 잴 수 있다.
- **뇌 자료가 없어도 게임은 된다.** `BRAIN=real`로 띄웠는데 자료가 없거나 뇌가 뜨지 못하면 서버가 알리고 가짜 뇌로 바꿔 진행한다. 진짜 뇌가 아니면 띄우지 않게 하려면 `server --brain-strict`를 준다.
- 받는 자료는 130MB쯤이고 저장소에는 들어 있지 않다(`data/`는 올리지 않는다).
- 프로그램이 죽어도 터미널은 원래대로 돌아온다. 그래도 화면이 이상하면 `reset`을 친다.

## 🕹️ 조작과 규칙

### 조작 키

| 단계 | 키 |
|---|---|
| 로비 | `스페이스` 준비, `R` 시작(방장), `B` 바로 보스전(방장) |
| 규칙 설명 | `스페이스` 건너뛰기(이번 판에 뛰는 사람이 모두 누르면 바로 시작) |
| 미니게임 | `W` `A` `S` `D` 이동, `스페이스` 쓰기. 조작 키는 게임 내내 화면 맨 위 왼쪽에 나온다 |
| 미니게임에서 더 뛸 수 없을 때 | `R` 부활(거미줄 탈출, 파리채 피하기, 음식 골라 먹기의 탈락), `스페이스` 부활하지 않고 넘기기(남은 시간 빨리 감기 전의 3초를 기다리지 않는다) |
| 보트 탈출 (협동) | 차례가 오면 `A`(왼쪽 노) 또는 `D`(오른쪽 노)로 젓는다. `스페이스` 차례 넘기기, `W` 물 튀기기, `F` 쓴 열매 |
| 보스전 | `W` `A` `S` `D` 이동, 마우스로 시선, 클릭 또는 `E` 도구 쓰기, `1`~`4` 도구 고르기(파리채, 스프레이, 끈끈이, 먹이), `R` 막기, `스페이스` 뛰기, `C` 또는 `Shift` 살금살금, `H` 안내 |
| 보스전 2페이즈 (초파리 추격) | `A` `D` 차선, `W` 또는 `스페이스` 점프, `S` 슬라이드. 물리면 탈락. 초파리와 차선이 다르면 물리지 않는다(화면 아래의 뒤 거울이 초파리의 자리를 보여 준다) |
| 어디서나 | `Tab` 볼 화면 바꾸기(관전), `Q` 나가기 |

### 판의 흐름

**로비 → 미니게임 4라운드 → 보스전 → 랭킹**

- 미니게임에서 초파리보다 점수가 낮으면 기회가 하나 줄어든다.
- 기회를 다 잃어도 남은 라운드를 계속 뛰고(부활전), 그 라운드에서 초파리를 이기면 기회 하나로 돌아온다.
- 보스전에는 마지막 라운드가 끝났을 때 기회가 남은 사람이 간다.
- 미니게임은 여섯 개 가운데 네 개가 판마다 섞인 순서로 나온다(`--order`로 정할 수 있다).

### 콤보, 피버, 보너스

- **콤보.** 점수가 연달아 오르면 콤보가 쌓인다(2.5초 안에 다음 득점이 있어야 이어지고, 숫자는 0.5초에 한 번까지 오른다). 아래 띠의 점수 옆에 콤보 숫자("X5")가 뜨고, 득점하면(0.5초에 한 번까지) 내 칸의 테두리가 번쩍이며 가장자리를 따라 불꽃이 튄다. 실점하면 콤보가 끊긴다.
- **피버.** 콤보가 5 이상이면 피버다(테두리에 무지개, 처음 1초는 "FEVER!").
- **보너스.** 미니게임 라운드의 판정에서는 누적 점수에만 보너스가 붙는다. 그 라운드의 승패는 보너스와 상관없이 전처럼 점수로 정한다.

  | 보너스 | 점수 | 받는 때 |
  |---|---|---|
  | 역전승 | +10 | 초파리에게 5점 이상 뒤졌다가 이김 |
  | 퍼펙트 | +10 | 점수가 한 번도 내려가지 않고 탈락하지 않고 이김 |
  | 피버 | 최고 콤보만큼 15까지 | 최고 콤보가 5 이상 |
  | 연승 | 2연승 +5, 3연승 +10, 4연승부터 +15 | 미니게임 라운드를 연달아 이김 |

- **연출.** 판정 화면(3초)은 점수를 세어 올린 뒤 승패를 크게 띄우고 받은 보너스를 한 줄씩 보여 주며, 랭킹 화면은 꼴찌부터 한 줄씩 들어와 1등을 금색으로 띄운다.
- 규칙은 `core/combo.h`에 있고 서버와 화면이 같이 쓴다.

### 부활

- 거미줄 탈출, 파리채 피하기, 음식 골라 먹기에서 스테이지 안의 생명이 다해 탈락한 참가자는 `R`을 눌러 그 자리에서 생명 1개로 되살아난다.
- 점수가 깎이고(`config.ini`의 `revive_penalty`, 기본 5점, 스테이지마다 정한다) 횟수 제한은 없다.
- 초파리는 되살아나지 않는다.

### 남은 시간 빨리 감기

접속해 있는 사람 참가자가 모두 더 뛰지 않게 되면(탈락, 거미줄 탈출의 완주, 보트 탈출에서 잡힘, 초파리 추격에서 물림) 서버가 남은 틱을 저절로 5배 빠르게 보낸다(50ms 대신 10ms 간격).

- **언제 시작하나**
  - 모두 더 할 일이 없으면(완주, 잡힘, 물림) 바로 그렇게 한다.
  - `R`로 되살아날 수 있는 탈락자 가운데 `스페이스`를 누르지 않은 사람이 있으면 3초를 기다린다. 그동안 `R`을 누르면 되살아나 다시 뛰고(그러면 빨리 감지 않는다), `스페이스`를 누르면 되살아나지 않고 넘기겠다는 뜻이다.
  - 그런 사람이 모두 `스페이스`를 누르면 바로, 아무도 되살아나지 않고 3초가 지나면 저절로 빨리 감기 시작한다.
- **점수와 범위**
  - 틱 수는 그대로라서 초파리도 끝까지 가고 점수는 기다렸을 때와 같다.
  - `--bot`으로 띄운 봇과 끊긴 사람은 세지 않고, 한 명이라도 뛰고 있으면 아무 일도 없다.
  - 한 번 빨리 감기 시작하면 그 라운드가 끝날 때까지 가고 그동안의 입력은 버린다.
- **화면에 뜨는 말**
  - 내 칸 아래쪽에 탈락했으면 "R 부활"과 "SPACE 넘기기"가, 그 밖에 뛰지 않을 때(더 할 일이 없거나 넘기기를 누른 뒤)는 "다른 사람 대기"가 뜬다.
  - 3초를 기다리는 동안에는 앞의 것에 남은 초가 붙고("SPACE 넘기기 3") 뒤의 것은 "곧 넘어감 3"으로 바뀐다.
  - 빨리 감는 동안에는 "빨리 감기"가 뜬다.
- `make run STAGE=이름`에서도 같다.

### 보스전 2페이즈

- 보스전에서 초파리의 체력이 절반 이하가 되면 2페이즈로 넘어간다.
- 통로를 30초 동안 달려 초파리에게서 달아나고, 한 명이라도 물리지 않으면 참가자가 이긴다.
- 기준과 길이는 `boss/config.ini`의 `phase2_hp`, `phase2_ticks`다(`phase2_hp = 0`이면 2페이즈가 없다).

## 🏗️ 구조와 흐름

그림 여덟 장이다. 1은 전체, 2와 3은 서버 안과 한 틱, 4부터 8은 고장이 났을 때와 데이터가 흐르는 길이다.

### 1. 전체 구성도

```mermaid
flowchart LR
    subgraph PC["👥 참가자 컴퓨터 (참가 3명 + 관전)"]
        C1["💻 client<br/>사람마다 하나"]
    end
    subgraph HOST["🖥️ 서버 컴퓨터"]
        SV["⚙️ server<br/>게임 마스터 + 스레드"]
        ST["🎲 stage_이름<br/>미니게임 하나 = 프로세스 하나"]
        BR["🧠 brain_proc<br/>뉴런 138,639개"]
        SHM[("공유 메모리<br/>/ssp_brain_서버pid<br/>seqlock + 세마포어")]
        RK[/"📄 랭킹 파일"/]
        FF[/"관리 창구 FIFO"/]
        DT[("data/brain.bin<br/>뇌 배선")]
    end
    C1 <-->|"TCP<br/>입력 ↑ 화면 ↓"| SV
    C1 -.->|"UDP 브로드캐스트<br/>서버 찾기"| SV
    SV ==>|"fork + execv<br/>파이프 두 개"| ST
    SV ==>|"fork + execv<br/>감시, 다시 띄우기"| BR
    ST <-->|"미니게임: 자극 ↓ 반응 ↑"| SHM
    SV <-->|"보스전: 자극 ↓ 반응 ↑"| SHM
    SHM <--> BR
    DT -->|mmap| BR
    SV -->|"flock, fsync, rename"| RK
    FF -->|"echo boss > ..."| SV
    classDef proc fill:#e8f0fe,stroke:#4a6fd1,color:#111
    classDef ipc fill:#fff4d6,stroke:#c99a06,color:#111
    classDef file fill:#eef7ee,stroke:#3c8d40,color:#111
    classDef core fill:#fde8ef,stroke:#c43b6b,color:#111,font-weight:bold
    classDef bad fill:#fdecea,stroke:#c62828,color:#111
    class C1,SV,ST,BR proc
    class SHM,FF ipc
    class RK,DT file
```

- 프로세스는 넷이다. 클라이언트(사람마다 하나), 서버, 스테이지(라운드마다 새로 띄운다), 뇌.
- 공유 메모리는 서버가 만들고 지운다. 미니게임 동안은 스테이지가, 보스전 동안은 서버가 뇌와 자극과 반응을 주고받는다.

### 2. 서버 안: 스레드와 사건 큐

```mermaid
flowchart TB
    subgraph IN["사건을 넣기만 하는 스레드들 (게임 상태는 건드리지 않는다)"]
        direction LR
        acc["접속 받기<br/>accept4"]
        rd["접속마다 읽기<br/>recv"]
        sig["시그널 전담<br/>sigwaitinfo"]
        fnd["서버 찾기<br/>UDP"]
        ctl["관리 창구<br/>FIFO"]
        wd["뇌 감시<br/>심장 박동 확인"]
        acc ~~~ rd ~~~ sig ~~~ fnd ~~~ ctl ~~~ wd
    end
    Q[("사건 큐<br/>mutex + eventfd로 깨움")]
    GM(["🎯 게임 마스터 (하나뿐)<br/>poll 하나로 사건 큐, 스테이지 파이프, 마감 시각을 본다"])
    subgraph OUT["접속자마다"]
        direction LR
        qq["보내기 큐<br/>순서대로 다 가야 하는 것<br/>(로비, 판정, 랭킹)"]
        lt["최신 화면 한 칸<br/>덮어쓰기<br/>(화면, 보스 상태)"]
        wr["쓰기 스레드<br/>조건 변수로 기다렸다 send"]
    end
    qq & lt --> wr
    IN -->|"사건 넣기"| Q --> GM -->|"보낼 것 맡기기"| OUT
    classDef proc fill:#e8f0fe,stroke:#4a6fd1,color:#111
    classDef ipc fill:#fff4d6,stroke:#c99a06,color:#111
    classDef file fill:#eef7ee,stroke:#3c8d40,color:#111
    classDef core fill:#fde8ef,stroke:#c43b6b,color:#111,font-weight:bold
    classDef bad fill:#fdecea,stroke:#c62828,color:#111
    class acc,rd,sig,fnd,ctl,wd proc
    class Q,qq,lt ipc
    class GM core
```

- **게임 마스터만 게임의 상태를 바꾼다.** 다른 스레드는 일어난 일(접속, 입력, 시그널, 관리 명령)을 사건 큐에 넣고 `eventfd`로 깨우기만 한다. 그래서 게임 상태에는 잠금이 필요 없다.
- **스테이지와 뇌는 따로 도는 프로세스다.** 미니게임이 죽거나 뇌가 멈춰도 서버는 살아 있고, 그 라운드만 무효로 하거나 뇌를 다시 띄운다.
- **시그널은 한 스레드만 받는다.** 스레드를 만들기 전에 모두 막아 두고(`pthread_sigmask`) 전담 스레드가 `sigwaitinfo`로 받는다.

### 3. 한 틱(50ms)이 흐르는 길

```mermaid
sequenceDiagram
    autonumber
    participant K as 커널<br/>(setitimer)
    participant SG as 시그널 스레드
    participant GM as 게임 마스터
    participant ST as 스테이지<br/>프로세스
    participant BR as 뇌 프로세스
    participant WR as 쓰기 스레드
    participant CL as 클라이언트
    CL->>GM: 키 입력 (TCP → 읽기 스레드 → 사건 큐)
    GM->>ST: MSG_INPUT (파이프, 받자마자 넘김)
    K->>SG: SIGALRM (50ms마다)
    SG->>GM: 사건 큐 + eventfd
    GM->>ST: MSG_TICK (파이프)
    Note over ST: 입력 처리 → 뇌의 최근 반응 읽기 → stage_tick(0.05)
    ST->>BR: 이번 틱의 자극 (공유 메모리 + sem_post)
    Note over BR: LIF 계산 0.1ms × 500스텝<br/>(평균 약 5ms)
    BR-->>ST: 반응 (공유 메모리 + sem_post)
    ST->>GM: MSG_FRAME (파이프, RLE 압축 화면)
    GM->>WR: 접속자마다 최신 화면 칸에 넣기
    WR->>CL: TCP send
    Note over CL: 합성 → Sixel 인코딩 → 터미널
```

- 스테이지는 뇌를 기다리지 않는다. 그 틱의 반응이 아직 오지 않았으면 직전 반응을 쓴다. 그래서 뇌가 느려져도 게임은 멈추지 않는다.
- 코드: `core/server.c`의 `game_master`, `on_deadline`, `on_stage_readable`, `core/stage_host.c`, `brain/brain_api.c`, `brain/brain_proc.c`

### 4. 미니게임 프로세스의 일생

```mermaid
flowchart TB
    A["라운드 시작"] --> B["pipe2(O_CLOEXEC) 두 개"]
    B --> C{"fork()"}
    C -->|"자식"| D["시그널 마스크 풀기, SIGPIPE 기본값<br/>prctl(PR_SET_PDEATHSIG): 서버가 죽으면 같이 죽는다<br/>통로 fd 두 개만 exec 뒤에도 남긴다(fcntl)<br/>dup2: 표준 출력과 오류를 로그 파일로"]
    D --> E["execv(stage_이름)"]
    C -->|"부모: 게임 마스터"| F["자식 쪽 파이프 끝 닫기<br/>O_NONBLOCK: 스테이지가 멈춰도 서버는 막히지 않는다"]
    E & F --> G["MSG_INFO: 제목, 규칙, 틱 수"]
    G --> H["틱 루프<br/>MSG_TICK ↔ MSG_FRAME"]
    H -->|"정상"| I["MSG_RESULT → 판정"]
    H -->|"죽음 (kill -9 등)"| J["SIGCHLD → waitpid(WNOHANG)<br/>더 없을 때까지 거둔다"]
    H -->|"2초 동안 답이 없음"| K["kill(SIGKILL)"]
    K --> J
    J --> L["그 라운드만 무효<br/>서버와 다른 참가자는 그대로"]
    classDef proc fill:#e8f0fe,stroke:#4a6fd1,color:#111
    classDef ipc fill:#fff4d6,stroke:#c99a06,color:#111
    classDef file fill:#eef7ee,stroke:#3c8d40,color:#111
    classDef core fill:#fde8ef,stroke:#c43b6b,color:#111,font-weight:bold
    classDef bad fill:#fdecea,stroke:#c62828,color:#111
    class A,E,G,H proc
    class B,F ipc
    class I file
    class J,K,L bad
```

- 검사: `make test-fail`의 1~3번(스테이지를 `kill -9`로 죽이기, `SIGSTOP`으로 멈추기, 뜨자마자 죽기)
- 코드: `core/server.c`의 `stage_spawn`, `reap_children`, `on_deadline`

### 5. 뇌 감시와 복구

```mermaid
stateDiagram-v2
    state "준비 중" as S1
    state "도는 중" as S2
    state "멈춤" as S3
    state "죽음" as S4
    state "다시 띄우기" as S5
    state "가짜 뇌(fast)로 바꿈" as S6
    [*] --> S1: fork + execv(brain_proc)
    S1 --> S2: 첫 심장 박동
    S1 --> S3: 10초 동안 박동 없음
    S2 --> S3: 박동이 1초 동안 그대로
    S3 --> S4: 게임 마스터가 SIGKILL
    S2 --> S4: 스스로 죽음
    S4 --> S5: SIGCHLD → waitpid
    S5 --> S1: 재시작 횟수 +1, 뇌 쪽 칸 비우기
    S5 --> S6: 3번 연달아 실패
    S6 --> S1
    note right of S2
        감시 스레드가 100ms마다
        공유 메모리의 심장 박동 수를 본다
    end note
    note right of S5
        그동안 게임은 직전 반응 값으로 계속 간다
    end note
```

- 검사: `make test`의 fallback 검사(뇌를 죽이면 같은 모델로 다시 띄우기, 자료를 지우고 죽이면 가짜 뇌로 바꾸기)
- 코드: `core/brain_sup.c`, `brain/brain_shm.c`

### 6. 끊겼다 다시 붙기

```mermaid
sequenceDiagram
    participant CL as 클라이언트
    participant RD as 읽기 스레드
    participant GM as 게임 마스터
    CL->>RD: HELLO (이름, 버전)
    RD-->>CL: WELCOME + 세션 토큰 (getrandom, 64비트)
    Note over CL,GM: 게임 진행 중
    CL--xRD: 접속 끊김
    RD->>GM: 끊김 사건
    Note over GM: 자리, 점수, 기회를 10초 동안 남겨 둔다<br/>라운드는 계속 간다
    loop 0.5초 간격, 16번까지
        CL->>RD: 새 TCP 접속 + HELLO(옛 토큰)
    end
    RD->>GM: 접속 사건 (옛 토큰)
    GM-->>CL: 같은 자리를 돌려준다 (점수, 기회, 이번 라운드의 칸 그대로)
    Note over GM: 10초 안에 오지 않으면 나간 것으로 한다(보스전이면 쓰러진 것으로)
```

- 검사: `make test`의 rejoin 검사(`tests/rejoin.sh`)
- 코드: `core/server.c`의 `on_join`, `on_leave`, `away_check`, `core/client.c`의 `rejoin`

### 7. 화면이 터미널에 닿기까지

```mermaid
flowchart TB
    subgraph SVS["⚙️ 서버 컴퓨터"]
        direction LR
        A["🎲 스테이지 프로세스<br/>stage_draw: 칸마다 색 번호 격자"] -->|"RLE 압축, 파이프"| B["게임 마스터<br/>접속자마다 최신 화면 한 칸<br/>(느린 접속자는 최신 것만)"]
        BS["보스 계산 (게임 마스터 안)<br/>초당 20번: 위치, 방향, 체력"] -->|"MSG_BOSS"| B
        B --> W["접속자마다 쓰기 스레드<br/>send"]
    end
    subgraph CLS["💻 클라이언트"]
        direction LR
        C["수신 스레드<br/>풀어서 상태에 저장<br/>(mutex)"] --> D["렌더 스레드<br/>합성: 초파리, 나, 다른 참가자, 뇌 지도<br/>보스전은 레이캐스팅 3D"]
        D --> E["그리기 일꾼 스레드들<br/>줄 단위로 나눠 그린다"]
        E --> F["Sixel 인코딩<br/>지난 장과 달라진 띠만"]
        F --> G["내보내기 스레드<br/>write → 터미널"]
    end
    SVS ==>|"TCP"| CLS
    classDef proc fill:#e8f0fe,stroke:#4a6fd1,color:#111
    classDef ipc fill:#fff4d6,stroke:#c99a06,color:#111
    classDef file fill:#eef7ee,stroke:#3c8d40,color:#111
    classDef core fill:#fde8ef,stroke:#c43b6b,color:#111,font-weight:bold
    classDef bad fill:#fdecea,stroke:#c62828,color:#111
    class A,B,BS,W,C,D,E,G proc
    class F ipc
```

- 코드: `core/frame.c`(RLE), `core/server.c`의 `conn_post`, `writer_main`, `core/client.c`의 `recv_main`, `run_screen`, `writer_main`, `ui/par.c`, `ui/sixel.c`

### 8. 랭킹 파일 저장

```mermaid
flowchart TB
    A["판이 끝남"] --> B["open(O_APPEND) + flock(LOCK_EX)<br/>시간 한도를 두고 잠금을 기다린다"]
    B --> C["이번 판의 기록 줄을 끝에 붙여 write"]
    C --> D{"fsync<br/>성공?"}
    D -->|아니오| F["ftruncate로 원래 길이로 되돌림<br/>앞의 기록은 그대로 남는다"]
    D -->|예| E{"파일이<br/>커졌나?"}
    E -->|예| G["정리본을 임시 파일에 쓰고 fsync<br/>rename으로 한 번에 바꿔치기<br/>폴더도 fsync"]
    E -->|아니오| H["끝 (잠금 풀림)"]
    G --> H
    classDef proc fill:#e8f0fe,stroke:#4a6fd1,color:#111
    classDef ipc fill:#fff4d6,stroke:#c99a06,color:#111
    classDef file fill:#eef7ee,stroke:#3c8d40,color:#111
    classDef core fill:#fde8ef,stroke:#c43b6b,color:#111,font-weight:bold
    classDef bad fill:#fdecea,stroke:#c62828,color:#111
    class B,C proc
    class G ipc
    class F bad
    class H file
```

- 검사: `tests/test_ranking.c`(`make test`)
- 코드: `core/ranking.c`의 `ranking_append`, `compact`, `open_locked`

## 🔧 시스템 프로그래밍 요소

`make syscalls`가 센 **시스템 콜 58종**을 분류하면 다음과 같다.

| 분류 | 시스템 콜 (커널 이름. 괄호는 코드에서 부르는 libc 함수) |
|---|---|
| 프로세스 | `fork` `execve`(`execv`) `wait4`(`waitpid`) `kill` `setsid` `prctl` `getpid` `getppid` `umask` |
| 프로세스 간 통신 | `pipe2` `dup2` `mknodat`(`mkfifo`) `eventfd` `mmap` `munmap` `ftruncate` `openat`(`shm_open`) `unlink`(`shm_unlink`) |
| 시그널과 타이머 | `rt_sigaction`(`sigaction`) `rt_sigprocmask`(`pthread_sigmask`) `rt_sigtimedwait`(`sigwaitinfo`) `tgkill`(`raise`) `setitimer` `alarm` `nanosleep` `clock_gettime` `time` `sched_yield` |
| 네트워크 | `socket` `bind` `listen` `accept4` `connect` `setsockopt` `getsockopt` `sendto` `recvfrom` `shutdown` `poll` |
| 파일 | `open` `read` `write` `close` `lseek` `fstat` `stat` `access` `fsync` `rename` `flock` `mkdir` `readlink` `getcwd` |
| 터미널과 장치 | `ioctl`(`tcgetattr` `tcsetattr` `isatty`, `TIOCGWINSZ`, `EVIOCGNAME`) |
| 자원 | `getrusage` `setpriority` `getrandom` |

스레드와 동기화는 pthread(`pthread_create` `pthread_join` `pthread_detach`, mutex, 조건 변수의 `wait` `timedwait` `signal` `broadcast`), POSIX 세마포어(`sem_init` `sem_post` `sem_clockwait` `sem_getvalue`), 원자 연산으로 만든 seqlock을 쓴다.

**기능별로 쓴 것**

| 기능 | 내용 | 쓴 것 |
|---|---|---|
| 다중 접속 로비 | 3명까지 참가, 그 뒤는 관전. 접속마다 읽기·쓰기 스레드 | `socket` `bind` `listen` `accept4` `setsockopt`, pthread, mutex, 조건 변수, `poll`, `eventfd` |
| 라운드 진행 | 미니게임 하나가 프로세스 하나다. 서버가 띄우고 파이프로 틱과 입력을 주고 화면을 받는다 | `fork` `execv` `pipe` `fcntl(O_NONBLOCK)` `waitpid` `kill`, `SIGCHLD`, 주기 타이머 `setitimer`와 `SIGALRM`, 시그널 전담 스레드(`sigwaitinfo`) |
| 초파리 뇌와의 대결 | 뇌는 따로 도는 프로세스다. 자극과 반응을 공유 메모리로 주고받는다 | `shm_open` `mmap` `ftruncate`, 세마포어, seqlock(원자 연산) |
| 장애 복구 | 뇌가 멈추거나 죽으면 감시 스레드가 알아채 다시 띄우고, 계속 실패하면 가짜 뇌로 바꾼다. 스테이지가 죽으면 그 라운드만 무효로 한다 | 감시 스레드, `kill`, `waitpid`, 시간 한도가 있는 세마포어 대기 |
| 보스전 2페이즈 | 보스전 도중에 서버가 스테이지 프로세스(`stage_run`)를 띄워 미니게임 한 라운드처럼 돌리고, 그 판정으로 보스전의 승패를 정한다. 띄우지 못하거나 도중에 죽으면 보스전(1페이즈)으로 돌아가 끝까지 간다(`tests/phase2.sh`) | `fork` `execv` `pipe`, `waitpid`, `kill`, `SIGCHLD` |
| 3D 보스전 | 클라이언트는 수신, 입력, 그리기 스레드와 터미널에 내보내는 스레드로 나뉜다. 픽셀 그림은 줄 단위로 잘라 일꾼 스레드들이 같이 그린다. 벽은 레이캐스팅(광선 쏘기)으로 그리고 터미널에 픽셀 그림(Sixel)이나 글자 칸으로 내보낸다 | pthread, mutex, `termios` 원시 입력, `ioctl(TIOCGWINSZ)`, `SIGWINCH`, `poll` |
| 랭킹 저장 | 여러 서버가 같은 파일에 써도 깨지지 않고, 전원이 나가도 남는다 | `open(O_APPEND)` `write` `fsync` `rename` `flock` `fstat` `ftruncate` |
| 관전 | 늦게 온 사람은 관전자로 들어와 누구의 화면이든 본다 | 접속자별 보내기 큐(느린 접속자는 최신 화면만) |
| 재접속 | 게임 도중에 끊겨도 10초 안에 다시 붙으면 점수와 기회를 이어받는다 | 세션 토큰(`getrandom`), 소켓 바꿔 끼우기 |
| 서버 찾기 | 주소를 몰라도 같은 망의 서버를 찾는다 | UDP 소켓, 브로드캐스트(`SO_BROADCAST`), `sendto` `recvfrom` |
| 관리 창구 | 다른 터미널에서 `echo boss > /tmp/ssp_ctl_4620`처럼 서버를 다룬다(`status` `boss` `lobby` `quit`) | named pipe(FIFO) `mkfifo` |
| 데몬 | `server --daemon`은 터미널에서 떨어져 뒤에서 돈다 | `fork` 두 번, `setsid`, `umask`, `dup2`, pid 파일 잠금, `syslog` |
| 자원 사용량 | 판이 끝나면 쓴 CPU 시간과 메모리를 로그에 찍는다. `--nice`로 우선순위를 낮춘다 | `getrusage` `setpriority` |
| 병렬 자가 대전 훈련 | `make boss-train`이 CPU 수만큼 프로세스를 띄워 보스전의 수치를 봇과의 대전으로 맞춘다 | `fork`, 파이프, `mmap(MAP_SHARED)`, `waitpid(WNOHANG)`, `sysconf` |
| 마우스 장치 | `client --mouse-dev=/dev/input/eventN`은 마우스의 움직임을 장치 파일에서 직접 읽는다(리눅스로 부팅한 컴퓨터) | `/dev/input`의 `struct input_event`, `ioctl(EVIOCGNAME)` |
| 에어팟 (머리 움직임) | `client --airpods=블루투스주소`는 에어팟 프로의 움직임 센서를 블루투스 소켓으로 직접 읽어, 고개를 돌린 만큼 보스전의 시선을 돌린다. 블루투스 라이브러리 없이 커널의 소켓만 쓴다. **실물로는 아직 확인하지 못했다**(패킷 구성과 계산은 검사로 확인) | `socket(AF_BLUETOOTH, SOCK_SEQPACKET, L2CAP)`, `setsockopt`(암호화 수준, 받는 크기 한도, 접속 한도 시간), `connect`, `poll` |

**코드에서 찾는 곳**

| 무엇 | 파일과 함수 |
|---|---|
| 접속 받기, 접속마다의 읽기와 쓰기 | `core/server.c`의 `accept_main`, `reader_main`, `writer_main` |
| 사건 큐와 게임 마스터 | `core/server.c`의 `ev_push`, `game_master` |
| 시그널 전담 스레드, 주기 타이머 | `core/server.c`의 `signal_main`, `tick_by_timer`, `main`의 `setitimer` |
| 스테이지 프로세스 띄우기와 파이프 | `core/server.c`의 `stage_spawn`, 스테이지 쪽은 `core/stage_host.c`, `core/host_pipe.c` |
| 뇌 프로세스 띄우기, 감시, 다시 띄우기 | `core/brain_sup.c` |
| 공유 메모리와 세마포어, seqlock | `brain/brain_shm.c`, `brain/brain_shm.h` |
| 뉴런 발화 계산 | `brain/lif.c` |
| 랭킹 파일 (잠금, fsync, rename) | `core/ranking.c`의 `ranking_append`, `compact`, `open_locked` |
| 터미널 원시 입력, 창 크기 (SIGWINCH) | `ui/term.c` |
| 클라이언트의 스레드 | `core/client.c`의 `recv_main`(수신), `input_main`(입력), `run_screen`(그리기), `writer_main`(터미널에 내보내기), `ui/par.c`의 `par_for`(그리기를 나눠 하는 일꾼들) |
| 재접속 | `core/server.c`의 `on_join`, `away_check`, `core/client.c`의 `rejoin` |
| 서버 찾기 (UDP) | `core/server.c`의 `find_main`, `core/client.c`의 `find_server` |
| 관리 창구 (FIFO), 데몬, 자원 사용량 | `core/server.c`의 `ctl_main`, `daemonize`, `log_rusage` |
| 병렬 훈련 | `tools/bossbot.c`의 `train` |
| 마우스 장치 | `core/client.c`의 `mouse_open`, `mouse_read` |
| 에어팟 | `ui/airpods.c`(통로 열기, 패킷, 고개가 돈 각도), `core/client.c`의 `pods_open`, `pods_read`, 검사는 `tests/test_airpods.c` |
| 보스전의 규칙, 초파리의 몸 | `boss/boss.c`, `boss/body.c` |

고장 상황은 `make test-fail`이 일부러 만들어 본다(스테이지 죽이기와 멈추기, 접속 끊기, 잘못된 메시지, 서버 죽이고 다시 띄우기, 사람이 모두 더 뛰지 않게 됐을 때 남은 시간 빨리 감기 등 11가지). 뇌 죽이기와 멈추기, 가짜 뇌로 바뀌기는 `make test`가 본다.

## 🧠 초파리 뇌

- 초파리의 뇌는 공개된 실제 배선 자료(FlyWire v783, 뉴런 138,639개, 연결 약 1,509만 개) 위에서 논문의 식으로 발화를 계산한다. 코드는 전부 직접 썼고, 공개 자료에서는 데이터와 논문의 식만 가져왔다(출처는 아래).

- **뇌:** 실제 초파리 뇌의 배선 위에서 뉴런 하나하나의 발화를 0.1ms 간격으로 계산한다. 게임은 장면을 감각 뉴런의 자극으로 바꿔 넣고(다가오는 것, 보이는 물체, 맛), 몸으로 내려가는 명령 뉴런의 발화를 읽어 초파리를 움직인다. 언제 뛰어오를지, 어느 쪽으로 걸을지, 먹을지, 날면서 어느 쪽으로 꺾을지, 언제 벽에 내려앉을지를 뇌가 정한다.
- **몸:** 뇌 자료에는 몸의 신경계가 없다. 다리 여섯의 걸음은 공개된 초파리 몸 모형 연구의 식으로 만든 생성기가 내고, 딛는 다리가 용수철로 몸을 민다.
- **한계:** 날갯짓과 공기의 힘은 계산하지 않는다. 돌진 같은 보스의 공격은 게임 규칙이다. 무엇을 잰 값으로 넣었고 무엇이 가정인지는 [`docs/brain-notes.md`](docs/brain-notes.md)에 항목마다 적었다.

### 뇌가 도는 길

```mermaid
flowchart LR
    subgraph PREP["make brain-data (처음 한 번)"]
        direction TB
        D1[("Shiu 외 2024 자료<br/>Connectivity_783.parquet<br/>Completeness_783.csv")]
        D2[("Schlegel 외 2024<br/>annotations.tsv (세포 유형)")]
        CV["tools/brain_convert.py"]
        BIN[("data/brain.bin<br/>뉴런 138,639개<br/>연결 15,091,983개")]
        D1 & D2 --> CV --> BIN
    end
    subgraph RUN["게임 중: 틱(50ms)마다"]
        direction TB
        S["장면<br/>다가오는 것, 보이는 물체, 맛"]
        IN["감각 뉴런에 자극<br/>LC4, LPLC2, LC9, LPLC4, 맛 뉴런"]
        LIF["brain/lif.c<br/>LIF 뉴런 계산<br/>0.1ms × 500스텝"]
        OUT["명령 뉴런의 발화 읽기<br/>DNp01, DNp09, DNa02, MDN, MN9, DNp06, DNp07"]
        ACT["초파리 행동<br/>도약, 걷기, 회전, 후진, 먹기, 회피, 착지"]
        S --> IN --> LIF --> OUT --> ACT
    end
    BIN -->|mmap| LIF
    classDef proc fill:#e8f0fe,stroke:#4a6fd1,color:#111
    classDef ipc fill:#fff4d6,stroke:#c99a06,color:#111
    classDef file fill:#eef7ee,stroke:#3c8d40,color:#111
    classDef core fill:#fde8ef,stroke:#c43b6b,color:#111,font-weight:bold
    classDef bad fill:#fdecea,stroke:#c62828,color:#111
    class D1,D2,BIN file
    class CV,S,IN,OUT,ACT proc
    class LIF core
```

### 뇌가 장식이 아니라는 근거

**배선을 섞으면 초파리가 반응하지 않는다.** 같은 시뮬레이터에 배선만 섞은 뇌를 넣어 비교했다(`make brain-compare`). 뉴런 수, 연결 수, 뉴런마다의 연결 수, 세기와 부호는 그대로 두고 "어느 뉴런으로 가는가"만 뒤섞었다.

| | 진짜 배선 | 섞은 배선 |
|---|---|---|
| 왼쪽에서 다가옴: 도약 뉴런 / 오른쪽 회전 뉴런의 발화(초당) | 195 / 15 | 0 / 0 |
| 양쪽에서 다가옴: 후진 뉴런 | 24.4 | 0 |
| 단맛: 먹기 뉴런 | 66 | 0 |
| 예제 게임에서 초파리의 점수(씨앗 10개, 120점 만점) | 101 ± 12 | 27 ± 17 |

- 섞은 뇌의 초파리는 한 번도 움직이지 않았다. 27점은 가만히 서 있을 때의 점수다.
- 말할 수 있는 것은 "반응이 뉴런 모델이 아니라 배선에서 나온다"까지다. 연결의 75%만 섞은 뇌는 여전히 99점을 냈으므로 "배선 하나하나가 정확해야 한다"고는 말할 수 없다.

**실시간으로 돈다.** 발표 구성(발표용 빌드, 진짜 뇌, 참가자 3명과 관전자 1명, 8코어 컴퓨터 한 대)에서 11월 29일에 다시 잰 값이다(미니게임 2라운드와 보스전 30초).

| 잰 것 | 값 |
|---|---|
| 뇌의 한 틱 계산(게임 시간 50ms 분량) | 미니게임 평균 4.5~5.2ms, 최대 15ms. 보스전 평균 4.6ms, 최대 20ms. 늦거나 건너뛴 틱 0 |
| 화면이 접속자에게 도착한 수 | 미니게임 400장 중 399~400장, 보스전 600장 중 600장 |
| CPU | 뇌 7.4%, 서버 0.8%, 클라이언트 0.6% |
| 메모리 | 뇌 92MB, 나머지는 각각 2.5~3.5MB |

- 재지 못한 것: 접속자가 모두 같은 컴퓨터에 있었으므로 통신 지연은 재지 않았다.
- 실험 기록과 그 밖의 결과(맛 뉴런을 하나씩 켠 결과, 폭주 상태, 상수를 바꿔도 반응이 유지되는가)는 [`docs/brain-notes.md`](docs/brain-notes.md)에 있다.

### 인용한 연구와 쓴 방법

**원칙.** 공개된 것에서 가져온 것은 데이터 파일과, 논문에 실린 식과 수치뿐이다. 코드는 전부 직접 썼다. 논문에 없는 값을 정해야 할 때는 가정이라고 적었고, 게임을 위해 바꾼 값은 바꿨다고 적었다(항목별 기록은 [`docs/brain-notes.md`](docs/brain-notes.md)).

### 1. 뇌의 배선 (데이터)

| 받은 파일 | 출처 | 들어 있는 것 | 어떻게 썼나 |
|---|---|---|---|
| `Connectivity_783.parquet`, `Completeness_783.csv` | [Shiu 외 2024](https://doi.org/10.1038/s41586-024-07763-9)가 공개한 [자료 파일](https://github.com/philshiu/Drosophila_brain_model). FlyWire v783 배선([Dorkenwald 외 2024](https://doi.org/10.1038/s41586-024-07558-y))에서 만든 것이다 | 뉴런 138,639개의 목록, 뉴런 쌍마다의 시냅스 수와 부호(흥분, 억제) | `tools/brain_convert.py`가 읽어서 우리 형식(`data/brain.bin`: 보내는 뉴런별로 묶은 연결 표)으로 바꾼다. 그 저장소의 코드는 쓰지 않았고 자료 파일만 받는다 |
| `annotations.tsv` | [Schlegel 외 2024](https://doi.org/10.1038/s41586-024-07686-5)의 [세포 유형 표](https://github.com/flyconnectome/flywire_annotations) | 뉴런마다의 세포 유형 이름, 좌우, 종류(감각, 하행, 운동), 위치 | 게임이 쓰는 뉴런 집단을 이름으로 고른다(`tools/brain_convert.py`의 `GROUPS`). 화면의 뇌 지도에 뉴런의 위치를 쓴다 |

자료는 `make brain-data`가 받아서 준비하며 저장소에는 넣지 않았다.

### 2. 뉴런의 발화 계산

[Shiu 외 2024, Nature 634:210](https://doi.org/10.1038/s41586-024-07763-9) "A Drosophila computational brain model reveals sensorimotor processing"

- **논문의 내용:** 뇌 전체의 배선 위에서 뉴런을 가장 단순한 모델(새는 적분 발화 뉴런)로 계산해도, 단맛 감각 뉴런을 켜면 주둥이를 내미는 운동 뉴런이 켜지는 것처럼 실제 실험과 맞는 반응이 나온다는 것을 보였다. 시냅스의 세기는 시냅스 수에 비례하고 부호는 신경 전달 물질로 정한다.
- **가져온 것:** 식과 상수. 막 시간 상수 20ms, 시냅스 시간 상수 5ms, 문턱 -45mV, 휴지 전위 -52mV, 발화 뒤 쉬는 시간 2.2ms, 전달 지연 1.8ms, 시냅스 하나의 세기 0.275mV.
- **우리가 한 것:** `brain/lif.c`에 C로 직접 구현했다. 게임의 한 틱(50ms)을 실시간으로 계산해야 해서 계산 방법은 새로 짰다.
  - 0.1ms 한 스텝을 미분방정식의 정확한 해로 진행한다(작은 걸음의 근사가 아니다).
  - 입력이 없어 가만히 있는 뉴런은 건너뛴다. 대부분의 뉴런은 대부분의 시간에 쉬고 있어서 계산량이 크게 준다.
  - 발화가 1.8ms 뒤에 전달되도록 스텝별 발화 목록을 고리 모양으로 들고 있다.
- **확인한 것:** 논문의 결과가 우리 구현에서도 나오는지 봤다. 단맛 뉴런을 켜면 먹기 운동 뉴런(MN9)이 발화하고, 쓴맛을 같이 주면 줄어든다(`make brain-table BRAIN=real`, 기록은 brain-notes 1절).
- **논문에 없는 문제와 대처:** 어떤 자극(냄새, 센 짠맛)에서는 뇌 전체가 스스로 계속 발화하는 상태에 빠진다. 그런 틱이 나오면 뇌를 처음 상태로 되돌리고, 그 자극은 게임에서 쓰지 않는다(brain-notes 2절).

### 3. 어떤 뉴런을 무엇으로 썼나

게임은 장면을 왼쪽 열의 감각 뉴런 자극으로 바꿔 넣고, 가운데 열의 뉴런이 발화하는 정도를 읽어 초파리를 움직인다.

| 행동 | 넣는 자극 (감각 뉴런) | 읽는 뉴런 | 근거로 삼은 연구 | 게임에서 |
|---|---|---|---|---|
| 뛰어올라 달아나기 | 다가오는 것을 보는 시각 뉴런 LC4, LPLC2 | 거대 섬유 뉴런 DNp01 | [von Reyn 외 2014](https://doi.org/10.1038/nn.3741): 거대 섬유는 문턱이 높고, 발화하면 하던 행동을 끊고 빠른 도약을 일으킨다 | 발화 정도가 기준을 넘으면 돌진 중이어도 뛰어오른다. 사람이 빨리 다가올수록 자극이 세고, 살금살금 다가가면 넘지 않는다 |
| 도약의 방향과 빠르기 | | | [Card와 Dickinson 2008a](https://doi.org/10.1016/j.cub.2008.07.094): 다가오는 것의 반대쪽으로 뛴다. [2008b](https://doi.org/10.1242/jeb.012682): 달아나는 도약은 초당 0.48m | 그 순간 뇌의 방향 출력을 합쳐 반대쪽으로 뛴다. 빠르기는 잰 값에 게임용 배율을 곱했다 |
| 앞으로 걷기 | 물체를 보는 시각 뉴런 LC9 | 걷기 명령 뉴런 DNp09 | [Bidaye 외 2020](https://doi.org/10.1016/j.neuron.2020.07.032): 이 뉴런을 켜면 앞으로 걸으며 켠 쪽으로 휜다 | 보이는 사람과 먹이를 자극으로 준다. LC9을 고른 것은 논문이 아니라 배선에서 직접 센 결과다(DNp09로 들어오는 연결이 가장 많은 유형) |
| 방향 전환 | | 방향 전환 명령 뉴런 DNa02 | [Rayshubskiy 외 2025](https://doi.org/10.7554/eLife.102230)(2024년 사전 공개): 좌우 DNa02의 차이가 도는 정도를 정한다 | 좌우 발화의 차이가 도는 빠르기다 |
| 뒤로 걷기 | 양쪽에서 다가옴 | 후진 명령 뉴런 MDN | [Bidaye 외 2014](https://doi.org/10.1126/science.1249964): 이 뉴런을 켜면 뒤로 걷는다 | 앞에서 다가오면 뒤로 물러나거나 뒤로 뛴다 |
| 먹기 | 단맛, 쓴맛, 물, 짠맛 감각 뉴런 | 주둥이를 내미는 운동 뉴런 MN9 | [Shiu 외 2024](https://doi.org/10.1038/s41586-024-07763-9): 단맛은 켜고 쓴맛은 끈다 | 먹이에 닿으면 단맛 자극을 주고, 발화하면 먹는다. 먹는 중에도 빨리 다가가면 도약 회로가 먼저 켜진다 |
| 날면서 피해 꺾기 | LC4, LPLC2 (위와 같은 입력) | 명령 뉴런 DNp06 | [Kim 외 2023](https://doi.org/10.1016/j.cub.2022.12.014): LPLC2와 DNp06이 비행 중 회피 회전을 일으킨다 | 떠 있는 동안 좌우 발화의 차이만큼 날아가는 방향이 돈다 |
| 내려앉기 | 시각 뉴런 LPLC4 | 착지 명령 뉴런 DNp07 | [Ache 외 2019](https://doi.org/10.1038/s41593-019-0413-4): 이 뉴런을 켜면 날던 초파리가 다리 여섯을 뻗고, 끄면 착지가 준다. 날 때만 반응한다 | 날아가는 쪽의 벽을 자극으로 주고, 발화하면 다리를 뻗고 그 벽에 붙는다. LPLC4를 고른 것은 배선에서 센 결과이고, 그 뉴런이 실제로 무엇을 보는지는 확인된 것이 없어 가정이다 |

**뇌에서 본 모습**

| | |
|---|---|
| <img src="docs/img/brain_escape.png" width="420"><br>**뛰어올라 달아나기**<br>왼쪽 눈의 LC4, LPLC2에 자극. 양쪽 거대 섬유 뉴런(DNp01)을 읽는다 | <img src="docs/img/brain_airturn.png" width="420"><br>**날면서 피해 꺾기**<br>같은 자극. 좌우의 DNp06을 읽는다. 자극의 반대쪽이 켜진다 |
| <img src="docs/img/brain_walk.png" width="420"><br>**앞으로 걷기**<br>왼쪽 눈의 LC9에 자극. 왼쪽 걷기 명령 뉴런(DNp09)을 읽는다 | <img src="docs/img/brain_steer.png" width="420"><br>**방향 전환**<br>같은 자극. 왼쪽 방향 전환 뉴런(DNa02)을 읽는다 |
| <img src="docs/img/brain_backward.png" width="420"><br>**뒤로 걷기**<br>양쪽 눈의 LC4, LPLC2에 자극. 후진 명령 뉴런(MDN)을 읽는다 | <img src="docs/img/brain_land.png" width="420"><br>**내려앉기**<br>양쪽 눈의 LPLC4에 자극. 착지 명령 뉴런(DNp07)을 읽는다 |
| <img src="docs/img/brain_feed.png" width="420"><br>**먹기**<br>단맛 감각 뉴런에 자극. 주둥이를 내미는 운동 뉴런(MN9)을 읽는다 |  |

**그림 읽는 법.** 앞에서 본 뇌다. 회색 점은 뉴런 138,639개의 위치, 하늘색은 자극을 넣은 감각 뉴런, 주황은 그 자극을 0.5초 넣는 동안 우리 모형에서 실제로 발화한 뉴런(많이 발화할수록 밝다), 빨간 동그라미는 반응을 읽는 뉴런이다. 그림은 가져온 것이 아니라 뉴런의 위치 자료와 모형의 발화 기록으로 직접 찍었다(`make brain-figs`). 자극은 한쪽(그림의 왼쪽)에만 넣은 것이 많아서 한쪽이 밝다. 뒤로 걷기와 내려앉기는 양쪽에 넣었다.

뉴런을 고른 뒤에는 모형에서 실제로 발화하는지를 재서 확인했다(예: 한쪽에서 다가오면 반대쪽 DNp06만 초당 32~97번 발화). 자료 때문에 쓰지 못한 뉴런도 있다. 비행 중 회피의 중심이라는 DNp03은 이 자료에서 오른쪽 뉴런의 입력이 왼쪽의 5%뿐이라 발화하지 않는다.

### 4. 몸의 수치와 걸음

| 쓴 것 | 연구 | 논문의 내용 | 어떻게 썼나 |
|---|---|---|---|
| 걷는 빠르기 | [Mendes 외 2013](https://doi.org/10.7554/eLife.00231) | 자유롭게 걷는 초파리는 초당 7.2~44.7mm로 걷고 28mm가 가장 흔하다 | 걷기 명령이 1일 때 28mm, 달아날 때 44.7mm. 몸길이를 기준으로 게임의 칸으로 바꾸고, 사람이 따라갈 수 있게 전체에 배율을 곱했다 |
| 도는 빠르기 | [Geurten 외 2014](https://doi.org/10.3389/fnbeh.2014.00365) | 걷는 초파리는 짧고 빠른 회전으로 방향을 바꾼다. 한 번에 15도쯤을 0.09초쯤에 돌고, 급회전으로 보는 기준이 초당 200도다 | 방향 전환 명령이 1일 때 초당 200도 |
| 다리 여섯의 걸음 | [Wang-Chen 외 2024](https://doi.org/10.1038/s41592-024-02497-y) (NeuroMechFly v2) | 다리마다 진동자를 두고 서로 맞물려 세 다리씩 번갈아 딛는 걸음을 만든다. 뇌의 좌우 두 명령이 보폭과 방향을 정한다 | 진동자의 식, 맞물리는 세기(10), 따라가는 빠르기(20), 발을 드는 구간(앞 2.37, 가운데 2.23, 뒤 1.95 라디안)을 가져와 `boss/body.c`에 직접 구현했다. 그 모형의 코드와 물리 엔진은 쓰지 않았다 |
| 비행 중 급회전 | [Muijres 외 2015](https://doi.org/10.1242/jeb.114280) | 급회전은 몸을 옆으로 기울여 도는 회전이고, 0.05초쯤에 90도쯤 돈다 | 꺾을 때 도는 쪽으로 몸을 기울여 그린다. 도는 빠르기는 초당 1000도에 게임용 배율을 곱했다 |

**그 연구들과 다른 점**

- 걸음의 빈도는 실제(초당 12걸음)보다 낮췄다(4.5). 초당 20장인 화면에서 걸음이 보이게 하려는 것이다.
- 몸의 힘 계산은 평면 위의 몸 하나와 용수철 다리 여섯으로 줄였다. 관절, 근육, 날갯짓, 공기의 힘은 없다.
- 실제로는 비행 중 회피 뉴런과 착지 뉴런이 날 때만 반응한다. 이 뇌 모델은 날고 있는지를 모르므로, 떠 있을 때만 그 뉴런을 읽는 것은 게임 쪽이 한다.
- 돌진, 날갯짓으로 밀어내기, 가장 오래 떠 있는 시간 같은 것은 연구가 아니라 게임 규칙이다.

## 📝 프로포절에서 바뀐 점

프로포절(11월 10일)에서는 "여럿이 하는 터미널 파티 게임"을 만들겠다고 했다. 주제와 뼈대(로비, 프로세스로 떼어 낸 미니게임, 랭킹, 재접속)는 그대로이고, **겨루는 상대를 사람끼리에서 초파리 뇌 시뮬레이터로 바꾼 것**이 가장 큰 변화다. 나머지 변화는 대부분 여기서 따라 나왔다.

- 계획대로 한 것: 다중 접속 로비, `fork`와 `execv`로 띄운 미니게임 프로세스(죽거나 멈추면 그 라운드만 무효), 서버를 다시 띄워도 남는 역대 10위 랭킹, 세션 토큰으로 점수를 이어받는 재접속, `SO_REUSEADDR`와 `TCP_NODELAY`, 터미널 raw 모드, 시그널 전담 스레드. 프로포절에서 약속한 "게임을 `kill -9`로 죽여도 파티가 이어지는 것"은 `make test-fail`의 1번이 확인한다.
- 계획에 없었는데 넣은 것: 초파리 뇌 프로세스와 감시·재시작·가짜 뇌 전환, 3D 보스전과 2페이즈, 관전, 같은 망의 서버 찾기(UDP), 관리 창구(FIFO), 데몬, 타이머 틱, 병렬 자가 대전 훈련. 서버의 스레드는 다섯 종류에서 여덟 종류가 됐다.
- 넣지 못한 것과 까닭: 한글 채팅, 지연 보정 판정, USB 게임패드(아래 표).

**항목별 비교**

| 프로포절의 계획 | 실제로 만든 것 | 바꾼 이유 |
|---|---|---|
| 사람끼리 겨루는 미니게임 6개(두더지 잡기, 치킨 게임, 줄다리기, A/B 밸런스, 동시 박수, 카드 암기) | 초파리와 겨루는 미니게임 6개(돌 피하기, 파리채 피하기, 거미줄 탈출, 음식 골라 먹기, 플래핑 플라이, 보트 탈출)와 3D 보스전, 보스전 2페이즈 | 게임 주제는 흔해서 세부 기능과 구현 방식에서 차이를 내야 했다. 실제 배선으로 계산한 뇌를 상대로 두면 따로 도는 계산 프로세스, 공유 메모리, 감시와 재시작처럼 수업 내용을 쓸 자리가 늘어난다. 게임은 뇌에 실제로 있는 반응(다가오면 달아남, 단맛에 먹음, 물체로 걸어감)을 쓰는 것으로 다시 골랐다 |
| 최대 8명 | 참가 3명, 그 뒤로 들어오면 관전(접속은 16개까지) | 화면을 초파리, 나, 다른 참가자로 나눠 한 터미널에 같이 그린다. 3명을 넘으면 칸이 너무 작아진다 |
| 30초 게임, 개인전·팀전·협동전 점수 | 20초 게임 4라운드. 라운드마다 초파리의 점수와 견줘 낮으면 기회(3개)가 하나 줄어든다. 협동은 보트 탈출과 보스전 | 상대가 초파리가 되면서 팀끼리 겨루는 방식이 필요 없어졌다. 짧은 게임이 빠르게 이어지는 쪽이 파티 게임에 맞았다 |
| 판정은 접속자마다 지연(RTT)을 재서 보정 | 넣지 않음. 서버가 50ms 틱마다 받은 입력으로 계산한다 | "누가 먼저 눌렀나"를 가리는 게임이 없어졌다. 점수는 각자 초파리와 견준다 |
| 화면은 공유 메모리, 입력과 결과는 파이프 | 스테이지와 서버 사이는 화면까지 모두 파이프. 공유 메모리와 seqlock은 뇌 프로세스와 주고받는 자극·반응에 쓴다 | 화면은 차례대로 한 장씩 보내면 되어 파이프로 충분했다(400장 가운데 399~400장 도착). 매 틱 최신 값만 필요한 쪽은 뇌였다 |
| USB 게임패드(`/dev/input`)를 꽂으면 참가 | 마우스 장치를 `/dev/input/eventN`에서 직접 읽어 보스전의 시선으로 쓰고, 에어팟의 머리 움직임을 블루투스 소켓으로 읽는 코드를 넣었다(에어팟은 실물로 확인하지 못했다) | 3D 보스전에 필요한 것은 버튼이 아니라 시선이었다. 장치 파일을 직접 읽는다는 점은 같다 |
| 한글 채팅 | 넣지 않음 | 뇌와 보스전에 시간을 썼다. 한글은 이름과 화면의 글자(픽셀로 그리는 글꼴)에만 쓴다 |
| 랭킹은 매번 임시 파일에 쓰고 `rename` | 평소에는 잠그고(`flock`) 끝에 붙인 뒤 `fsync`. 파일이 커져 줄일 때만 임시 파일과 `rename` | 붙여 쓰기는 도중에 꺼져도 앞의 기록이 그대로 남고, 실패하면 원래 길이로 되돌리면 된다 |
| 시그널 스레드가 종료 때 점수를 저장 | 시그널 스레드(`sigwaitinfo`)는 자식의 종료, 틱의 박자, 끝내기를 받아 게임 마스터에게 넘긴다. 점수는 판이 끝날 때 저장한다 | 순위는 끝난 판의 점수로 매기므로 저장할 것이 판이 끝날 때 생긴다 |
| `flock`으로 서버가 두 개 뜨는 것을 막음 | 같은 포트는 `bind`가 막는다. `flock`은 랭킹 파일과 데몬의 pid 파일에 쓴다 | 서버를 포트마다 하나씩 띄울 수 있게 했다 |
| 폴더에 넣으면 게임이 자동으로 추가 | 빌드는 `stages/` 아래 폴더를 자동으로 잡는다. 판에 나올 게임은 `--order`로 정한다 | 시연에서 순서를 정하거나 덜 된 게임을 뺄 수 있어야 했다 |

## 📁 폴더와 문서

| 폴더 | 내용 |
|---|---|
| `core/` | 서버, 클라이언트, 스테이지를 띄우는 코드, 랭킹, 뇌 프로세스 감시 |
| `brain/` | 뇌 시뮬레이터와 뇌 프로세스, 공유 메모리 |
| `boss/` | 보스전의 계산(규칙, 초파리의 몸)과 3D 그리기 |
| `ui/` | 터미널, 입력, 글자와 그림, 화면 내보내기 |
| `stages/` | 미니게임. 폴더 하나가 게임 하나다 |
| `include/` | 미니게임이 쓰는 헤더 네 개와 통신 규격 |
| `tools/` | 뇌 자료 준비, 뇌 탐침과 반응 표, 문서의 뇌 그림, 보스전 봇과 훈련, 터미널 속도 측정, 스테이지 검사, 글꼴 변환 |
| `screens/` | 로비, 결과, 랭킹, 관전 화면을 따로 만들 때 넣는 자리. 비어 있으면 코어의 기본 화면을 쓴다 |
| `tests/` | 자동 검사 |
| `docs/` | 문서 |

| 문서 | 내용 |
|---|---|
| [`docs/guide.md`](docs/guide.md) | 팀원 안내. 스테이지와 화면을 만드는 법, 명령, 바뀐 것 |
| [`docs/network.md`](docs/network.md) | 여러 대로 접속하는 법 |
| [`docs/brain-notes.md`](docs/brain-notes.md) | 초파리 뇌 실험 기록, 보스전 초파리의 몸과 비행의 근거 |
| [`docs/skeleton-design.md`](docs/skeleton-design.md) | 설계서 |

## 👥 팀

| 이름 | 맡은 것 |
|---|---|
| 서진석 (팀장) | 서버, 클라이언트, 화면 출력, 뇌 시뮬레이터, 보스전, 미니게임: 돌 피하기(예제), 보트 탈출, 초파리 추격(보스전 2페이즈) |
| 강연우 | 미니게임: 파리채 피하기, 거미줄 탈출 |
| 김고은 | 미니게임: 음식 골라 먹기, 플래핑 플라이 |

## 🌐 English summary

**Super Syp Party** is the ELEC462 System Programming team project of Team 5: a multiplayer party game that runs entirely in the terminal. Up to three players join one server and play four 20-second mini-games against a fruit fly driven by a whole-brain simulation (FlyWire v783 wiring data, 138,639 neurons, a leaky integrate-and-fire simulator we wrote ourselves). The survivors then fight a giant fly together in a 3D boss stage.

- Written in C (gnu11) with Linux system calls and pthreads only, no external libraries. About 22,000 lines without comments and blank lines. It uses 58 distinct system calls, counted from the built object files by `make syscalls`.
- Key features and the system programming behind them:
  - Multi-client lobby over TCP with spectators and reconnection (`socket`, `accept4`, `poll`, `eventfd`, threads, mutexes, condition variables)
  - Each mini-game runs as its own process, so a crashed game only voids that round (`fork`, `execv`, `pipe`, `waitpid`, `SIGCHLD`, a signal thread with `sigwaitinfo`, `setitimer`)
  - The fly brain runs as a separate process and talks through shared memory (`shm_open`, `mmap`, semaphores, seqlock); a watchdog thread restarts it when it hangs or dies
  - Crash-safe ranking file (`flock`, `fsync`, `rename`), UDP server discovery, a FIFO control channel, daemon mode
- Build and run on Ubuntu 24.04 (WSL2 works) with `gcc` and `make`:

```sh
make                      # build everything
make test                 # automated tests
make demo-local           # server + 2 bots + you, on one machine
make syscalls             # list the system calls the game really calls
```

- The terminal must be at least 240 x 67 cells: go full screen, then press `Ctrl` + `-` to shrink the font.
- The real brain needs `make brain-data` once (downloads about 130 MB, needs Python 3). Without it the game runs with a rule-based stand-in brain.
