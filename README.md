<div align="center">

# 🪰 슈퍼 시프 파티 · Super Syp Party

**진짜 초파리 뇌(뉴런 138,639개)와 겨루는 터미널 멀티플레이 파티 게임**

2026 시스템프로그래밍(ELEC462) · 5팀(Team 5) · 서진석 · 강연우 · 김고은

<img src="docs/img/demo_minigames.gif" width="720" alt="미니게임 여섯을 녹화한 화면: 음식 골라 먹기의 역전!과 마지막 10초!, 파리채 피하기의 좋아! 콤보와 FINISH!, ROUND 3/6, 이겼어요!, 돌 피하기의 PERFECT 콤보와 FEVER!, 10콤보!, 거미줄 탈출의 좋아! 콤보 X3, 보트 탈출의 강독! 반대!, 플래핑 플라이의 통과">

<sub>실제 게임을 녹화한 화면입니다(진짜 뇌).<br>음식 골라 먹기 → 파리채 피하기 → 돌 피하기 → 거미줄 탈출 → 보트 탈출 → 플래핑 플라이 순서입니다.<br>왼쪽 파란 틀이 내 칸, 가운데 붉은 틀이 초파리 칸입니다.</sub>

<img src="docs/img/fig_numbers.png" width="900" alt="평가 기준과 나란히 본 숫자: C 코드 약 62,000줄(기준 500줄, 검사 코드 18,300줄 포함), 시스템 콜 64종(기준 5종), 핵심 기능 8개(기준 3개), 서버의 스레드 8종류(클라이언트는 다섯 + 워커), 소켓 4종류(TCP, UDP, 블루투스, UNIX), 초파리 뇌의 뉴런 138,639개">


**[핵심 기능 8가지](#2-핵심-기능-8가지-방-만들기부터-서버-관리까지) &nbsp;·&nbsp; [이 프로젝트만의 것](#이-프로젝트만의-것) &nbsp;·&nbsp; [스레드와 소켓](#5-스레드와-소켓-서버-스레드-8종류-소켓-네-가지tcp--udp--블루투스--unix) &nbsp;·&nbsp; [평가 항목별 근거](#8-평가-항목별-근거와-직접-확인하는-방법) &nbsp;·&nbsp; [빌드 · 실행 · 사용](#9-빌드--실행--사용-명령-두-줄로-한-컴퓨터에서-바로) &nbsp;·&nbsp; [상세](#상세)**

</div>

바로 실행: **저장소 맨 위 폴더에서** 아래 두 줄을 칩니다. 터미널은 **240칸 x 67줄 이상**이어야 합니다.

```sh
make              # 전부 빌드
make demo-local   # 한 컴퓨터에서 서버 + 봇 2명 + 나
```

윈도우에서 하는 방법과 여러 명이 같이 하는 방법은 [9. 빌드 · 실행 · 사용](#9-빌드--실행--사용-명령-두-줄로-한-컴퓨터에서-바로)에 있습니다.<br>1절부터 13절까지는 3분 요약이고, A장부터 G장까지는 각 절의 상세입니다.

<br>

# 무엇을 만들었나

## 1. 초파리 뇌와 겨루는 미니게임 4라운드, 살아남은 사람의 3D 보스전

한 판은 로비 → 미니게임 4라운드 → 보스전 → 숨은 보너스 공개 → 랭킹의 다섯 단계입니다.<br>미니게임의 상대는 **초파리 뇌 시뮬레이터가 움직이는 초파리**입니다.

<p align="center"><img src="docs/img/fig_round.png" width="900" alt="한 판의 흐름 다섯 단계: 로비, 미니게임 4라운드, 보스전(남은 사람이 협동, 1페이즈 추격 → 2페이즈 3D 싸움), 숨은 보너스, 랭킹"></p>

- 미니게임: 여섯 개 가운데 네 개가 판마다 순서를 바꿔 나옴
- 보스전: 마지막 라운드가 끝났을 때 기회가 남은 사람만 참가<br>(기회: 처음 3개, 미니게임 라운드에서 초파리보다 점수가 낮으면 하나 줄어듦)<br>1페이즈 초파리 추격(30초) → 결전 장소 뽑기 → 2페이즈 3D 싸움(3분)
- 끝까지 모르는 승부: 라운드마다 무작위 순간에 3초 골든 타임(점수 두 배)<br>마지막 라운드의 꼴찌 역전 찬스, 3D 싸움의 막타 +30
- 소리: 장면마다 배경 음악, 효과음, 영어 남자 아나운서 목소리
- 혼자 할 때: <kbd>ESC</kbd>로 일시 정지와 계속

자세히: [E-1. 한 판의 흐름](#e-1-한-판의-흐름) · [E-4 ~ E-9 세부 규칙](#e-4-콤보-피버-보너스)

## 2. 핵심 기능 8가지: 방 만들기부터 서버 관리까지

사용자가 직접 하는 일을 기준으로 꼽은 **기능 8가지**입니다. 카드마다 대표 시스템 콜을 함께 적었습니다.

<p align="center"><img src="docs/img/fig_features.png" width="900" alt="핵심 기능 8가지: 1 방 만들기와 방 참가(방을 만들면 서버를 띄우고, 나머지는 방 번호로 찾아 참가, 3명까지, socket accept4 fork execv sendto), 2 초파리 뇌와 겨루는 미니게임(미니게임 하나 = 프로세스 하나, 초파리는 따로 도는 뇌 프로세스의 반응으로 움직임, fork pipe shm_open mmap 세마포어), 3 보스전: 1페이즈 추격과 2페이즈 3D 싸움(1페이즈는 30초 추격, 2페이즈는 워커 스레드들이 나눠 그리는 3D 화면에서 싸움, fork execv ioctl pthread mutex), 4 관전(참가자가 다 찬 뒤에 온 사람은 누구의 화면이든 관전, 느린 접속자에게는 최신 화면만, pthread_cond_wait 접속자별 보내기 큐), 5 끊겨도 10초 안에 다시 접속(다시 붙으면 점수, 기회, 자리를 이어받음, getrandom 세션 토큰 소켓 바꿔 끼우기), 6 랭킹 저장과 조회(여러 서버가 써도 깨지지 않고 전원이 나가도 남는 랭킹, 입장 화면에서 지난 랭킹 보기, flock fsync rename), 7 에어팟 · 마우스 장치로 조작(에어팟의 움직임 센서와 마우스 장치를 직접 읽어 보스전의 시선과 미니게임의 키로, AF_BLUETOOTH poll ioctl /dev/input), 8 서버 관리: 관리 창구와 데몬(다른 터미널에서 FIFO에 써 넣어 서버를 다루고, 터미널에서 떨어져 뒤에서 도는 서버, mkfifo setsid umask dup2)"></p>

자세히: [A-2. 기능이 하는 일](#a-2-핵심-기능이-하는-일) · [A-3. 기능마다 쓴 시스템 콜 전체](#a-3-기능별로-쓴-시스템-콜) · [A-6. 방 만들기와 방 참가](#a-6-방-만들기와-방-참가)

<br>

# 이 프로젝트만의 것

## 3. 상대는 진짜 초파리 뇌: 배선을 섞으면 움직이지 않는 초파리

**공개된 실제 초파리 뇌 배선**으로 뉴런 하나하나의 발화를 계산합니다.<br>장면은 감각 뉴런의 자극이 되고, 명령 뉴런의 발화가 초파리를 움직입니다.

<p align="center"><img src="docs/img/fig_brain.png" width="900" alt="초파리 뇌가 도는 길: 감각 뉴런에 자극을 넣고, 뉴런 138,639개를 계산해, 명령 뉴런의 발화로 초파리를 움직인다"></p>

<table>
<tr>
<td width="25%" align="center"><img src="docs/img/brain_1_rest.png" alt="자극이 없을 때 발화 0회인 뇌. 뉴런 138,639개의 자리 위에 게임이 자극을 넣는 감각 뉴런 집단(청록)과 반응을 읽는 명령 뉴런(노랑)을 표시"><br><sub><b>자극 없음</b></sub></td>
<td width="25%" align="center"><img src="docs/img/brain_2_loom_left.png" alt="왼쪽 눈의 LC4, LPLC2에 자극. 843개 뉴런이 발화하고 도약 뉴런 DNp01이 초당 약 200회 발화"><br><sub><b>왼쪽에서 다가옴</b></sub></td>
<td width="25%" align="center"><img src="docs/img/brain_3_loom_right.png" alt="오른쪽 눈의 같은 뉴런에 자극. 932개 뉴런이 발화하고 도약 뉴런 DNp01이 발화"><br><sub><b>오른쪽에서 다가옴</b></sub></td>
<td width="25%" align="center"><img src="docs/img/brain_4_object.png" alt="왼쪽 눈의 LC9에 자극. 걷기 뉴런 DNp09 초당 44회, 방향 전환 뉴런 DNa02 초당 26회"><br><sub><b>보이는 물체</b></sub></td>
</tr>
<tr>
<td width="25%" align="center"><img src="docs/img/brain_5_sugar.png" alt="단맛 감각 뉴런에 자극. 404개 뉴런이 발화하고 먹기 운동 뉴런 MN9이 초당 65회 발화"><br><sub><b>단맛</b></sub></td>
<td width="25%" align="center"><img src="docs/img/brain_6_land.png" alt="양쪽 눈의 LPLC4에 자극. 1,146개 뉴런이 발화하고 착지 명령 뉴런 DNp07이 초당 226회 발화"><br><sub><b>내려앉기</b></sub></td>
<td width="25%" align="center"><img src="docs/img/brain_7_raster.png" alt="발화가 번지는 순서. 가로는 시간 0부터 400ms(100ms에 왼쪽 다가옴 자극 시작), 세로는 뉴런. 감각 뉴런(청록)에서 중간 뉴런(주황), 명령 뉴런(노랑)으로 발화가 번짐"><br><sub><b>발화가 번지는 순서</b></sub></td>
<td width="25%" align="center"><img src="docs/img/brain_8_shuffled.png" alt="같은 왼쪽 다가옴 자극을 배선을 섞은 뇌에 넣은 결과. 487개만 발화하고 도약 뉴런 DNp01은 0회"><br><sub><b>섞은 배선 (도약 뉴런 0회)</b></sub></td>
</tr>
</table>

<p align="center"><sub>저장소의 뇌 계산 코드에 자극을 0.5초 넣고 뉴런마다의 발화를 실제 뉴런 자리에 그린 것입니다.<br>청록은 자극을 넣은 감각 뉴런, 주황은 발화한 중간 뉴런, 흰 테 노랑은 반응을 읽는 명령 뉴런입니다.</sub></p>

- 자료: 공개된 실제 초파리 뇌 배선 (FlyWire v783, **뉴런 138,639개**, 연결 약 1,509만 개)
- 계산: 뉴런마다 발화를 0.1ms 간격으로 계산 (**직접 짠 C 코드**)
- 속도: 게임 50ms 분량을 평균 4.5~5.2ms, 최대 20ms에 계산 (**늦은 틱 0**)
- 게임과 연결: 장면 → 감각 뉴런 자극, 명령 뉴런 발화 → 초파리 움직임

뇌가 장식이 아니라는 근거: 같은 시뮬레이터에 **배선만 섞은 뇌를 넣으면 초파리가 반응하지 않습니다**(`make brain-compare`).

<p align="center"><img src="docs/img/fig_brain_bars.png" width="900" alt="진짜 배선과 섞은 배선의 비교: 왼쪽에서 다가올 때 도약 뉴런 발화는 초당 195 대 0, 예제 게임 점수(120점 만점, 시드 10개)는 101 ± 12 대 27 ± 17. 섞은 뇌의 초파리는 한 번도 움직이지 않았고 27점은 가만히 서 있을 때의 점수다"></p>

자세히: [C. 초파리 뇌](#c-초파리-뇌) (근거, 성능, 인용한 연구 4편과 가져온 것)

## 4. 게임을 조작하는 장치를 직접 읽기: 에어팟의 움직임 센서와 마우스 장치

에어팟 프로의 머리 움직임 센서를 **블루투스 소켓으로 직접 읽어** 보스전의 시선과 미니게임의 키로 씁니다. <br>마우스는 **장치 파일 `/dev/input/eventN`에서** 직접 읽습니다.

<p align="center"><img src="docs/img/airpods_look.gif" width="720" alt="에어팟을 낀 머리가 좌우로 고개를 돌리면 3D 싸움 화면의 시선이 같은 방향으로 도는 모습"></p>

<p align="center"><sub>고개를 좌우로 돌리면 3D 싸움의 시선이 같은 방향으로 돕니다(기본 3배: 고개 약 34도 → 시선 약 102도).<br>고개 방향과 화면의 관계를 보여 주는 설명 그림이며, 오른쪽 화면은 같은 시선 입력을 넣어 녹화한 것입니다.</sub></p>

<p align="center"><img src="docs/img/fig_input.png" width="900" alt="조작 장치를 직접 읽기. 센서와 장치 → 커널의 소켓과 장치 파일 → 게임의 시선과 키. 에어팟 프로(머리 움직임 센서, 1초에 50번 표본) → 블루투스 L2CAP 소켓(블루투스 라이브러리 없이 커널의 소켓만, socket(AF_BLUETOOTH) setsockopt connect poll recv) → 보스전의 시선(고개를 돌린 만큼), 미니게임의 키(고개로 W A S D). 마우스(리눅스로 부팅한 컴퓨터에서) → 장치 파일 /dev/input/eventN(마우스가 보낸 그대로의 input_event, open ioctl(EVIOCGNAME) read) → 보스전의 시선(가로로 움직인 양), 보스전의 도구(왼쪽 버튼으로 쓰기). 클라이언트의 입력 스레드가 키보드 · 마우스 장치 · 에어팟 소켓을 poll 하나로 같이 지켜봄"></p>

- 에어팟 소켓 열기: `socket(AF_BLUETOOTH, SOCK_SEQPACKET, L2CAP)`, 기다리지 않는 `connect`(`EINPROGRESS`), 열렸는지는 `poll`(`POLLOUT`)로 확인
- 에어팟 읽기: 입력 스레드가 `recv`로 패킷을 하나씩 읽음
- 고개로 키 누르기: 고개를 오른쪽·왼쪽으로 돌림, 숙임, 듦 → 키보드와 같은 `D` `A` `S` `W` 키 누름 (키보드와 같은 입력으로 보내므로 서버와 미니게임은 고칠 것이 없음)
- 마우스 장치 열기: `client --mouse-dev=/dev/input/eventN`, 장치 확인은 `ioctl(EVIOCGNAME)`
- 마우스 읽기: `read`로 `struct input_event`를 읽어 보스전 시선에 바로 씀 (리눅스로 부팅한 컴퓨터에서 동작)
- 연결 설정 화면: 입장 화면의 "3 에어팟 연결하기" → `bluetoothctl`을 자식 프로세스로 띄워 찾기와 페어링 (`pipe2` 두 개, `fork`, `dup2`, `execlp`)
- WSL: 안내 화면에서 <kbd>ENTER</kbd>로 확인했을 때만 윈도우에서 블루투스 어댑터를 넘겨받음, 게임을 끄면 돌려줌

자세히: [A-8. 에어팟](#a-8-에어팟) (읽는 순서, 설정 화면, WSL에서 어댑터 넘겨받기) · [A-3. 기능별로 쓴 시스템 콜](#a-3-기능별로-쓴-시스템-콜) (마우스 장치)

<br>

# 어떻게 동작하나

## 5. 스레드와 소켓: 서버 스레드 8종류, 소켓 네 가지(TCP · UDP · 블루투스 · UNIX)

서버에서는 **게임 마스터 스레드 하나만** 게임 상태를 바꾸고, 다른 스레드는 일어난 일을 이벤트 큐에 넣기만 합니다.<br>소켓은 TCP(게임 접속) · UDP(방 찾기) · 블루투스 L2CAP(에어팟) · UNIX 도메인(소리) 네 가지를 씁니다.

<p align="center"><img src="docs/img/fig_server.png" width="900" alt="서버 안: 게임을 바꾸는 스레드는 하나. 접속 받기(accept4), 접속마다 읽기(recv), 시그널 전담(sigwaitinfo), 서버 찾기(UDP), 관리 명령(FIFO), 뇌 감시(100ms마다)의 스레드 여섯 종류가 이벤트 큐(mutex, eventfd)에 넣고, 게임 마스터가 poll 하나로 큐, 미니게임 파이프, 마감 시각을 본다. 차례대로 보낼 것(로비, 판정, 랭킹)과 최신 화면 한 장(늦은 사람은 최신 것만)을 접속자마다 쓰기 스레드(pthread_cond_wait, send)가 보낸다"></p>

- **서버 스레드 8종류** 게임 마스터 · 접속 받기 · 접속마다 읽기 · 접속마다 쓰기 · 시그널 전담 · 서버 찾기 · 관리 명령 · 뇌 감시
- 게임 상태는 게임 마스터 하나만 바꿈 → **잠금 없이 안전** (다른 스레드는 이벤트 큐에 넣고 `eventfd`로 깨움)
- **시그널**은 전담 스레드 하나만 받음 → `pthread_sigmask`로 막고 `sigwaitinfo`로 받음, 50ms마다 한 틱 (`setitimer`와 `SIGALRM`)
- **클라이언트 스레드 다섯** 수신 · 입력 · 그리기 · 터미널 내보내기 · 소리, 3D 화면은 줄 단위로 잘라 워커 스레드들이 같이 그림
- **소켓 네 가지** TCP 게임 접속 (`accept4`, 접속마다 읽기·쓰기 스레드) · UDP 방 찾기 (브로드캐스트, `sendto` `recvfrom`) · 블루투스 L2CAP 에어팟 ([4절](#4-게임을-조작하는-장치를-직접-읽기-에어팟의-움직임-센서와-마우스-장치)) · UNIX 도메인 소켓으로 PulseAudio 서버에 직접 붙어 소리 내보내기 ([A-3](#a-3-기능별로-쓴-시스템-콜)의 소리)
- 동기화: **mutex, 조건 변수, POSIX 세마포어**, seqlock

자세히: [A-4. 전체 구조](#a-4-전체-구조) (한 틱의 순서) · [A-7. 보스전](#a-7-보스전-1페이즈-추격과-2페이즈-3d-싸움) (클라이언트의 스레드)

## 6. 따로 도는 미니게임과 뇌 프로세스: 하나가 죽어도 살아 있는 서버

프로세스 넷이 각자 맞는 통로로 주고받습니다.<br>클라이언트와 서버는 TCP · UDP 소켓, 서버와 미니게임 프로세스(코드에서는 '스테이지')는 **`fork`와 파이프**, 미니게임과 뇌는 **공유 메모리와 세마포어**로 이어집니다.

<p align="center"><img src="docs/img/fig_arch.png" width="900" alt="전체 구성: 클라이언트와 서버는 TCP와 UDP, 서버와 미니게임 프로세스는 fork와 파이프, 미니게임과 뇌 프로세스는 공유 메모리와 세마포어로 주고받는다"></p>

- 미니게임이 죽거나 멈춤 → **서버는 살고 그 라운드만 무효** (2초 동안 답이 없으면 `kill`, `SIGCHLD`를 받아 `waitpid`로 거둠)
- 뇌가 멈추거나 죽음 → **감시 스레드가 다시 실행**, 계속 실패하면 규칙으로 움직이는 가짜 뇌로 바꿔 판을 이어 감
- 참가자의 접속이 끊김 → **10초 안에 다시 붙으면 점수, 기회, 자리를 그대로**
- 서버가 꺼짐 → **랭킹 기록은 남음** (`flock` `fsync` `rename`), 띄운 스테이지도 같이 종료 (`prctl(PR_SET_PDEATHSIG)`)

자세히: [A-4. 전체 구조](#a-4-전체-구조) (고장 대응 그림) · [A-5. 미니게임 라운드와 파이프](#a-5-미니게임-라운드와-파이프)

## 7. 시스템 콜 64종과 기능마다 쓴 곳

`make syscalls`가 빌드된 목적 파일에서 센 **64종**을 분류별로 모았습니다.<br>기능마다 어떤 시스템 콜로 무엇을 했는지는 [A-3. 기능별로 쓴 시스템 콜](#a-3-기능별로-쓴-시스템-콜)에, 구현한 파일과 함수는 [A-9. 코드에서 찾는 곳](#a-9-코드에서-찾는-곳)에 있습니다.

```text
# 파일 16
open read write close fcntl lseek fstat stat lstat access fsync rename flock mkdir readlink getcwd

# 네트워크 13
socket bind listen accept4 connect setsockopt getsockopt sendto recvfrom shutdown poll getpeername getsockname

# 프로세스 11
fork execve wait4 kill setsid prctl getpid getppid geteuid umask close_range

# 시그널과 타이머 10
rt_sigaction rt_sigprocmask rt_sigtimedwait tgkill setitimer alarm nanosleep clock_gettime time sched_yield

# 프로세스 간 통신 9
pipe2 dup2 mknodat eventfd mmap munmap ftruncate openat unlink

# 자원 4
getrusage getrlimit setpriority getrandom

# 터미널과 장치 1
ioctl
```

스레드와 동기화: pthread, mutex, 조건 변수, POSIX 세마포어, seqlock

자세히: [A-1. 코드에서 부르는 libc 이름](#a-1-시스템-콜과-libc-함수) · [A-3. 기능별로 쓴 시스템 콜](#a-3-기능별로-쓴-시스템-콜) · [A-9. 코드에서 찾는 곳](#a-9-코드에서-찾는-곳)

<br>

# 어떻게 확인하나

## 8. 평가 항목별 근거와 직접 확인하는 방법

평가 항목마다 이 프로젝트에서 한 것과 직접 확인하는 방법을 적었습니다.

<table>
<tr><th width="160">평가 항목</th><th>이 프로젝트</th><th>직접 확인</th></tr>
<tr><td>코드: 500줄</td><td>C(gnu11) 코드 <b>약 62,000줄</b>(주석·빈 줄 제외.<br>오른쪽 명령은 주석·빈 줄까지 세어 약 74,800줄): 서버, 클라이언트, 미니게임, 뇌 시뮬레이터, 소리</td><td><code>git ls-files '*.c' '*.h' | xargs cat | wc -l</code></td></tr>
<tr><td>코드: 시스템 콜 5종</td><td><b>64종</b>, 기능마다 어디에 썼는지 적음</td><td><code>make syscalls</code> · <a href="#7-시스템-콜-64종과-기능마다-쓴-곳">7. 시스템 콜</a> · <a href="#a-3-기능별로-쓴-시스템-콜">A-3</a></td></tr>
<tr><td>코드: 핵심 기능 3개</td><td>사용자 입장의 기능 <b>8개</b>, 기능마다 대표 시스템 콜</td><td><a href="#2-핵심-기능-8가지-방-만들기부터-서버-관리까지">2. 핵심 기능</a> · <a href="#a-2-핵심-기능이-하는-일">A-2</a></td></tr>
<tr><td>복잡도: 기능 5개 초과</td><td>8개: 방 만들기와 참가 · 뇌와 겨루는 미니게임 · 보스전(1페이즈 추격과 2페이즈 3D 싸움) · 관전 · 재접속 · 랭킹 · 조작 장치 · 서버 관리</td><td><a href="#2-핵심-기능-8가지-방-만들기부터-서버-관리까지">2. 핵심 기능</a></td></tr>
<tr><td>복잡도: 스레드</td><td>서버 스레드 <b>8종류</b>, 클라이언트 스레드 <b>다섯</b>(소리 포함) + 워커.<br>mutex · 조건 변수 · 세마포어</td><td><a href="#5-스레드와-소켓-서버-스레드-8종류-소켓-네-가지tcp--udp--블루투스--unix">5. 스레드와 소켓</a> · <a href="#a-4-전체-구조">A-4</a></td></tr>
<tr><td>복잡도: 소켓</td><td><b>TCP</b> 게임 접속 · <b>UDP</b> 방 찾기(브로드캐스트) · <b>블루투스 L2CAP</b> 에어팟 · <b>UNIX 도메인</b> 소리(PulseAudio)</td><td><a href="#5-스레드와-소켓-서버-스레드-8종류-소켓-네-가지tcp--udp--블루투스--unix">5. 스레드와 소켓</a> · <a href="#a-6-방-만들기와-방-참가">A-6</a></td></tr>
<tr><td>복잡도: 프로세스</td><td>프로세스 <b>4종류</b>(클라이언트 · 서버 · 미니게임 · 뇌), 통신 <b>5가지</b>(소켓 · 파이프 · 공유 메모리 · FIFO · 시그널)</td><td><a href="#6-따로-도는-미니게임과-뇌-프로세스-하나가-죽어도-살아-있는-서버">6. 프로세스</a> · <a href="#a-5-미니게임-라운드와-파이프">A-5</a></td></tr>
<tr><td>창의성: 초파리 뇌</td><td>공개된 실제 초파리 뇌 배선(뉴런 138,639개)을 직접 짠 C 코드로 계산하는 상대.<br><b>배선을 섞으면 초파리가 움직이지 않음</b></td><td><code>make brain-compare</code> · <a href="#3-상대는-진짜-초파리-뇌-배선을-섞으면-움직이지-않는-초파리">3. 초파리 뇌</a> · <a href="#c-초파리-뇌">C</a></td></tr>
<tr><td>창의성: 조작 장치</td><td><b>에어팟 프로의 움직임 센서</b>(블루투스 L2CAP 소켓), 마우스 장치(<code>/dev/input/eventN</code>)</td><td><a href="#4-게임을-조작하는-장치를-직접-읽기-에어팟의-움직임-센서와-마우스-장치">4. 조작 장치</a> · <a href="#a-8-에어팟">A-8</a></td></tr>
<tr><td>완성도: UI</td><td>픽셀 그림 화면과 연출, 배경 음악 · 효과음 · 목소리, <code>make demo-local</code> 한 줄로 서버와 봇까지 실행, 방 번호로 참가, 끊겨도 10초 안에 복귀, 혼자일 때 일시 정지</td><td><a href="#11-화면-모음">11. 화면 모음</a> · <a href="#9-빌드--실행--사용-명령-두-줄로-한-컴퓨터에서-바로">9. 빌드 · 실행 · 사용</a></td></tr>
<tr><td>완성도: 검사</td><td><b>메모리 검사(ASan, UBSan)</b>를 켠 빌드에서 기능 검사와 고장 상황 검사</td><td><code>make test</code> · <code>make test-fail</code> (<a href="#10-자동-검사">10. 자동 검사</a>)</td></tr>
<tr><td>문서: README</td><td>빌드 · 실행 · 사용 방법 (이 문서)</td><td><a href="#9-빌드--실행--사용-명령-두-줄로-한-컴퓨터에서-바로">9. 빌드 · 실행 · 사용</a> · <a href="#f-사용-설명">F. 사용 설명</a></td></tr>
<tr><td>문서: Makefile</td><td><code>make</code> 한 번에 전부 빌드, <b>경고 0</b></td><td><code>make</code> · 명령 목록은 <code>make help</code></td></tr>
<tr><td>공개 코드 복사 없음</td><td><b>코드는 전부 직접 작성</b></td><td><a href="#c-5-인용한-연구와-쓴-방법">C-5. 인용한 연구와 쓴 방법</a></td></tr>
</table>

> [!NOTE]
> - 62,000줄: 주석과 빈 줄을 빼고, **검사 코드 18,300줄쯤**을 넣은 수 (위 `wc -l`은 주석과 빈 줄까지 셈)
> - 공개된 것에서 가져온 것: 데이터 파일과 논문의 식, 수치, 그리고 라이선스를 지켜 쓴 곡, 목소리, 글꼴 ([G-4](#g-4-출처와-라이선스)).<br>**외부 라이브러리는 없음** → 리눅스 시스템 콜과 pthread만 사용
> - 언어: **C와 Makefile만 사용**.<br>파이썬과 셸 스크립트는 없음 (`gcc`, `make`, `curl`만 있으면 됨)
> - 바깥 프로그램: 자료 받기(`curl`), 시스템 콜 세기(`nm`)처럼 바깥 프로그램이 필요한 곳은 C 도구가 셸을 거치지 않고 `fork`와 `execvp`로 띄움

## 9. 빌드 · 실행 · 사용: 명령 두 줄로 한 컴퓨터에서 바로

<img src="docs/img/screen_lobby.png" align="right" width="40%" alt="로비: 세 사람 모두 준비, R 시작, B 미니게임 건너뛰고 보스전으로, M 소리, 역대 순위">

한 컴퓨터에서 서버, 봇 2명, 나까지 띄워 바로 해 볼 수 있습니다.<br>윈도우에서는 WSL의 우분투에서 같은 명령으로 실행합니다.<br>**명령은 모두 저장소 맨 위 폴더(`2026_sysprog`)에서 칩니다.**<br>프로그램이 `data/`, `build/logs/`, `ui/assets/`, `stages/`를 그 폴더 기준의 상대 경로로 읽습니다.

**빌드**: Ubuntu 24.04(리눅스 · WSL2) + `gcc` + `make` (명령 목록은 `make help`)

```sh
make                      # 전부 빌드 (메모리 검사를 켠 build/dev)
```

**실행**

```sh
make demo-local           # 한 컴퓨터에서 서버 + 봇 2명 + 나 (build/dev)
```

- 진짜 초파리 뇌: 처음 실행할 때 뇌 자료(약 126MB)를 진행 막대를 보이며 한 번 받고 시작 (`BRAIN=fast`를 붙이면 받지 않고 가짜 뇌로 실행)
- 빌드 방식: `make`와 `make demo-local`은 메모리 검사(ASan, UBSan)를 켠 `build/dev`, 이 빌드는 `-O1`이고 뇌 계산(`brain/lif.c`)만 `-O2`로 컴파일되어 **진짜 뇌로 50ms 틱을 지킴**<br>`make release`, `make play`, `make demo-local MODE=release`는 검사 없이 최적화한 `build/release`
- 윈도우: WSL 설치 → 우분투에서 `gcc`, `make`, `git` 설치와 코드 받기 → 같은 명령 ([F-1](#f-1-설치와-실행))
- 여러 명 (다른 컴퓨터와): 각자 `make release` 뒤 `build/release/client` → 한 명이 <kbd>1</kbd> 방 만들기 → 나머지가 <kbd>2</kbd> 방 참가에 방 번호 입력 ([F-2](#f-2-여러-명이-같이-하기))
- 게임 창 열기: `make play` → 발표용 빌드를 만들고, WSL의 Windows Terminal이면 글자 크기를 맞춘 전체 화면 창을 새로 열어 게임 실행
- 옵션 목록: `build/dev/server --help`, `build/dev/client --help` (받는 옵션을 한국어로 한 줄씩)

**사용**

- 입장 화면: <kbd>1</kbd> 방 만들기 · <kbd>2</kbd> 방 참가 · <kbd>3</kbd> 에어팟 연결하기 · <kbd>5</kbd> 지난 랭킹
- 로비: <kbd>Space</kbd> 준비 · <kbd>R</kbd> 시작(방장) · 어디서나 <kbd>Tab</kbd> 볼 화면 바꾸기(관전, 미니게임의 오른쪽 위 칸은 3초마다 저절로 넘어감)
- 미니게임: <kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd> 이동 · <kbd>Space</kbd> 쓰기 (에어팟을 연결했으면 고개로도)
- 보스전 1페이즈 (추격): <kbd>A</kbd> <kbd>D</kbd> 차선 · <kbd>W</kbd>나 <kbd>Space</kbd> 점프 · <kbd>S</kbd> 슬라이드
- 보스전 2페이즈 (3D 싸움): <kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd> 이동 · <kbd>Shift</kbd>를 누른 채 이동하면 살금살금 · 마우스로 시선 · 클릭이나 <kbd>E</kbd>로 도구 쓰기
- 일시 정지: 혼자 할 때는 <kbd>ESC</kbd>로 일시 정지/계속 (미니게임, 추격, 3D 싸움)
- 소리: <kbd>M</kbd> 켜고 끄기

<br clear="right">

> [!IMPORTANT]
> **터미널 크기는 240칸 x 67줄 이상이어야 합니다.**<br>전체 화면으로 하고 <kbd>Ctrl</kbd> + <kbd>-</kbd>로 글자를 줄여 주세요.

자세히: [F. 사용 설명](#f-사용-설명) (설치 순서, 진짜 뇌 자료, 여러 명이 같이 하기) · [F-7. 조작 키](#f-7-조작-키) (화면마다의 키 전부)

## 10. 자동 검사

`make test`, `make test-fail`은 기본으로 **메모리 검사(ASan, UBSan)를 켠 빌드**에서 실행합니다.

- `make test`: **단위 검사 프로그램 45개**(`tests/test_*.c`), 실제 서버와 봇을 띄운 **시나리오 9개**
- `make test-fail`: **고장 상황 12가지** (프로세스 강제 종료, 접속 끊김, 데몬 등)

아래는 `make test`와 `make syscalls`를 실제로 돌린 출력의 일부입니다(… 는 줄임).

```console
$ make test
…
통과 test_wslbt
검사 45개 중 45개 통과
…
통과 rejoin 전부
통과 verdict (판정 화면 3001ms)

$ make syscalls
시스템 콜 64종 (build/dev 의 목적 파일에서 센 값. tests/, tools/ 제외)
accept4 access alarm bind clock_gettime close close_range connect dup2 eventfd execve fcntl flock 
fork fstat fsync ftruncate getcwd geteuid getpeername getpid getppid getrandom getrlimit getrusage 
…
```

자세히: [B. 자동 검사](#b-자동-검사) (검사마다 상황과 확인하는 결과)

<br>

# 화면과 팀

## 11. 화면 모음

한 판에서 나오는 **연출 32장**을 다섯 묶음으로 모았습니다.<br>가장 큰 순간, 라운드가 시작될 때, 점수를 얻는 순간, 라운드가 끝나는 3초, 보스전(1페이즈 추격부터 3D 싸움까지)이고 미니게임 여섯 개가 모두 들어 있습니다.

<p align="center"><img src="docs/img/play_scenes_dark.png" width="900" alt="한 판의 연출 다섯 묶음 32장: 가장 큰 순간(이긴 판의 금빛 바탕, 이겼어요!, 최종 1등 발표 앞 드럼, 단상의 1등, 숨은 보너스 +20, FEVER!, 보스전 1페이즈 30콤보!, 격파!), 라운드가 시작될 때(규칙 카드, 3, 카드가 걷힘, 피해!), 미니게임 여섯의 점수 순간, 라운드가 끝나는 3초(FINISH!, ROUND 3/6, 발표 앞 뜸, 아쉬워요...), 보스전(진출, 1페이즈 추격, 안 물렸어요, 맵 뽑기, WARNING, 돌진 예고, 팀원과 3D 싸움, IT대학 강의실 맵)"></p>
<p align="center"><sub>그림을 누르면 크게 보입니다.</sub></p>

**미니게임과 보스전 1페이즈의 화면**

<table>
<tr>
<td width="50%" align="center"><img src="docs/img/game_swat.png" alt="파리채 피하기: 좋아! 콤보 X3와 3콤보!, 맞은 초파리는 실수!, 빨간 망과 초록 손잡이의 파리채"><br><sub><b>파리채 피하기</b></sub></td>
<td width="50%" align="center"><img src="docs/img/game_food.png" alt="음식 골라 먹기: 내가 3층으로 초파리를 앞질러 역전!, 초파리 칸 위에 마지막 10초!"><br><sub><b>음식 골라 먹기</b></sub></td>
</tr>
<tr>
<td width="50%" align="center"><img src="docs/img/game_flap.png" alt="플래핑 플라이: 거미와 파리지옥 사이를 지나 통과 1, 초파리와 같은 점수"><br><sub><b>플래핑 플라이</b></sub></td>
<td width="50%" align="center"><img src="docs/img/game_web.png" alt="거미줄 탈출: 한 칸 올라 좋아! 콤보 X3와 3콤보!"><br><sub><b>거미줄 탈출</b></sub></td>
</tr>
<tr>
<td width="50%" align="center"><img src="docs/img/game_boat.png" alt="보트 탈출: 내 차례 A, 박자를 놓쳐 강독! 반대!, 30점 앞섬"><br><sub><b>보트 탈출 (협동)</b></sub></td>
<td width="50%" align="center"><img src="docs/img/game_run.png" alt="보스전 1페이즈(초파리 추격): 앞을 보고 달려오는 주자, 머리 위의 2와 D 신호, 바닥 화살표와 오른쪽으로!, 콤보 X39, 뒤에서 쫓아오는 거대 초파리"><br><sub><b>초파리 추격 (보스전 1페이즈)</b></sub></td>
</tr>
</table>

자세히: [E. 게임](#e-게임) (보스전 화면, 규칙) · [F-7. 조작 키](#f-7-조작-키)

## 12. 프로포절과 달라진 점

가장 큰 변화는 겨루는 상대를 사람끼리에서 **초파리 뇌 시뮬레이터**로 바꾼 것입니다.

| | 프로포절 | 실제 |
|---|---|---|
| 상대 | 사람끼리 | 초파리 뇌 + 3D 보스전 |
| 인원 | 최대 8명 | 참가 3명 + 관전 |
| 화면 전달 | 공유 메모리 | 파이프 (공유 메모리는 뇌와 주고받는 데 씀) |
| 입력 장치 | USB 게임패드 | 마우스 장치, 에어팟 |
| 지연 보정 판정, 한글 채팅 | 계획에 있음 | 넣지 않음 |

자세히: [D. 프로포절에서 바뀐 점](#d-프로포절에서-바뀐-점) (11개 항목 전체와 바꾼 이유)

## 13. 팀

- 서진석 (팀장): 서버, 클라이언트, 화면 출력, 소리, 뇌 시뮬레이터, 보스전<br>미니게임: 돌 피하기(예제), 보트 탈출, 초파리 추격(보스전 1페이즈)
- 강연우: 미니게임: 파리채 피하기, 거미줄 탈출
- 김고은: 미니게임: 음식 골라 먹기, 플래핑 플라이

배경 음악, 안내 음성, 글꼴, 교표의 출처와 라이선스: [G-4. 출처와 라이선스](#g-4-출처와-라이선스)

<br>

<p align="center">여기까지가 3분 요약입니다.<br>아래 상세는 위 요약의 각 절을 자세히 적은 곳입니다: A 시스템 프로그래밍 · B 자동 검사 · C 초파리 뇌 · D 프로포절 · E 게임 · F 사용 설명 · G 폴더와 문서 · English summary</p>

---

# 상세

위 요약의 각 절을 자세히 적은 곳입니다. 채점에 필요한 것부터 A → G 순서로 적었습니다.

<p align="center"><a href="#a-시스템-프로그래밍-상세">A 시스템 프로그래밍</a> · <a href="#b-자동-검사">B 자동 검사</a> · <a href="#c-초파리-뇌">C 초파리 뇌</a> · <a href="#d-프로포절에서-바뀐-점">D 프로포절</a> · <a href="#e-게임">E 게임</a> · <a href="#f-사용-설명">F 사용 설명</a> · <a href="#g-폴더와-문서">G 폴더와 문서</a> · <a href="#english-summary">English summary</a></p>

<br>

## A. 시스템 프로그래밍 상세

<p align="center"><img src="docs/img/banner_a.png" width="900" alt="A장 시스템 프로그래밍 상세, A-1부터 A-9까지: 시스템 콜, 스레드와 소켓, 프로세스와 파이프, 에어팟과 마우스 장치"></p>

<p align="center"><a href="#a-1-시스템-콜과-libc-함수">A-1 시스템 콜과 libc 함수</a> · <a href="#a-2-핵심-기능이-하는-일">A-2 핵심 기능이 하는 일</a> · <b><a href="#a-3-기능별로-쓴-시스템-콜">A-3 기능별로 쓴 시스템 콜</a></b> · <b><a href="#a-4-전체-구조">A-4 전체 구조 (스레드와 소켓)</a></b> · <a href="#a-5-미니게임-라운드와-파이프">A-5 미니게임 라운드와 파이프</a> · <a href="#a-6-방-만들기와-방-참가">A-6 방 만들기와 방 참가</a> · <a href="#a-7-보스전-1페이즈-추격과-2페이즈-3d-싸움">A-7 보스전: 1페이즈 추격과 2페이즈 3D 싸움</a> · <b><a href="#a-8-에어팟">A-8 에어팟 (조작 장치를 직접 읽기)</a></b> · <a href="#a-9-코드에서-찾는-곳">A-9 코드에서 찾는 곳</a></p>

### A-1. 시스템 콜과 libc 함수

`make syscalls`가 센 **64종** 가운데 코드에서 다른 이름(libc 함수)으로 부르는 것입니다.<br>64종 전체와 분류: 위 요약의 [7. 시스템 콜 64종](#7-시스템-콜-64종과-기능마다-쓴-곳)

<table>
<tr><th>분류</th><th>커널 이름</th><th>코드에서 부르는 libc 함수</th></tr>
<tr><td rowspan="2"><b>프로세스</b></td><td><code>execve</code></td><td><code>execv</code></td></tr>
<tr><td><code>wait4</code></td><td><code>waitpid</code></td></tr>
<tr><td rowspan="3"><b>프로세스 간 통신</b></td><td><code>mknodat</code></td><td><code>mkfifo</code></td></tr>
<tr><td><code>openat</code></td><td><code>shm_open</code></td></tr>
<tr><td><code>unlink</code></td><td><code>shm_unlink</code></td></tr>
<tr><td rowspan="4"><b>시그널과 타이머</b></td><td><code>rt_sigaction</code></td><td><code>sigaction</code></td></tr>
<tr><td><code>rt_sigprocmask</code></td><td><code>pthread_sigmask</code></td></tr>
<tr><td><code>rt_sigtimedwait</code></td><td><code>sigwaitinfo</code></td></tr>
<tr><td><code>tgkill</code></td><td><code>raise</code></td></tr>
<tr><td rowspan="2"><b>터미널과 장치</b></td><td><code>ioctl</code></td><td><code>tcgetattr</code> <code>tcsetattr</code> <code>isatty</code></td></tr>
<tr><td><code>ioctl</code></td><td><code>TIOCGWINSZ</code>, <code>EVIOCGNAME</code> 요청</td></tr>
</table>

**스레드와 동기화에 쓴 세 가지**

- **pthread** `pthread_create` `pthread_join` `pthread_detach`, mutex, 조건 변수의 `wait` `timedwait` `signal` `broadcast`
- **POSIX 세마포어** `sem_init` `sem_post` `sem_clockwait` `sem_getvalue`
- **seqlock** 원자 연산으로 만듦

### A-2. 핵심 기능이 하는 일

**핵심 기능 8가지**가 각각 하는 일입니다. 대표 시스템 콜: 위 요약의 [2](#2-핵심-기능-8가지-방-만들기부터-서버-관리까지) · 전체: [A-3](#a-3-기능별로-쓴-시스템-콜)

1. **방 만들기와 방 참가** 3명까지 참가<br>주소를 몰라도 같은 망의 서버 찾기 ([A-6](#a-6-방-만들기와-방-참가))
2. **초파리 뇌와 겨루는 미니게임** 실제 배선 자료로 계산하는 초파리 뇌 → 미니게임과 보스전의 상대
3. **보스전: 1페이즈 추격과 2페이즈 3D 싸움** 1페이즈: 뒤에서 쫓아오는 큰 초파리를 피해 30초 달리는 추격 (서버가 띄운 스테이지 프로세스)<br>2페이즈: 3D 화면에서 큰 초파리와 싸움 (추격에서 물린 사람은 체력 하나를 잃고 참가)
4. **관전** 참가 3명, 그 뒤로 온 사람 → 누구의 화면이든 관전
5. **끊겨도 10초 안에 다시 접속** 세션 토큰으로 점수와 기회를 이어받음
6. **랭킹 저장과 조회** 여러 서버가 써도 깨지지 않고 전원이 나가도 남는 랭킹<br>입장 화면의 <kbd>5</kbd> 지난 랭킹에서 봄
7. **에어팟·마우스 장치로 조작** 에어팟 프로의 머리 움직임 센서를 블루투스 소켓으로 직접 읽어 → 보스전의 시선과 미니게임의 키로 씀<br>마우스 장치는 장치 파일(`/dev/input/eventN`)에서 직접 읽음 ([A-8](#a-8-에어팟))
8. **서버 관리 (관리 창구, 데몬)** 관리 창구: 다른 터미널에서 서버 다루기<br>데몬: 터미널에서 떨어져 뒤에서 도는 서버

미니게임을 프로세스로 떼어 낸 것과 장애 복구는 구조의 강점으로 [A-4. 전체 구조](#a-4-전체-구조)에 적었습니다.

### A-3. 기능별로 쓴 시스템 콜

기능마다 어떤 시스템 콜로 어떻게 했는지 적었습니다.<br>한 기능의 "어떻게"가 여러 줄이면 ①②의 번호로 "쓴 것"과 짝지었습니다.

**핵심 기능 8가지**

<table>
<tr><th>기능</th><th>어떻게</th><th>쓴 것</th></tr>
<tr><td rowspan="3" width="150"><b>1. 방 만들기와 방 참가</b></td><td><b>다중 접속 로비</b><br>접속마다 읽기 스레드와 쓰기 스레드</td><td><code>socket bind listen accept4 setsockopt</code><br>pthread, mutex, 조건 변수<br><code>poll eventfd</code></td></tr>
<tr><td><b>서버 찾기</b><br>UDP로 온 물음 → 서버 찾기 스레드가 답함</td><td>UDP 소켓, 브로드캐스트(<code>SO_BROADCAST</code>)<br><code>sendto recvfrom</code></td></tr>
<tr><td><b>방 만들기·방 참가 (<a href="#a-6-방-만들기와-방-참가">A-6</a>)</b><br>① 클라이언트가 서버를 자식 프로세스로 띄움<br>② 방은 UDP로 찾음<br>③ 방이 있는지 먼저 확인<br>④ 표시 파일</td><td>① <code>fork execv waitpid kill close_range</code><br>② UDP 브로드캐스트 소켓, <code>getsockname getifaddrs</code><br>③ 논블로킹 <code>connect</code><br>④ <code>open(O_EXCL|O_NOFOLLOW)</code></td></tr>
<tr><td width="150"><b>2. 초파리 뇌와 겨루는 미니게임</b></td><td>따로 도는 뇌 프로세스와 자극·반응을 공유 메모리로 주고받음</td><td><code>shm_open mmap ftruncate</code><br>세마포어, seqlock(원자 연산)</td></tr>
<tr><td rowspan="2" width="150"><b>3. 보스전: 1페이즈 추격과 2페이즈 3D 싸움</b></td><td><b>보스전 1페이즈 추격 (<a href="#a-7-보스전-1페이즈-추격과-2페이즈-3d-싸움">A-7</a>)</b><br>서버가 스테이지 프로세스를 띄워 한 라운드처럼 실행</td><td><code>fork execv pipe waitpid kill</code>, <code>SIGCHLD</code></td></tr>
<tr><td><b>2페이즈 3D 싸움 (<a href="#a-7-보스전-1페이즈-추격과-2페이즈-3d-싸움">A-7</a>)</b><br>① 클라이언트를 스레드 다섯으로 나눔<br>② 워커 스레드들이 같이 그림<br>③ 터미널 다루기</td><td>① pthread, <code>poll</code><br>② mutex, 조건 변수<br>③ <code>termios</code> raw 모드, <code>ioctl(TIOCGWINSZ)</code>, <code>SIGWINCH</code></td></tr>
<tr><td width="150"><b>4. 관전</b></td><td>느린 접속자에게는 최신 화면만 보냄</td><td>접속자별 보내기 큐</td></tr>
<tr><td width="150"><b>5. 끊겨도 10초 안에 다시 접속</b></td><td>다시 붙을 때 세션 토큰을 대면 → 앉아 있던 자리를 돌려줌</td><td>세션 토큰(<code>getrandom</code>), 소켓 바꿔 끼우기</td></tr>
<tr><td width="150"><b>6. 랭킹 저장과 조회</b></td><td>① 잠금 → 끝에 붙여 쓰기 → <code>fsync</code><br>② 파일을 줄일 때만 임시 파일과 <code>rename</code></td><td>① <code>flock open(O_APPEND) write fsync</code><br>② <code>rename fstat ftruncate</code></td></tr>
<tr><td rowspan="4" width="150"><b>7. 에어팟·마우스 장치로 조작</b></td><td><b>에어팟 (머리 움직임, <a href="#a-8-에어팟">A-8</a>)</b><br>에어팟 프로의 움직임 센서를 블루투스 소켓으로 직접 읽음</td><td><code>socket(AF_BLUETOOTH, SOCK_SEQPACKET, L2CAP)</code><br><code>setsockopt</code>, <code>getsockopt(SO_ERROR)</code><br>논블로킹 <code>connect</code>(<code>EINPROGRESS</code>), <code>poll</code>(<code>POLLOUT</code>)</td></tr>
<tr><td><b>에어팟 설정 화면</b><br><code>bluetoothctl</code>을 자식 프로세스로 띄워 찾기와 페어링</td><td><code>pipe2</code> 두 개, <code>fork dup2 execlp</code><br>논블로킹 <code>read</code>, <code>waitpid kill</code><br><code>/sys/class/bluetooth</code>의 <code>opendir readdir</code></td></tr>
<tr><td><b>에어팟: WSL에서 어댑터 넘겨받기</b><br>안내 화면에서 확인을 받은 뒤 윈도우 프로그램을 자식 프로세스로 띄워 어댑터를 넘겨받음</td><td><code>fork execvp pipe2 dup2</code><br><code>waitpid kill access</code><br><code>/sys/class/bluetooth</code>의 <code>opendir readdir</code></td></tr>
<tr><td><b>마우스 장치</b><br>① <code>client --mouse-dev=/dev/input/eventN</code> → 장치 파일에서 직접 읽음<br>② 리눅스로 부팅한 컴퓨터에서 동작</td><td>① <code>/dev/input</code>의 <code>struct input_event</code><br>② <code>ioctl(EVIOCGNAME)</code></td></tr>
<tr><td rowspan="2" width="150"><b>8. 서버 관리 (관리 창구, 데몬)</b></td><td><b>관리 창구</b><br><code>echo boss &gt; /tmp/ssp_ctl_4620</code>처럼 써 넣어 서버를 다룸<br>명령: <code>status</code> <code>boss</code> <code>lobby</code> <code>quit</code></td><td>named pipe(FIFO) <code>mkfifo</code></td></tr>
<tr><td><b>데몬</b><br><code>server --daemon</code> → 터미널에서 떨어져 뒤에서 도는 서버</td><td><code>fork</code> 두 번, <code>setsid umask dup2</code><br>pid 파일 잠금, <code>syslog</code></td></tr>
</table>

**구조의 강점** (설명: [A-4](#a-4-전체-구조))

<table>
<tr><th>기능</th><th>어떻게</th><th>쓴 것</th></tr>
<tr><td width="150"><b>라운드 진행 (<a href="#a-5-미니게임-라운드와-파이프">A-5</a>)</b></td><td>① 서버가 미니게임 프로세스를 띄움<br>② 파이프로 틱과 입력을 주고 화면을 받음<br>③ 주기 타이머<br>④ 시그널 전담 스레드</td><td>① <code>fork execv waitpid kill</code>, <code>SIGCHLD</code><br>② <code>pipe</code>, <code>fcntl(O_NONBLOCK)</code><br>③ <code>setitimer</code>와 <code>SIGALRM</code><br>④ <code>sigwaitinfo</code></td></tr>
<tr><td width="150"><b>장애 복구</b></td><td>① 뇌가 멈춤 → 감시 스레드가 다시 실행<br>② 스테이지가 죽음 → 그 라운드만 무효</td><td>① 감시 스레드, 시간 한도가 있는 세마포어 대기<br>② <code>kill waitpid</code></td></tr>
</table>

**그 밖에 쓴 곳**

<table>
<tr><th>기능</th><th>어떻게</th><th>쓴 것</th></tr>
<tr><td width="150"><b>자원 사용량</b></td><td>① 판이 끝남 → 쓴 CPU 시간과 메모리를 로그에 기록<br>② <code>--nice</code>로 우선순위 낮춤</td><td>① <code>getrusage</code><br>② <code>setpriority</code></td></tr>
<tr><td width="150"><b>병렬 자가 대전 훈련</b></td><td>① <code>make boss-train</code> → CPU 수만큼 프로세스를 띄움<br>② 봇과의 대전으로 보스전 수치를 맞춤</td><td>① <code>fork sysconf waitpid(WNOHANG)</code><br>② 파이프, <code>mmap(MAP_SHARED)</code></td></tr>
<tr><td width="150"><b>소리</b></td><td>① 클라이언트의 소리 스레드가 효과음, 배경 음악, 목소리를 섞음 (다른 스레드는 고정 크기 고리에 넣기만 함)<br>② PulseAudio 서버에 UNIX 도메인 소켓으로 직접 붙어 그 통신 규약(native protocol)으로 보냄, libpulse 없음 (WSL은 WSLg의 <code>/mnt/wslg/PulseServer</code>)<br>③ 안 되면 <code>paplay</code> 같은 플레이어를 자식 프로세스로 띄워 표준 입력으로 흘림</td><td>① pthread, mutex<br>② <code>socket(AF_UNIX) connect</code>, <code>poll</code><br>③ <code>fork execvp pipe2 dup2 waitpid</code></td></tr>
<tr><td width="150"><b>일시 정지</b></td><td>① 접속한 사람이 혼자일 때 <kbd>ESC</kbd> → 서버가 그 단계의 마감을 없애 스테이지 틱과 3D 싸움을 돌리지 않음<br>② 멈춤 상태를 단계 메시지(<code>phase_msg_t</code>)의 채움 바이트였던 <code>pause</code>로 알림 (통신 규격 버전 12를 바꾸지 않음)</td><td>① 게임 마스터의 <code>poll</code> 마감<br>② TCP 소켓</td></tr>
</table>

기능이 하는 일: [A-2](#a-2-핵심-기능이-하는-일)

### A-4. 전체 구조

스레드는 **서버 8종류, 클라이언트 5개**(소리 포함)와 그리기 워커 스레드들을 쓰고, 소켓은 TCP, UDP, 블루투스 L2CAP, UNIX 도메인 **4종류**를 씁니다.

서버 안에서는 **게임 마스터 스레드 하나만** 게임 상태를 바꾸고, 미니게임과 뇌는 **따로 도는 프로세스**입니다.<br>프로세스 넷과 둘 사이의 통신: 위 요약의 [6. 구조](#6-따로-도는-미니게임과-뇌-프로세스-하나가-죽어도-살아-있는-서버)

<p align="center"><img src="docs/img/fig_server.png" width="900" alt="서버 안: 스레드 여섯 종류가 이벤트 큐에 넣고, 게임 마스터 하나만 게임 상태를 바꾼다"></p>

- 게임 상태: 게임 마스터만 바꿈 → 게임 상태에 잠금 불필요
- 다른 스레드 (접속, 입력, 시그널, 관리 명령): 이벤트 큐에 넣고 `eventfd`로 깨우기만 함
- 스테이지와 뇌: 따로 도는 프로세스
- 미니게임이 죽거나 뇌가 멈춤: **서버는 살아서 그 라운드만 무효로 하거나 뇌를 다시 실행**
- 시그널 막기: 스레드를 만들기 전에 모두 막아 둠 (`pthread_sigmask`)
- 시그널 받기: 전담 스레드 하나가 `sigwaitinfo`로 받음

**시그널 스레드가 받는 것**

- `SIGCHLD` 자식 프로세스가 끝남
- `SIGALRM` 틱의 박자
- `SIGINT`, `SIGTERM` 서버를 끄라는 것

<p align="center"><img src="docs/img/fig_tick.png" width="900" alt="한 틱 50ms에 일어나는 여섯 단계: 알람, 게임 마스터, 미니게임 계산, 뇌 계산, 화면 보내기, 터미널에 그리기"></p>

<p align="center"><sub>한 틱(50ms)에 일어나는 여섯 단계: 알람, 게임 마스터, 미니게임 계산, 뇌 계산, 화면 보내기, 터미널에 그리기</sub></p>

**구조의 강점**

- 프로세스로 떼어 낸 미니게임: 미니게임 하나 = 프로세스 하나<br>미니게임이 죽거나 멈춤 → **서버는 살고 그 라운드만 무효** ([A-5](#a-5-미니게임-라운드와-파이프))
- 장애 복구: 뇌가 멈추거나 죽음 → 다시 실행<br>계속 실패 → 가짜 뇌로 바꿔 판을 이어 감
- 쓴 시스템 콜: [A-3의 구조의 강점](#a-3-기능별로-쓴-시스템-콜)

<p align="center"><img src="docs/img/fig_fault.png" width="900" alt="고장에 강한 구조: 미니게임이 죽으면 그 라운드만 무효, 뇌가 멈추면 다시 띄움, 접속이 끊기면 10초 안에 돌아오면 그대로, 서버가 꺼져도 랭킹 기록은 남음"></p>

<p align="center"><sub>고장에 강한 구조: 미니게임이 죽으면 그 라운드만 무효, 뇌가 멈추면 다시 띄움, 끊겨도 10초 안에 돌아오면 그대로, 서버가 꺼져도 랭킹 기록은 남음</sub></p>

### A-5. 미니게임 라운드와 파이프

미니게임 한 라운드는 서버가 띄운 **자식 프로세스 하나**입니다.<br>게임 마스터와 그 프로세스는 **파이프 두 개**로 주고받습니다.

<p align="center"><img src="docs/img/fig_d_stage_pipe.png" width="900" alt="미니게임 한 라운드의 순서. 클라이언트, 서버의 게임 마스터, 스테이지 프로세스 셋 사이. 1 게임 마스터가 파이프 두 개를 만들고 pipe2, fork, execv로 스테이지를 띄운다. 2 스테이지가 MSG_INFO(제목, 규칙, 조작)로 인사한다. 50ms마다 한 틱(setitimer가 보낸 SIGALRM): 3 클라이언트가 누른 키(MSG_INPUT)를 서버에 보내고, 서버가 키와 틱(MSG_INPUT, MSG_TICK)을 파이프로 스테이지에 쓴다. 4 스테이지가 그 틱의 화면(MSG_FRAME)을 파이프로 답하고, 서버의 쓰기 스레드가 화면을 소켓으로 클라이언트에 보낸다. 5 스테이지가 점수(MSG_RESULT)를 보내고 종료하고, 서버는 SIGCHLD를 받아 waitpid(WNOHANG)로 거둔다. 고장: 2초 동안 답이 없거나 결과 없이 끝나면 kill(SIGKILL)로 강제 종료하고 그 라운드는 무효"></p>

1. 띄우기: 게임 마스터: 파이프 두 개를 만들고 `stage_이름`을 실행 (`pipe2 fork execv`)
2. 인사: 스테이지 → 서버: `MSG_INFO`(제목, 규칙, 조작)를 먼저 보냄 (파이프)
3. 틱 (50ms마다): 시그널 스레드: `setitimer`가 보낸 `SIGALRM` → 이벤트로 넘김<br>게임 마스터: 그동안 받은 `MSG_INPUT`과 `MSG_TICK`을 스테이지에 씀 (파이프)
4. 화면: 스테이지 → 서버: 그 틱의 화면 `MSG_FRAME`으로 답함 (파이프)<br>쓰기 스레드: 접속마다의 쓰기 스레드가 클라이언트에 보냄 (소켓)
5. 끝: 스테이지: `MSG_RESULT`(점수)를 보내고 종료 (파이프)<br>게임 마스터: `SIGCHLD`도 이벤트로 넘어옴 → 거둠 (`waitpid(WNOHANG)`)

고장: 2초 동안 답이 없거나 결과 없이 끝나면 게임 마스터가 강제 종료합니다(`kill(SIGKILL)`).<br>**그 라운드는 무효로 하고 다른 스테이지로 다시 합니다.**

- `fork`, `exec`, `waitpid`: 게임 마스터만 함
- 서버의 fd: 모두 exec 때 닫히게 만듦 (`O_CLOEXEC`)
- 스테이지에 넘길 파이프 두 끝: fork 뒤에만 풀어 줌
- 서버가 죽음: **스테이지도 같이 종료** (`prctl(PR_SET_PDEATHSIG, SIGKILL)`)
- 스테이지가 멈춤: **게임 마스터는 막히지 않음** (서버 쪽 파이프 끝이 논블로킹)

### A-6. 방 만들기와 방 참가

입장 화면에서 방을 만드는 클라이언트와 방에 들어가는 클라이언트가 하는 일입니다.<br>모든 단계를 기다리지 않고 한 걸음씩 진행해서 **화면이 멈추지 않습니다**.

<p align="center"><img src="docs/img/fig_d_room.png" width="900" alt="방 만들기와 방 참가의 순서. 방 만든 사람, 서버, 들어오는 사람 셋 사이. 2 방 만든 사람의 클라이언트가 서버를 fork, execv로 자식 프로세스로 띄운다. 4 방 번호(주소의 뒤 두 마디)를 보여 준다. 5 들어오는 사람이 1초마다 UDP로 방을 찾고(255.255.255.255), 서버가 포트와 인원으로 답한다. 7 들어가기 전에 TCP로 방을 확인한다(connect, 2.5초까지). 8 접속해 MSG_HELLO를 보내면 서버가 로비로 들인다. 9 끝낼 때 방 만든 사람이 띄운 서버에 SIGTERM을 보내고, 3초 뒤에도 남으면 SIGKILL"></p>

**방 만들기**

1. 서버 확인: `127.0.0.1`의 포트에 접속을 걸어 봄 → 서버가 이미 떠 있으면 그것을 사용 (논블로킹 `connect`)
2. 서버 띄우기: 서버가 없음 → `server --port=포트 --brain=real`을 자식 프로세스로 실행 (`fork execv close_range`)<br>접속을 받을 때까지 → 150ms마다, 6초까지 다시 걸어 봄 (논블로킹 `connect`)
3. 주소 알아내기: 리눅스 → 기본 경로가 나가는 인터페이스의 주소 사용 (연결한 UDP 소켓, `getsockname`)<br>선이 없는 docker0 같은 브리지 → 골라지지 않음<br>WSL → 아래 "예외와 안전장치"
4. 방 번호 보여 주기: 이 컴퓨터 주소의 뒤 두 마디 → 방 번호로 크게 표시

**방 참가**

5. 방 찾기: 1초마다 UDP 물음 (서버 찾기와 같은 물음) → `255.255.255.255`와 `127.0.0.1`로 보냄 (UDP 브로드캐스트 소켓)<br>서버 찾기 스레드가 답함 → 포트, 단계, 인원, 호스트 이름으로 방을 나열
6. 방 번호 풀기: 친 방 번호의 빠진 앞부분 → 자기 주소로 채움
7. 방 확인: 들어가기 전에 그 주소에 TCP 접속을 걸어 봄 → 방이 있는지 먼저 확인 (2.5초까지, 논블로킹 `connect`)
8. 입장: 방이 있음 → TCP로 접속해 `MSG_HELLO`를 보내고 로비로 (`connect`)

**끝낼 때**

9. 정리: 프로그램이 끝남 → 띄운 서버에 `SIGTERM` (`kill`)<br>3초 뒤에도 남아 있음 → `SIGKILL` (`kill waitpid`)<br>창을 닫음(`SIGHUP`), `SIGTERM`, `SIGINT` → 같은 정리

**예외와 안전장치**

- WSL의 주소: 윈도우의 PowerShell에 물어 기본 게이트웨이가 있는 어댑터의 IPv4 주소를 씀
- WSL의 포트: 관리자 권한으로 숨어 도는 PowerShell이 포트 포워딩과 방화벽 규칙을 넣음<br>규칙 이름 "Super Syp Party (room)", 허락 창은 한 번<br>게임이 끝나면 원래대로
- 손으로 넣는 규칙("Super Syp Party"): 이름이 달라서 게임이 건드리지 않음
- 같은 포트의 포트 포워딩: 방이 열려 있는 동안 게임의 것으로 바뀜<br>손으로 걸어 둔 것 → 기억했다가 게임이 끝날 때 되돌림
- `close_range`: 띄운 서버가 클라이언트의 열린 파일을 물려받지 않게 함<br>glibc 2.34보다 옛 C 라이브러리 → 빼고 빌드
- 표시 파일: `open(O_EXCL|O_NOFOLLOW)`로 만듦

자세히: [`docs/guide.md`의 "방 만들기와 방 참가"](docs/guide.md#방-만들기와-방-참가)

### A-7. 보스전: 1페이즈 추격과 2페이즈 3D 싸움

**보스전은 두 단계입니다.**<br>1페이즈 초파리 추격은 서버가 띄운 스테이지 프로세스(`stage_run`)가 미니게임 한 라운드처럼 돌립니다.<br>2페이즈 3D 싸움은 서버의 게임 마스터가 계산하고, 클라이언트의 스레드 다섯과 워커 스레드들이 그립니다.

**보스전의 순서**

1. 갈림길 "보스전 진출!" (3초, `GATE_MS`) → 마지막 0.6초에 화면이 가운데로 줄어드는 넘김
2. 1페이즈 초파리 추격 → 서버가 `stage_run`을 자식 프로세스로 띄움 (`pipe2 fork execv`), 규칙 카드, 카운트다운, 30초, 판정
3. 추격의 판정 → 물린 사람은 탈락하지 않고 3D 싸움 체력이 하나 깎임 (3 → 2), 단계 메시지(`phase_msg_t`)의 `flags`에 `PHASE_F_CHASE`
4. 결전 장소 뽑기 → 서버가 판의 씨앗으로 맵 셋 가운데 하나를 정해(`boss_arena_pick`) 보스전 상태의 `arena` 칸에 실음, 클라이언트는 2.5초 돌림판(`BOSS_SLOT_MS`)
5. 등장 컷 WARNING과 키 안내
6. 2페이즈 3D 싸움 (3분) → 결과 → 숨은 보너스 → 랭킹<br>초파리를 쓰러뜨린 마지막 일격의 주인 → 서버의 `finish_boss`가 보스전 점수에 막타 +30을 더함, 클라이언트에는 쓰러뜨림 사건의 `who`로 알림 (통신 규격 버전 12를 바꾸지 않음)

- 추격 스테이지를 띄우지 못하거나 도중에 죽음 → 판정 없이 체력을 깎지 않고 바로 3D 싸움
- 추격 도중에 나가 돌아오지 않은 사람 → 물린 것으로 치고 3D 싸움에서 빠짐
- 이 순서와 고장 → `tests/scn_phase2.c`가 검사, 도중에 끊겼다 다시 붙기 → `tests/scn_rejoin.c`
- 길이: `boss/config.ini`의 `chase_ticks`(600틱 = 30초, 0이면 추격 없이 바로 3D 싸움), `ticks`(3600틱 = 3분)
- 게임 규칙: [E-9](#e-9-보스전-1페이즈-추격-규칙)

**3D 싸움 그리기**

- **클라이언트의 스레드 다섯** 수신, 입력, 그리기, 터미널 내보내기, 소리
- 픽셀 그림: 줄 단위로 잘라 워커 스레드들이 같이 그림
- 벽: 레이캐스팅
- 화면: 터미널에 픽셀 그림(Sixel)이나 글자 칸으로 내보냄
- 맵: 경북대 셋 (IT대학 강의실, 일청담 광장, 밤의 실습실), 벽과 상자의 자리와 싸움의 계산은 같고 칠하는 것만 다름 (`boss/boss_view_hd.c`의 맵 셋 부분)
- 초파리: 타원체, 둥근 막대, 얇은 판을 픽셀마다 광선으로 맞혀 그림 (`boss/boss_view_hd.c`)
- 다른 참가자: 로비의 사람을 입체로 옮긴 모형, 윗옷은 참가자 색
- 파리채: 오른쪽에서 조준점을 지나 왼쪽으로 크게 휘두름 (1인칭과 3인칭이 같은 시간표)
- 왼쪽 위의 뇌: 미니게임과 같은 도는 입체 뇌와 반응 막대, 이름 곁에 "진짜 뇌" 또는 "가짜 뇌"

### A-8. 에어팟

게임을 조작하는 장치를 직접 읽습니다.<br>에어팟 프로의 머리 움직임 센서를 **블루투스 소켓으로 직접 읽어** 보스전의 시선과 미니게임의 키로 씁니다.<br> 마우스 장치(`/dev/input/eventN`)도 장치 파일에서 직접 읽습니다([A-3](#a-3-기능별로-쓴-시스템-콜)의 마우스 장치).

<p align="center"><img src="docs/img/fig_d_devices.png" width="900" alt="게임을 조작하는 장치를 직접 읽는다. 라이브러리 없이 커널의 블루투스 소켓과 장치 파일로 읽어 게임의 시선과 키로 쓴다. 에어팟 프로의 머리 움직임(L2CAP 소켓, 표본은 1초에 50번): 에어팟 센서에서 L2CAP 소켓으로 패킷 읽기(입력 스레드가 하나씩 읽음, recv, airpods_parse), 고개 각도(좌우로 돈 각도 airpods_yaw, 숙인 각도 airpods_nod), 그 뒤 보스전에서는 시선 돌리기(look_turn, 마우스 대신), 미니게임에서는 A D W S 키(headkeys_step, MSG_INPUT으로 올림). 마우스 장치(리눅스로 부팅한 컴퓨터에서 동작): /dev/input/eventN을 --mouse-dev로 지정, 장치 파일에서 struct input_event를 직접 읽고 ioctl(EVIOCGNAME), 보스전 시선으로 씀"></p>

| 기능 | 입력 | 결과 |
|---|---|---|
| 보스전 시선 | 에어팟을 착용 후 고개를 돌린 만큼 | 보스전에서 사용자 시점이 움직이는 기능 (마우스 대신) |
| 미니게임 키 | 고개를 오른쪽·왼쪽으로 돌림, 숙임, 듦 | 키보드와 같은 <kbd>D</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>W</kbd> 키 누름 (보스전 1페이즈 추격도 같음) |
| 서버와 스테이지 | 고개 키도 키보드로 누른 것과 같은 `MSG_INPUT` | 서버와 스테이지는 그대로 |
| 켜고 끄기 | 설정의 "고개로 움직이기"가 꺼짐 | 미니게임의 고개 키만 꺼짐 (보스전 시선은 그대로) |

**읽는 순서**

1. 설정 화면(`ui/pods_setup.c`) → 찾기, 페어링, 채널 열기, 센서 켜기 뒤 열린 채널을 게임에 넘겨줌 (L2CAP의 PSM 0x1001, 표본은 1초에 50번)
2. 클라이언트의 입력 스레드 → `recv`로 패킷을 하나씩 읽음
3. `airpods_parse` → 자세, 회전 빠르기, 중력을 꺼냄
4. `airpods_yaw` → 좌우로 돈 각도 (회전 빠르기에서 중력 방향 축의 성분만 꺼내 시간으로 곱함)
5. `airpods_nod` → 숙인 각도 (표본에 실린 중력의 방향에서 바로 구함)
6. 보스전 → 돈 각도로 시선을 돌림(`look_turn`), 미니게임 → `headkeys_step`이 두 각도를 <kbd>A</kbd> <kbd>D</kbd> <kbd>W</kbd> <kbd>S</kbd> 키로 바꿔 `MSG_INPUT`으로 올림

**머리 움직임 읽기 (소켓)**

- 라이브러리: **블루투스 라이브러리 없이 커널의 소켓만 사용**
- `setsockopt`: 암호화 수준과 받는 크기 한도 지정
- L2CAP 채널: 기다리지 않고 엶 (접속을 걸어 두고 `poll`로 열렸는지 확인)
- 센서를 켜는 패킷 다섯: 정해진 간격을 두고 한 걸음에 하나씩 보냄

**에어팟 설정 화면.** 입장 화면의 "3 에어팟 연결하기"에서 어댑터 확인, 찾기, 페어링, L2CAP 채널 열기를 모두 처리합니다.

- 화면: 고개를 따라 도는 눈금판<br>미니게임이 받을 <kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd>가 고개를 따라 빛남
- 끄덕임 배우기: 고개를 숙일 때 중력의 방향이 어느 쪽으로 움직이는지를 한 번 배움
- 페어링: 블루투스 데몬이 함, 데몬에게는 D-Bus로만 말을 걸 수 있음
- `bluetoothctl`을 쓰는 까닭: D-Bus 구현 대신 데몬과 같이 깔리는 `bluetoothctl`을 자식 프로세스로 띄움<br>명령을 한 줄씩 보내고 찍히는 글을 읽음<br>색 코드, 프롬프트, 중간에서 잘린 줄은 가려냄
- 순서: 화면을 그릴 때마다 한 걸음씩 나아가는 상태 기계 (화면이 멈추지 않음)
- 어댑터 확인: 커널에서 직접 봄<br>어댑터가 없으면 데몬이 뜨지 않아 `bluetoothctl`이 쓸 만한 말을 하지 않음
- 한 번 연결한 에어팟: `~/.ssp_airpods`에 적어 둠 (배운 끄덕임도 같이)<br>다음부터 어댑터가 이미 리눅스에 있으면 스스로 다시 연결, WSL에서 어댑터가 윈도우에 있으면 메뉴에 "고개 인식: 3 연결"

**WSL에서 어댑터 넘겨받기.** WSL에서는 커널에 블루투스 어댑터가 없거나 데몬이 꺼져 있을 수 있습니다.<br>그래서 설정 화면이 윈도우에서 어댑터를 넘겨받습니다.<br>넘겨받기 전에 먼저 묻습니다: 입장 화면에서 <kbd>3</kbd> → 안내 화면에서 <kbd>ENTER</kbd>로 계속 / <kbd>Q</kbd> 취소.<br>고개 인식을 켠 동안 블루투스 헤드셋 소리는 끊기고 소리는 PC 스피커나 유선 이어폰으로 나옵니다.<br>게임을 끄면 블루투스를 돌려줍니다.

- 묻기: 어댑터가 윈도우에 있을 때만 안내 판 (`ui/pods_setup.c`의 `PODS_ASK`), 취소하면 아무것도 건드리지 않음
- 넘겨받기: 윈도우 프로그램(`usbipd.exe`, `winget.exe`, `powershell.exe`, `wsl.exe`)을 자식 프로세스로 셸 없이 띄움<br>어댑터를 넘겨받고 데몬을 켬 (WSL은 리눅스에서 윈도우의 .exe를 띄울 수 있음)
- 필요할 때: usbipd를 깔고 허락을 받음
- 진행: 화면이 멈추지 않게 한 걸음씩
- 넘겨받아 쓰는 동안: 입장 화면과 로비에 "고개 인식 켜짐 · 블루투스 소리 꺼짐"
- 끝날 때: 게임이 넘겨받은 어댑터를 돌려줌 (보통의 끝, 창 닫힘 `SIGHUP`, `SIGTERM`, `SIGINT` 모두)
- 사람이 할 일: 안내 화면에서 <kbd>ENTER</kbd>, 윈도우의 허락 창에서 "예" (허락 창은 컴퓨터마다 처음 한 번)

자세히: [`docs/guide.md`의 "에어팟"](docs/guide.md#에어팟), ["WSL에서 어댑터 넘겨받기"](docs/guide.md#wsl에서-어댑터-넘겨받기)

### A-9. 코드에서 찾는 곳

위에 나온 기능마다 구현한 파일과 함수입니다 (서버, 뇌, 랭킹, 클라이언트, 방, 연출, 규칙, 설정, 에어팟, 보스전, 일시 정지, 소리의 **84개 항목**).

<table>
<tr><th width="96">분야</th><th>무엇</th><th>파일과 함수</th><th>검사</th></tr>
<tr><td rowspan="8" width="96"><b>서버</b></td><td>접속 받기, 접속마다의 읽기와 쓰기</td><td><code>core/server.c</code>의 <code>accept_main</code>, <code>reader_main</code>, <code>writer_main</code></td><td></td></tr>
<tr><td>이벤트 큐와 게임 마스터</td><td><code>core/server.c</code>의 <code>ev_push</code>, <code>game_master</code></td><td></td></tr>
<tr><td>시그널 전담 스레드, 주기 타이머</td><td><code>core/server.c</code>의 <code>signal_main</code>, <code>tick_by_timer</code>, <code>main</code>의 <code>setitimer</code></td><td></td></tr>
<tr><td>스테이지 프로세스 띄우기와 파이프</td><td><code>core/server.c</code>의 <code>stage_spawn</code></td><td></td></tr>
<tr><td>스테이지 쪽의 파이프</td><td><code>core/stage_host.c</code>, <code>core/host_pipe.c</code></td><td></td></tr>
<tr><td>재접속 (서버)</td><td><code>core/server.c</code>의 <code>on_join</code>, <code>away_check</code></td><td></td></tr>
<tr><td>서버 찾기 (UDP, 서버)</td><td><code>core/server.c</code>의 <code>find_main</code></td><td></td></tr>
<tr><td>관리 창구 (FIFO), 데몬, 자원 사용량</td><td><code>core/server.c</code>의 <code>ctl_main</code>, <code>daemonize</code>, <code>log_rusage</code></td><td></td></tr>
<tr><td rowspan="7" width="96"><b>뇌</b></td><td>뇌 프로세스 띄우기, 감시, 다시 띄우기</td><td><code>core/brain_sup.c</code></td><td></td></tr>
<tr><td>공유 메모리와 세마포어, seqlock</td><td><code>brain/brain_shm.c</code>, <code>brain/brain_shm.h</code></td><td></td></tr>
<tr><td>뉴런 발화 계산</td><td><code>brain/lif.c</code></td><td></td></tr>
<tr><td>폭주를 틱 도중에 끊고 뇌 되돌리기, 배경 발화(기본 끔)</td><td><code>brain/lif.c</code>의 <code>lif_run_capped</code>, <code>lif_bg_set</code>, <code>brain/brain_real.c</code></td><td><code>tests/test_lif_bg.c</code></td></tr>
<tr><td>헛것 다가옴 (<code>phantom_rate</code>, <code>phantom_gain</code>)</td><td><code>stages/phantom.h</code>의 <code>phantom_step</code>, 쓰는 곳 <code>stages/swat/swat.c</code>, <code>stages/food/food.c</code></td><td><code>tests/test_phantom.c</code></td></tr>
<tr><td>자발적 좌우 움직임 (<code>brain_wander</code>)</td><td><code>brain/brain_real.c</code>의 <code>brain_real_wander</code>, 입구 뉴런 찾기 <code>brain/lif.c</code>의 <code>lif_top_inputs</code></td><td><code>tests/test_brain_wander.c</code></td></tr>
<tr><td>뇌 자료 받기, 뉴런 집단과 위치 만들기</td><td><code>tools/brain_data.c</code>, <code>tools/brain_groups.c</code>, 집단 표 <code>brain/brain_groups.h</code></td><td><code>tests/test_brain_groups.c</code>, <code>tests/test_brain_data.c</code></td></tr>
<tr><td width="96"><b>랭킹</b></td><td>랭킹 파일 (잠금, fsync, rename)</td><td><code>core/ranking.c</code>의 <code>ranking_append</code>, <code>compact</code>, <code>open_locked</code></td><td></td></tr>
<tr><td rowspan="8" width="96"><b>클라이언트</b></td><td>터미널 raw 모드, 창 크기 (SIGWINCH)</td><td><code>ui/term.c</code></td><td></td></tr>
<tr><td>클라이언트의 수신, 입력 스레드</td><td><code>core/client.c</code>의 <code>recv_main</code>, <code>input_main</code></td><td></td></tr>
<tr><td>클라이언트의 그리기, 내보내기 스레드</td><td><code>core/client.c</code>의 <code>run_screen</code>, <code>writer_main</code></td><td></td></tr>
<tr><td>그리기를 나눠 하는 워커 스레드</td><td><code>ui/par.c</code>의 <code>par_for</code></td><td></td></tr>
<tr><td>재접속 (클라이언트)</td><td><code>core/client.c</code>의 <code>rejoin</code></td><td></td></tr>
<tr><td>서버 찾기 (클라이언트)</td><td><code>core/client.c</code>의 <code>find_server</code></td><td></td></tr>
<tr><td>마우스 장치</td><td><code>core/client.c</code>의 <code>mouse_open</code>, <code>mouse_read</code></td><td></td></tr>
<tr><td>한글 입력 (Windows Terminal의 키 모드)</td><td><code>ui/input.c</code></td><td><code>tests/test_input.c</code></td></tr>
<tr><td rowspan="3" width="96"><b>방</b></td><td>방 만들기와 방 참가</td><td><code>ui/room.c</code>의 <code>room_tick</code></td><td><code>tests/test_room.c</code></td></tr>
<tr><td>방 번호, 끝낼 때의 정리</td><td><code>ui/room.c</code>의 <code>room_code</code>, <code>room_resolve</code>, <code>room_shutdown</code></td><td></td></tr>
<tr><td>방 만들기의 뇌 자료 받기</td><td><code>core/client.c</code>의 <code>brain_fetch_start</code></td><td></td></tr>
<tr><td rowspan="25" width="96"><b>연출</b></td><td>규칙 카드와 카운트다운 (픽셀 그림)</td><td><code>ui/card_hd.c</code></td><td><code>tests/test_card.c</code></td></tr>
<tr><td>다음 게임 돌림판, 카드를 두는 최소 시간</td><td><code>ui/card_hd.c</code>, <code>include/card_time.h</code>의 <code>CARD_REEL_MS</code>, <code>CARD_HOLD_MS</code></td><td><code>tests/test_card.c</code></td></tr>
<tr><td>규칙 카드를 부르는 곳</td><td><code>core/client.c</code>의 <code>run_screen</code></td><td></td></tr>
<tr><td>규칙 카드의 미리보기 자료</td><td><code>ui/preview.c</code>와 <code>ui/assets/preview/</code></td><td></td></tr>
<tr><td>미리보기 자료를 만드는 도구</td><td><code>tools/preview_cap.c</code></td><td></td></tr>
<tr><td>보스전 등장 컷 (픽셀 그림)</td><td><code>boss/boss_intro_hd.c</code>의 <code>boss_view_warning_hd</code></td><td></td></tr>
<tr><td>라운드가 끝나는 순간과 판정 화면의 순서 (픽셀 그림)</td><td><code>ui/fx_end.c</code>, <code>ui/result_hd.c</code></td><td><code>tests/test_fx_end.c</code></td></tr>
<tr><td>사진 판정 (붙은 단상과 초파리 선, 돋보기)</td><td><code>ui/fx_end.c</code>의 <code>fx_end_photo</code>, <code>fx_end_split</code>, <code>fx_end_lens</code></td><td><code>tests/test_fx_end.c</code></td></tr>
<tr><td>라운드의 끝과 판정 화면을 부르는 곳</td><td><code>core/client.c</code>의 <code>run_screen</code>, <code>draw_result_hd</code></td><td></td></tr>
<tr><td>진행 화면의 보상 연출 (+N, 콤보 마디 3·5·10·20·30, 역전, 마지막 10초, 하늘이 바뀌는 때, 가로지르는 큰 글자)</td><td><code>ui/fx_hud.c</code></td><td><code>tests/test_fx_hud.c</code></td></tr>
<tr><td>콤보 단계의 하늘 그림 (10 속도선, 20 밤하늘, 30 네온 전광판)</td><td><code>ui/fx_big.c</code>의 <code>fxb_combo_sky_base</code>, <code>fxb_combo_sky_fx</code>, 잇는 곳은 <code>ui/play_hd.c</code>의 <code>sky_draw</code></td><td><code>tests/test_fx_big.c</code></td></tr>
<tr><td>진행 화면의 칸 안 손맛 (실루엣, 멈춤, 도장, 알갱이, 기호)</td><td><code>ui/fx_pane.c</code>, <code>ui/fx_parts.c</code></td><td><code>tests/test_fx_pane.c</code></td></tr>
<tr><td>보스전 연출 (돌진 예고, 날갯짓 예고, 결정타 정지)</td><td><code>boss/boss_view.c</code>의 <code>boss_view_*</code>, <code>boss/boss_view_hd.c</code></td><td><code>tests/test_boss_fx.c</code></td></tr>
<tr><td>3D 싸움의 손맛 (피해 숫자, 팀 연타, 망설임 게이지, 분노, 막기 성공, 막타 찬스)</td><td><code>boss/boss_view.c</code>의 <code>boss_juice_feed</code>, <code>boss_flee_level</code>, <code>boss_rage_hp</code>, <code>boss_juice_dazed</code></td><td><code>tests/test_boss_fx.c</code></td></tr>
<tr><td>가장 큰 순간 (이긴 판정, 1등 발표, 숨은 보너스 +20, 보스 격파)</td><td><code>ui/fx_big.c</code></td><td><code>tests/test_fx_big.c</code></td></tr>
<tr><td>결전 장소 돌림판 (맵 뽑기)</td><td><code>boss/boss_view.c</code>의 <code>boss_view_slot</code>, <code>boss/boss_view_hd.c</code>의 <code>boss_view_slot_hd</code></td><td></td></tr>
<tr><td>보스전에 들어갈 때의 넘김</td><td><code>ui/fx_wipe.c</code></td><td></td></tr>
<tr><td>진행 화면의 뇌 연출 (뇌 칸, 신호선, 발화 줄, 초당 발화)</td><td><code>ui/brain_fx.c</code></td><td><code>tests/test_brain_fx.c</code></td></tr>
<tr><td>도는 입체 뇌 (점 자료 <code>ui/assets/brain_points.bin</code>)</td><td><code>ui/brain3d.c</code>, 자료를 만드는 <code>tools/brain_points.c</code></td><td><code>tests/test_brain3d.c</code></td></tr>
<tr><td>추격 단계의 바탕 (초파리가 가까울수록 붉게)</td><td><code>ui/fx_big.c</code>의 <code>fxb_chase_backdrop</code></td><td></td></tr>
<tr><td>뇌 집단의 자리 표</td><td><code>ui/brain_spots.h</code></td><td></td></tr>
<tr><td>등장 컷의 뇌 그림, 글자 찍기</td><td><code>ui/brain_art.c</code>, <code>ui/art.c</code>, <code>ui/art_grid.h</code></td><td></td></tr>
<tr><td>그림의 도형</td><td><code>ui/hd.c</code>의 <code>hd_capsule</code>, <code>hd_polyline</code>, <code>hd_rrect_stroke</code></td><td></td></tr>
<tr><td>뇌 그림 자료</td><td><code>ui/assets/brain_front.bin</code> (형식은 <code>ui/brain_art.c</code>의 주석)</td><td></td></tr>
<tr><td rowspan="10" width="96"><b>규칙</b></td><td>마지막 10초 1.2배, 연장전</td><td><code>core/late.h</code></td><td><code>tests/test_late.c</code>, <code>tests/scn_rules.c</code></td></tr>
<tr><td>1.2배를 붙이는 곳</td><td><code>core/stage_host.c</code>의 <code>host_play</code></td><td></td></tr>
<tr><td>골든 타임 (때 고르기, 두 배 더하기)</td><td><code>core/late.h</code>의 <code>gold_pick</code>, <code>gold_apply</code>, 서버의 <code>--gold=</code>는 <code>core/server.c</code>의 <code>stage_spawn</code></td><td><code>tests/test_late.c</code></td></tr>
<tr><td>꼴찌 역전 찬스</td><td><code>core/chance.h</code>의 <code>chance_pick</code>, <code>chance_bonus</code></td><td><code>tests/test_chance.c</code></td></tr>
<tr><td>연장전</td><td><code>core/server.c</code>의 <code>round_over</code>, <code>start_overtime</code>, <code>ot_frame</code></td><td></td></tr>
<tr><td>숨은 보너스</td><td><code>core/awards.h</code></td><td><code>tests/test_awards.c</code>, <code>tests/scn_rules.c</code></td></tr>
<tr><td>숨은 보너스를 정하는 곳</td><td><code>core/server.c</code>의 <code>give_awards</code></td><td></td></tr>
<tr><td>숨은 보너스 공개 화면, 오가는 조명</td><td><code>ui/award_show.c</code>의 <code>award_show_path</code></td><td><code>tests/test_awards.c</code></td></tr>
<tr><td>랭킹의 새 기록 줄 오르기</td><td><code>core/toplist.c</code>의 <code>toplist_climb_pos</code></td><td><code>tests/test_ranking.c</code></td></tr>
<tr><td rowspan="3" width="96"><b>설정</b></td><td>설정 (<code>~/.ssp_prefs</code> 읽고 쓰기)</td><td><code>ui/prefs.c</code>의 <code>prefs_key</code></td><td><code>tests/test_prefs.c</code></td></tr>
<tr><td>설정 화면의 그림</td><td><code>core/scenes.c</code>의 <code>scene_prefs</code>, <code>ui/art.c</code>의 <code>art_prefs</code></td><td></td></tr>
<tr><td>고개 감도</td><td><code>ui/pods_setup.c</code>의 <code>pods_setup_set_gain</code></td><td></td></tr>
<tr><td rowspan="7" width="96"><b>에어팟</b></td><td>L2CAP 채널 열기, 패킷, 고개가 돈 각도</td><td><code>ui/airpods.c</code></td><td><code>tests/test_airpods.c</code></td></tr>
<tr><td>숙인 각도</td><td><code>ui/airpods.c</code>의 <code>airpods_nod</code></td><td><code>tests/test_headkeys.c</code></td></tr>
<tr><td>고개를 미니게임의 키로</td><td><code>ui/headkeys.c</code></td><td><code>tests/test_headkeys.c</code></td></tr>
<tr><td>에어팟 설정 화면의 순서</td><td><code>ui/pods_setup.c</code></td><td><code>tests/test_pods_setup.c</code></td></tr>
<tr><td><code>bluetoothctl</code> 띄우기와 출력 읽기</td><td><code>ui/btctl.c</code></td><td><code>tests/test_btctl.c</code></td></tr>
<tr><td>WSL에서 어댑터 넘겨받기와 돌려주기</td><td><code>ui/wslbt.c</code></td><td><code>tests/test_wslbt.c</code></td></tr>
<tr><td>클라이언트의 에어팟 읽기</td><td><code>core/client.c</code>의 <code>pods_open</code>, <code>pods_read</code></td><td></td></tr>
<tr><td rowspan="7" width="96"><b>보스전</b></td><td>보스전의 순서 (갈림길, 추격, 3D 싸움)</td><td><code>core/server.c</code>의 <code>start_chase</code>, <code>chase_abort</code>, <code>start_boss</code>, <code>boss_step</code>, <code>finish_boss</code></td><td><code>tests/scn_phase2.c</code>, <code>tests/scn_boss.c</code></td></tr>
<tr><td>1페이즈 추격 (할 일 알림, 입력 기억, 멀어지기, 물리는 장면)</td><td><code>stages/run/run.c</code>, 수치는 <code>stages/run/config.ini</code></td><td><code>tests/test_run_cue.c</code>, <code>tests/test_run_bite.c</code></td></tr>
<tr><td>3D 싸움의 규칙, 초파리의 몸, 맵 뽑기</td><td><code>boss/boss.c</code>(<code>boss_arena_pick</code>), <code>boss/body.c</code></td><td><code>tests/test_boss.c</code>, <code>tests/test_body.c</code></td></tr>
<tr><td>막타 +30</td><td><code>boss/boss.c</code>의 <code>boss_last_bonus</code>, 더하는 곳은 <code>core/server.c</code>의 <code>finish_boss</code></td><td><code>tests/test_boss.c</code></td></tr>
<tr><td>살금살금 (<kbd>Shift</kbd>를 누른 채 이동)</td><td><code>boss/sneak_want.h</code></td><td><code>tests/test_sneak_want.c</code></td></tr>
<tr><td>맵 셋의 그림</td><td><code>boss/boss_view_hd.c</code>의 맵 셋 부분</td><td></td></tr>
<tr><td>병렬 훈련</td><td><code>tools/bossbot.c</code>의 <code>train</code></td><td></td></tr>
<tr><td rowspan="2" width="96"><b>일시 정지</b></td><td>혼자인지, 진행 중인지 따지고 마감을 없애고 다시 잇기</td><td><code>core/server.c</code>의 <code>pause_allowed</code>, <code>pause_start</code>, <code>pause_resume</code></td><td><code>tests/scn_pause.c</code></td></tr>
<tr><td>ESC 키 가려내기 (0x1b 뒤 40ms 동안 바이트가 없을 때만)</td><td><code>ui/input.c</code>의 <code>input_esc_alone</code></td><td><code>tests/test_input.c</code></td></tr>
<tr><td rowspan="5" width="96"><b>소리</b></td><td>소리 스레드, 섞기, 목소리 조각</td><td><code>ui/snd.c</code>, <code>ui/snd_mix.c</code></td><td><code>tests/test_snd.c</code></td></tr>
<tr><td>PulseAudio에 UNIX 도메인 소켓으로 붙기</td><td><code>ui/snd_pa.c</code></td><td><code>tests/test_snd.c</code></td></tr>
<tr><td>화면 사건에 맞춰 소리 내기</td><td><code>ui/snd_cue.c</code>의 <code>snd_cue_due</code>, <code>core/client.c</code>의 <code>sound_cues</code></td><td><code>tests/test_snd.c</code></td></tr>
<tr><td>배경 음악 (합성 곡과 받은 곡)</td><td><code>ui/bgm.c</code>, 곡은 <code>ui/assets/bgm/</code></td><td><code>tests/test_bgm.c</code></td></tr>
<tr><td>소리를 들어 보는 도구</td><td><code>tools/sound_test.c</code> (<code>make sound-test</code>)</td><td></td></tr>
</table>

<p align="right"><a href="#top">↑ 맨 위로</a></p>

## B. 자동 검사

<p align="center"><img src="docs/img/banner_b.png" width="900" alt="B장 자동 검사, B-1부터 B-3까지: make test, make test-fail, 메모리 검사"></p>

<p align="center"><a href="#b-1-make-test">B-1 make test</a> · <a href="#b-2-make-test-fail">B-2 make test-fail</a> · <a href="#b-3-빌드와-메모리-검사">B-3 빌드와 메모리 검사</a></p>

`make test`(기능 검사)와 `make test-fail`(고장 상황 검사)는 둘 다 기본으로 **메모리 검사를 켠 빌드**(`build/dev`)로 실행합니다.

<p align="center"><img src="docs/img/fig_build.png" width="900" alt="make 한 번으로 실행 파일을 만들고 make test, make test-fail, make syscalls로 검사한다"></p>

### B-1. make test

**단위 검사 프로그램 45개**와 서버·봇을 실제로 띄우는 **시나리오 아홉 개**로 이루어집니다.

1. 단위 검사 45개(`tests/test_*.c`) → `tests/run_units.c`가 차례로 실행
2. 시나리오 아홉 → 아래 표

<table>
<tr><th>검사</th><th>상황</th><th>확인하는 결과</th></tr>
<tr><td><b><code>tests/scn_e2e.c</code></b></td><td>서버와 봇 접속자 2명</td><td>화면 없이 로비부터 랭킹까지 (라운드 뒤 1페이즈 추격과 5초짜리 3D 싸움 포함, 서버 로그의 차례)</td></tr>
<tr><td rowspan="2"><b><code>tests/scn_brain.c</code></b></td><td>뇌 프로세스를 <code>kill -9</code>로 죽이거나 <code>SIGSTOP</code>으로 멈춤</td><td>서버가 다시 띄우고 랭킹까지 진행</td></tr>
<tr><td>서버가 끝난 뒤</td><td>뇌와 스테이지 프로세스, <code>/dev/shm</code>의 공유 메모리가 남지 않음</td></tr>
<tr><td rowspan="4"><b><code>tests/scn_fallback.c</code></b></td><td>뇌 자료가 없음</td><td>가짜 뇌로 바꿔 판이 끝남</td></tr>
<tr><td><code>--brain-strict</code></td><td>서버가 서지 않음</td></tr>
<tr><td>진짜 뇌로 돌다가 뇌가 3번 실패</td><td>가짜 뇌로 바뀜</td></tr>
<tr><td>뇌가 한 번 죽음</td><td>같은 모델로 다시 뜸</td></tr>
<tr><td><b><code>tests/scn_boss.c</code></b></td><td>3D 싸움 도중 참가자가 나가거나 뇌가 죽거나 멈춤</td><td>판이 끝까지 진행</td></tr>
<tr><td rowspan="4"><b><code>tests/scn_phase2.c</code></b></td><td>보통 보스전</td><td>추격 → 3D 싸움의 차례, 물린 사람은 체력 2, 안 물린 사람은 3으로 3D 싸움</td></tr>
<tr><td><code>--chase=0</code>, 모두 물림</td><td>추격 없이 바로 3D 싸움, 모두 물려도 체력 2로 3D 싸움</td></tr>
<tr><td>추격 도중 스테이지를 죽임 (<code>kill -9</code>)</td><td>판정 없이 체력을 깎지 않고 3D 싸움으로</td></tr>
<tr><td>추격 도중 한 명이 나감</td><td>남은 사람으로 3D 싸움을 끝까지</td></tr>
<tr><td rowspan="2"><b><code>tests/scn_rejoin.c</code></b></td><td>미니게임, 추격, 3D 싸움 도중에 끊긴 사람이 다시 붙음</td><td>같은 자리로 끝까지, 3D 싸움에서는 같은 맵</td></tr>
<tr><td>서버가 기다려 주지 않음 (<code>--rejoin-ms=0</code>)</td><td>다시 들어온 사람이 관전자가 됨</td></tr>
<tr><td><b><code>tests/scn_verdict.c</code></b></td><td>보통 진행 (주기 타이머)</td><td>판정 화면이 정해진 3초 동안 떠 있음</td></tr>
<tr><td rowspan="3"><b><code>tests/scn_rules.c</code></b></td><td>초파리와 비긴 라운드</td><td>연장전 (먼저 1점을 낸 쪽이 승)</td></tr>
<tr><td>같은 판의 끝</td><td>숨은 보너스(아까워상), 상을 더한 랭킹 파일</td></tr>
<tr><td>비기게 만드는 법</td><td>검사용 스테이지(<code>t_tie</code>, <code>tests/fail_peer.c</code>)와 봇 2명</td></tr>
<tr><td rowspan="3"><b><code>tests/scn_pause.c</code></b></td><td>혼자 미니게임이나 3D 싸움 도중에 멈췄다가 계속</td><td>멈춘 동안 화면이 오지 않고 남은 시간이 그대로, 계속한 뒤 바로 다음 틱부터</td></tr>
<tr><td>사람이 둘</td><td>멈출 수 없음</td></tr>
<tr><td>멈춘 동안 다른 사람이 들어오거나 멈춘 사람이 나감</td><td>저절로 계속하고 끝까지</td></tr>
</table>

<details>
<summary>단위 검사 45개가 보는 것 (파일별 목록)</summary>

- `test_airpods.c`: 에어팟 요청 패킷이 공개 문서의 패킷과 바이트까지 같은가, 켤 때 다섯 패킷을 순서대로 보내는가
- `test_arcade.c`: 진행 화면과 판정 화면의 픽셀 그림: 판정 바탕의 차례, 진행 화면의 마우스 좌표, 이름 줄이기
- `test_awards.c`: 숨은 보너스: 상 셋의 기준, 공동 수상, 나간 사람, 공개 차례와 시간, 공개 화면이 뜸 뒤에만 받은 사람을 보이는가, 오가는 조명의 길(받는 사람으로만 정해지고 느려지다 멈칫한 뒤 닿는가)
- `test_bgm.c`: 배경 음악: 음 높이, 마디의 칸 수, 곡끼리 다른가, 범위와 크기, 한 바퀴 돌면 처음 칸, 곡을 바꿀 때 튐이 없는가, 세기, 끄기, 화면마다 곡이 있는가, 곡을 바꾸는 동안 소리 스레드가 섞어도 되는가
- `test_boat_chase.c`: 보트 탈출의 초파리가 뇌의 걷기 반응으로 따라붙어 점수를 내는가, 잘 저으면 달아나는가
- `test_boat_rules.c`: 보트 탈출의 규칙: 처음 몇 초는 잡히지 않는가, 봇이 내 칸 그림만 보고 제 차례의 노를 젓는가
- `test_body.c`: 초파리의 몸이 세 다리씩 번갈아 딛고, 명령만큼 걷고, 좌우 명령의 차이로 돌고, 뒤로 걷는가
- `test_boss.c`: 보스전 계산부: 벽, 무기 셋, 끈끈이, 돌진(예고 띠의 길이가 실제로 달리는 거리와 같은가), 날갯짓, 끝나는 조건, 막타 +30의 주인. 같은 입력이면 같은 결과인가
- `test_boss_fx.c`: 보스전 연출의 계산: 돌진 예고의 띠와 차오름, 날갯짓 예고, 추격을 거쳐 온 등장 컷의 한 줄, 결정타인지, 전멸 때 누구의 눈으로 볼지, 진 화면의 큰 글자, 보스전에 들어갈 때의 넘김, 피해 숫자와 팀 연타, 망설임 게이지, 분노 전환, 막기 성공, 막타 찬스
- `test_brain3d.c`: 도는 입체 뇌: 점 자료의 머리와 점 수, 명령 뉴런 집단의 중심, 틱마다 같은 만큼 돌아 2.5초에 한 바퀴, 돌린 점이 네모 밖으로 나가지 않는가
- `test_brain_compare.c`: 대조 실험 도구: 섞은 배선을 만든 난수, 뉴런마다 받는 연결 수가 그대로인가, 두 표를 나란히 놓기
- `test_brain_data.c`: 뇌 자료를 받는 도구의 sha256 (알려진 값, 나눠 넣기, 파일)
- `test_brain_fx.c`: 진행 화면의 뇌 연출: 뇌 집단의 자리가 뇌 윤곽 안에 있는가, 화면에서 초파리를 찾는가, 발화를 가려내고 묶는가
- `test_brain_groups.c`: 뇌 자료의 뉴런 집단과 위치 만들기: 세포 유형과 맛으로 고르기, 좌우, 따옴표 칸과 빈 칸과 모자란 칸, 위치를 모르는 뉴런, 빠진 집단 알아채기, 잘못된 원본
- `test_brain_wander.c`: 자발적 좌우 움직임: 0이면 논문 모델 그대로인가, 켜면 자극 없이도 좌우 방향 명령이 나오고 다른 행동은 나오지 않는가, 폭주하지 않는가 (배선 자료가 있을 때)
- `test_btctl.c`: `bluetoothctl`의 출력 읽기: 어댑터, 찾은 에어팟, 페어링의 결과
- `test_card.c`: 규칙 카드: 미리보기 자료를 만들고 읽기(깨진 파일은 읽지 않음), 게임 이름으로 찾기, 말풍선의 한 글자씩, 넘김과 카운트다운의 때, 다음 게임 돌림판이 이번 게임에 멈추는가. 여러 크기와 인원으로 그려 보기
- `test_chance.c`: 꼴찌 역전 찬스: 마지막 라운드에서만, 둘 이상이 뛸 때만, 20점 차 기준, 꼴찌가 같은 점수면 없음, 이겼을 때만 +30
- `test_combo.c`: 콤보와 보너스의 규칙(`core/combo.h`)
- `test_font.c`: UTF-8 읽기, 글자 경계에서 자르는 복사, 한글 글꼴
- `test_fx_big.c`: 가장 큰 순간의 연출: 이긴 판정·1등 발표·숨은 보너스·보스 격파의 시간표, 진 라운드·비긴 라운드·연장전 패·관전에는 뜨지 않는가, 흰 화면은 한 틱이고 밝기가 바뀌는 간격은 4틱 이상인가, 1등 발표의 북을 훑는 조명이 한 방향으로만 움직이는가, 피버와 콤보 단계(10, 20, 30)의 하늘과 큰 글자, 밤하늘의 큰 별과 전광판 전구의 깜빡임 간격
- `test_fx_end.c`: 라운드가 끝나는 순간과 판정 화면: 3초의 시간표, 원 넘김, 점수 세기와 보너스, 깜빡임, TIME UP!과 FINISH!, 이유 한 줄(연장전 패 포함), 사진 판정(3점 이하로 붙은 라운드에서만, 갈라지는 때와 돋보기)
- `test_fx_hud.c`: 진행 화면의 보상 연출: "+N"의 때와 합치기, 콤보 마디(3, 5, 10, 20, 30)와 고리, 역전의 재사용 대기, 10초 진입(연장전에는 없음), 알림 자리의 순서, 깜빡임 횟수, 칸 안쪽을 덮지 않는가, "x1.2", 라운드의 마지막 두 틱
- `test_fx_pane.c`: 칸 안 손맛: 사건 판정, 멈춤과 흔들림, 도장, 같은 칸의 흰 실루엣이 1초에 3번 이하인가, 초파리의 기호, 칸 그림에서 사람과 초파리 찾기, 알갱이, 의성어, 자국
- `test_guide.c`: 로비와 규칙 카드의 준비 안내 한 줄: 지금 누를 키, 몇 명이 눌렀는지, 저절로 시작까지 남은 초
- `test_headers.c`: 팀원용 헤더를 하나씩만 넣어도 컴파일되는가
- `test_headkeys.c`: 고개 움직임을 키로 바꾸기, 끄덕임 재기(`airpods_nod`)
- `test_input.c`: Windows Terminal이 키를 누름과 뗌으로 따로 알릴 때 한글 글자가 빠지지 않는가, 혼자 온 ESC 키와 쪼개져 온 방향키·마우스 보고를 시간으로 가르는가
- `test_late.c`: 마지막 10초 1.2배: 구간, 반올림, 사람과 초파리, 잃은 점수, 보이는 점수가 늘 느는가. 연장전의 승패. 골든 타임(때가 라운드의 20% 뒤이고 마지막 10초와 겹치지 않는가, 두 배 더하기)
- `test_lif_bg.c`: 배경 발화: 0이면 논문 모델과 발화가 같은가, 같은 씨앗이면 같은 결과인가, 폭주를 틱 도중에 끊는가(`lif_run_capped`) (배선 자료가 있을 때)
- `test_play.c`: 게임 창을 여는 도구(`make play`): 실행 파일 찾기, Windows Terminal 설정 폴더 알아내기, 프로필 넣기, 새 창 명령의 차례
- `test_phantom.c`: 헛것 다가옴: 0이면 없음, 같은 씨앗이면 같은 때, 진짜로 다가오는 것이 있으면 쉼, 세기가 다가오는 물체처럼 오름
- `test_pods_setup.c`: 에어팟 설정의 순서, 어댑터가 윈도우에 있을 때 먼저 묻는 안내. `tests/fake_bluetoothctl.c`와 socketpair로 만든 에어팟으로 봄
- `test_prefs.c`: 설정 화면: 마우스 감도의 배율, 설정 파일
- `test_ranking.c`: 역대 기록 파일: 붙이고 읽기, 정렬, 틀린 줄, 잠금, 쓰다 막혔을 때 되돌리기, 여러 프로세스가 같이 쓰기, 새 기록 줄이 맨 아래에서 4틱마다 한 줄씩 오르는가
- `test_room.c`: 방 만들기와 방 참가: 방 번호 풀기. 서버는 실제 `build/dev/server`를 띄움
- `test_run_bite.c`: 초파리 추격의 물리는 장면: 덮치는 초파리가 제때 내려앉는가, 물린 사람의 칸이 잠깐 자기 자리를 보여 준 뒤 살아 있는 사람을 따라가는가, 화면 기준의 좌우
- `test_run_cue.c`: 초파리 추격의 할 일 알림만 보고 그대로 따라 하는 사람이 어떤 씨앗, 구간, 차선에서도 장애물에 걸리지 않는가
- `test_sixel.c`: Sixel로 보낸 글자열을 직접 풀어 가상의 화면에 그리고, 원래 그림과 같은지
- `test_snd.c`: 효과음과 목소리: 합성의 주파수와 길이, 섞을 때 넘침, 좌우, 고리, PulseAudio 꾸러미의 바이트, 서버와 플레이어가 없을 때, 가짜 `paplay`로 파이프 길, 화면 사건과 들리는 때(`test_timing`, ±50ms), 사진 판정의 두구두구가 공개 순간에 끝나는가
- `test_sneak_want.c`: 살금살금: 대문자 이동 글자와 눌린 <kbd>Shift</kbd>로 판단하고, 받은 상태와 다를 때만 서버에 맞추는가
- `test_syscalls.c`: 시스템 콜을 세는 도구의 글자 다루기: 번호표 읽기, libc 이름을 커널 이름으로 바꾸기
- `test_term.c`: 창 크기가 바뀌면(`SIGWINCH`) 다음에 물을 때 새 크기가 나오는가
- `test_web_order.c`: 거미줄 탈출에서 먼저 도착한 쪽이 초파리와의 승부를 이기는가 (마지막 10초 배율을 거친 점수로)
- `test_wslbt.c`: WSL에서 어댑터 넘겨받기: `usbipd list`의 출력 읽기, 셸 없이 가짜 `usbipd`, `winget`, `powershell`, `wsl`로 넘겨받는 순서

</details>

### B-2. make test-fail

**고장 상황 12가지**를 일부러 만들어 서버와 클라이언트가 견디는지 확인합니다 (`tests/failrun.c`).

1. 스테이지를 죽임(`kill -9`)
2. 스테이지가 멈춤
3. 스테이지가 없거나 뜨자마자 죽음
4. 참가자 한 명이 도중에 나감
5. 참가자가 모두 도중에 나감
6. 읽지 않는 접속자
7. 잘못된 입력
8. 서버를 죽이고 다시 띄움
9. 접속이 16개를 넘음 · HELLO가 아주 느림 · 접속을 되풀이
10. 스레드 검사(ThreadSanitizer)
11. 남은 시간 넘기기(사람이 모두 뛰지 않게 됨)
12. 데몬으로 뜨기(`server --daemon`): 부모는 데몬이 포트를 연 뒤에 0으로 끝남 · 포트가 쓰이는 중, 이미 떠 있음, 로그를 열 수 없음 → 까닭을 찍고 0이 아닌 값으로 끝남

**새는 것을 보는 세 가지**

- 서버가 끝날 때 메모리 검사 도구가 남긴 것: 서버, 봇, 클라이언트, 스테이지의 로그
- 판이나 접속이 끝난 뒤 서버의 fd 수와 스레드 수: 1번, 9번
- 접속을 되풀이하는 동안 서버의 메모리: 9번

- 경우마다 다른 포트(4720~4731) → 동시에 돎
- 10번의 스레드 검사용 실행 파일 → `build/tsan/`에 따로 빌드

### B-3. 빌드와 메모리 검사

`make`는 메모리 검사를 켠 빌드를, `make release`는 검사 없이 최적화한 발표용 빌드를 만듭니다.

| 빌드 | 만드는 곳 | 내용 |
|---|---|---|
| 기본 (`MODE=dev`) | `build/dev/` | 메모리 검사 켬: AddressSanitizer와 UndefinedBehaviorSanitizer<br>옵션 `-fsanitize=address,undefined`<br>검사 도구(libasan, libubsan)가 없는 컴퓨터 → 저절로 검사 없이 빌드 |
| 발표용 (`make release`) | `build/release/` | 검사 없이 최적화, `assert`는 남김 |

- 컴파일 옵션 `-std=gnu11 -Wall -Wextra`, 빌드 경고 0
- 게임이 부르는 시스템 콜의 목록 → `make syscalls`

<p align="right"><a href="#top">↑ 맨 위로</a></p>

## C. 초파리 뇌

<p align="center"><img src="docs/img/banner_c.png" width="900" alt="C장 초파리 뇌, C-1부터 C-10까지: 배선 비교, 실시간 성능, 뇌에서 본 모습, 인용한 연구 4편"></p>

<p align="center"><a href="#c-1-뇌와-게임을-잇는-법">C-1 뇌와 게임을 잇는 법</a> · <a href="#c-2-뇌가-장식이-아니라는-근거">C-2 뇌가 장식이 아니라는 근거</a> · <a href="#c-3-실시간-성능">C-3 실시간 성능</a> · <a href="#c-4-뇌에서-본-모습">C-4 뇌에서 본 모습</a> · <a href="#c-5-인용한-연구와-쓴-방법">C-5 인용한 연구와 쓴 방법</a> · <a href="#c-6-인용-1-뇌의-배선-자료">C-6 인용 1</a> · <a href="#c-7-인용-2-뉴런의-발화-계산">C-7 인용 2</a> · <a href="#c-8-인용-3-행동마다-쓴-뉴런">C-8 인용 3</a> · <a href="#c-9-인용-4-몸의-수치와-걸음">C-9 인용 4</a> · <a href="#c-10-인용한-연구와-다른-점">C-10 인용한 연구와 다른 점</a></p>

### C-1. 뇌와 게임을 잇는 법

**공개된 실제 초파리 뇌 배선**으로 뉴런 하나하나의 발화를 계산합니다. 장면은 감각 뉴런의 자극이 되고, 명령 뉴런의 발화는 초파리의 움직임이 됩니다. 뇌가 도는 길의 그림: 위 요약의 [3. 초파리 뇌](#3-상대는-진짜-초파리-뇌-배선을-섞으면-움직이지-않는-초파리)

- 뇌: 공개된 실제 초파리 뇌의 배선 자료 (FlyWire v783, **뉴런 138,639개**, 연결 약 1,509만 개)
- 계산: 뉴런 하나하나의 발화를 0.1ms 간격으로 계산 (논문의 식)
- 넣는 것: 다가오는 것, 보이는 물체, 맛 같은 장면 → 감각 뉴런의 자극
- 읽는 것: 몸으로 내려가는 명령 뉴런의 발화 → 초파리를 움직임
- 뇌가 정하는 것: 언제 뛰어오를지, 어느 쪽으로 걸을지, 먹을지<br>날면서 어느 쪽으로 꺾을지, 언제 벽에 내려앉을지
- 몸: 뇌 자료에는 몸의 신경계가 없음<br>다리 여섯의 걸음 → 공개된 초파리 몸 모형 연구의 식으로 만든 생성기가 냄<br>딛는 다리가 용수철로 몸을 밂
- 한계: 날갯짓과 공기의 힘은 계산하지 않음<br>돌진 같은 보스의 공격은 게임 규칙
- 우리가 더한 것: 자극이 없을 때의 자발적 좌우 움직임 (보트 탈출과 3D 싸움에서만 켬), 무작위한 헛것 다가옴 (파리채 피하기와 음식 골라 먹기) ([C-10](#c-10-인용한-연구와-다른-점))
- 화면에서 보이는 것: 실제 뉴런 위치로 찍은 입체 뇌가 2.5초에 한 바퀴 돌며 발화한 곳이 빛남, 옆에 뇌 전체의 초당 발화 수
- 잰 값과 가정의 구분: [`docs/brain-notes.md`](docs/brain-notes.md)에 항목마다

가져온 자료와 식의 출처: [C-5. 인용한 연구와 쓴 방법](#c-5-인용한-연구와-쓴-방법)

### C-2. 뇌가 장식이 아니라는 근거

**배선을 섞으면 초파리가 반응하지 않습니다.** 같은 시뮬레이터에 배선만 섞은 뇌를 넣어 비교했습니다(`make brain-compare`). 뉴런 수, 연결 수, 뉴런마다의 연결 수, 세기와 부호는 그대로 두고 "어느 뉴런으로 가는가"만 뒤섞었습니다.

<p align="center"><img src="docs/img/fig_d_wiring.png" width="900" alt="진짜 배선과 섞은 배선의 비교. 명령 뉴런의 발화(초당): 왼쪽에서 다가올 때 도약 뉴런 195 대 0, 오른쪽 회전 뉴런 15 대 0, 양쪽에서 다가올 때 후진 뉴런 24.4 대 0, 단맛일 때 먹기 뉴런 66 대 0. 예제 게임(돌 피하기)에서 초파리의 점수(시드 10개, 120점 만점): 101 ± 12 대 27 ± 17"></p>

<p align="center"><sub>진짜 배선 / 섞은 배선. 왼쪽에서 다가옴: 도약 뉴런 / 오른쪽 회전 뉴런의 발화(초당) 195 / 15 대 0 / 0 · 양쪽에서 다가옴: 후진 뉴런 24.4 대 0 · 단맛: 먹기 뉴런 66 대 0 · 예제 게임(돌 피하기)에서 초파리의 점수 (시드 10개, 120점 만점) 101 ± 12 대 27 ± 17</sub></p>

섞은 뇌의 초파리는 한 번도 움직이지 않았습니다. 27점은 가만히 서 있을 때의 점수입니다.

게임 안에서도 뇌의 반응이 그대로 보입니다. 3D 싸움에서 초파리 머리 위의 망설임 게이지는 서버가 보낸 뇌의 달아남 반응(`rate[BR_ESCAPE]`)과 뛰어오르는 기준선을 그대로 그립니다. 반응이 기준을 넘으면 "도망!"이 뜨고 초파리가 실제로 뛰어오릅니다.

말할 수 있는 것은 "반응이 뉴런 모델이 아니라 배선에서 나온다"까지입니다. 연결의 75%만 섞은 뇌는 여전히 99점을 냈습니다. 그러니 "배선 하나하나가 정확해야 한다"고는 말할 수 없습니다.

### C-3. 실시간 성능

뇌는 실시간으로 돕니다. 한 틱(게임 50ms 분량) 계산이 평균 4.5~5.2ms이고, **늦거나 건너뛴 틱은 0**입니다.

<p align="center"><img src="docs/img/fig_d_perf.png" width="900" alt="실시간 성능(발표 구성: 발표용 빌드, 진짜 뇌, 참가자 3명과 관전자 1명, 8코어 컴퓨터 한 대). 뇌의 한 틱 계산(게임 시간 50ms 분량): 미니게임 평균 4.5~5.2ms 최대 15ms, 보스전 평균 4.6ms 최대 20ms. 늦거나 건너뛴 틱 0. 화면이 접속자에게 도착한 수: 미니게임 400장 중 399~400장, 보스전 600장 중 600장. CPU: 뇌 7.4%, 서버 0.8%, 클라이언트 0.6%. 메모리: 뇌 92MB, 나머지는 각각 2.5~3.5MB"></p>

<p align="center"><sub>뇌의 한 틱 계산: 미니게임 평균 4.5~5.2ms, 최대 15ms · 보스전 평균 4.6ms, 최대 20ms · 늦거나 건너뛴 틱 0 · 화면 도착: 미니게임 400장 중 399~400장, 보스전 600장 중 600장 · CPU: 뇌 7.4%, 서버 0.8%, 클라이언트 0.6% · 메모리: 뇌 92MB, 나머지는 각각 2.5~3.5MB</sub></p>

**잰 조건**

- 잰 날: 11월 29일, 발표 구성으로 다시 잼
- 발표 구성: 발표용 빌드, 진짜 뇌, 참가자 3명과 관전자 1명, 8코어 컴퓨터 한 대
- 잰 구간: 미니게임 2라운드와 보스전 30초

- 실험 기록과 그 밖의 결과: [`docs/brain-notes.md`](docs/brain-notes.md) (맛 뉴런을 하나씩 켠 결과, 폭주 상태, 상수를 바꿔도 반응이 유지되는가)

### C-4. 뇌에서 본 모습

행동마다 자극을 넣고 반응을 읽는 뉴런을 우리 모형에서 직접 찍은 그림입니다. 그 뉴런을 고른 근거: [C-8](#c-8-인용-3-행동마다-쓴-뉴런)

<table>
<tr>
<td width="50%" align="center"><img src="docs/img/brain_escape.png" width="430" alt="뛰어올라 달아나기: 왼쪽 눈의 LC4, LPLC2에 넣은 자극과 양쪽 DNp01의 발화"><br><b>뛰어올라 달아나기</b><br><sub>넣은 자극: 왼쪽 눈의 LC4, LPLC2<br>읽은 뉴런: 양쪽 거대 섬유 뉴런(DNp01)</sub></td>
<td width="50%" align="center"><img src="docs/img/brain_airturn.png" width="430" alt="날면서 피해 꺾기: 같은 자극에서 반대쪽 DNp06이 켜진 모습"><br><b>날면서 피해 꺾기</b><br><sub>넣은 자극: 같은 자극<br>읽은 뉴런: 좌우의 DNp06 (자극의 반대쪽이 켜짐)</sub></td>
</tr>
<tr>
<td width="50%" align="center"><img src="docs/img/brain_walk.png" width="430" alt="앞으로 걷기: 왼쪽 눈의 LC9에 넣은 자극과 왼쪽 DNp09의 발화"><br><b>앞으로 걷기</b><br><sub>넣은 자극: 왼쪽 눈의 LC9<br>읽은 뉴런: 왼쪽 걷기 명령 뉴런(DNp09)</sub></td>
<td width="50%" align="center"><img src="docs/img/brain_steer.png" width="430" alt="방향 전환: 같은 자극에서 왼쪽 DNa02의 발화"><br><b>방향 전환</b><br><sub>넣은 자극: 같은 자극<br>읽은 뉴런: 왼쪽 방향 전환 뉴런(DNa02)</sub></td>
</tr>
<tr>
<td width="50%" align="center"><img src="docs/img/brain_backward.png" width="430" alt="뒤로 걷기: 양쪽 눈의 LC4, LPLC2에 넣은 자극과 MDN의 발화"><br><b>뒤로 걷기</b><br><sub>넣은 자극: 양쪽 눈의 LC4, LPLC2<br>읽은 뉴런: 후진 명령 뉴런(MDN)</sub></td>
<td width="50%" align="center"><img src="docs/img/brain_land.png" width="430" alt="내려앉기: 양쪽 눈의 LPLC4에 넣은 자극과 DNp07의 발화"><br><b>내려앉기</b><br><sub>넣은 자극: 양쪽 눈의 LPLC4<br>읽은 뉴런: 착지 명령 뉴런(DNp07)</sub></td>
</tr>
<tr>
<td colspan="2" align="center"><img src="docs/img/brain_feed.png" width="440" alt="먹기: 단맛 감각 뉴런에 넣은 자극과 MN9의 발화"><br><b>먹기</b><br><sub>넣은 자극: 단맛 감각 뉴런<br>읽은 뉴런: 주둥이를 내미는 운동 뉴런(MN9)</sub></td>
</tr>
</table>

<p align="center"><img src="docs/img/brain_legend.png" width="640" alt="범례: 발화 세기는 약함, 중간, 강함의 세 단계(색과 크기), 파란 테는 자극을 넣은 뉴런, 흰 고리는 반응을 읽는 뉴런"></p>

**그림 읽는 법.** 앞에서 본 뇌입니다.

- 회색 바탕: 뉴런 138,639개의 위치
- 파란 테와 "자극을 넣은 곳": 자극을 넣은 감각 뉴런
- 주황에서 밝은 노랑까지의 점: 그 자극을 0.5초 넣는 동안 우리 모형에서 실제로 발화한 뉴런 (세 단계: 약함, 중간, 강함. 강할수록 밝고 큼)
- 흰 고리와 이름표: 반응을 읽는 뉴런과 그 뉴런의 초당 발화 수 (고리 속의 색 = 발화 세기)

**고른 뉴런의 확인.** 뉴런을 고른 뒤에는 모형에서 실제로 발화하는지 재서 확인했습니다.

- 한쪽에서 다가옴: 반대쪽 DNp06만 초당 32~97번 발화
- 자료 때문에 쓰지 못한 뉴런: 비행 중 회피의 중심이라는 DNp03
- DNp03을 쓰지 못한 까닭: 이 자료에서 오른쪽 뉴런의 입력이 왼쪽의 5%뿐 → 발화하지 않음

- 그림 → 가져온 것이 아니라, 뉴런의 위치 자료와 모형의 발화 기록으로 직접 찍음
- 한쪽이 밝은 까닭 → 자극을 한쪽(그림의 왼쪽)에만 넣은 것이 많음 (뒤로 걷기와 내려앉기는 양쪽)

### C-5. 인용한 연구와 쓴 방법

공개된 것에서 가져온 것은 데이터 파일과 논문에 실린 식과 수치뿐입니다. **코드는 전부 직접 작성했습니다**.

- 논문에 없는 값을 정해야 할 때: 가정이라고 적음
- 게임을 위해 바꾼 값: 바꿨다고 적음
- 항목별 기록: [`docs/brain-notes.md`](docs/brain-notes.md)

| 연구와 출처 | 가져온 것 | 우리 코드 위치 |
|---|---|---|
| **[인용 1](#c-6-인용-1-뇌의-배선-자료)**<br>① [Shiu 외 2024](https://doi.org/10.1038/s41586-024-07763-9)의 [자료 파일](https://github.com/philshiu/Drosophila_brain_model)<br>(그 바탕: FlyWire v783, [Dorkenwald 외 2024](https://doi.org/10.1038/s41586-024-07558-y))<br>② [Schlegel 외 2024](https://doi.org/10.1038/s41586-024-07686-5)의 [세포 유형 표](https://github.com/flyconnectome/flywire_annotations) | ① 뉴런 목록, 뉴런 쌍마다의 시냅스 수와 부호 (데이터 파일만)<br>② 세포 유형 이름과 위치 (데이터 파일만) | ① `data/brain.bin` (Release로 배포, `tools/brain_data.c`가 받음)<br>② `tools/brain_groups.c`, `brain/brain_groups.h` |
| **[인용 2](#c-7-인용-2-뉴런의-발화-계산)**<br>[Shiu 외 2024, Nature 634:210](https://doi.org/10.1038/s41586-024-07763-9) | LIF 뉴런의 식과 상수 | `brain/lif.c` |
| **[인용 3](#c-8-인용-3-행동마다-쓴-뉴런)**<br>[von Reyn 외 2014](https://doi.org/10.1038/nn.3741), [Card와 Dickinson 2008a](https://doi.org/10.1016/j.cub.2008.07.094), [2008b](https://doi.org/10.1242/jeb.012682)<br>[Bidaye 외 2020](https://doi.org/10.1016/j.neuron.2020.07.032), [Rayshubskiy 외 2025](https://doi.org/10.7554/eLife.102230), [Bidaye 외 2014](https://doi.org/10.1126/science.1249964)<br>[Kim 외 2023](https://doi.org/10.1016/j.cub.2022.12.014), [Ache 외 2019](https://doi.org/10.1038/s41593-019-0413-4) | 행동마다 자극을 넣을 감각 뉴런과 읽을 뉴런 | `brain/brain_groups.h`, `boss/boss.c` |
| **[인용 4](#c-9-인용-4-몸의-수치와-걸음)**<br>① [Mendes 외 2013](https://doi.org/10.7554/eLife.00231), [Geurten 외 2014](https://doi.org/10.3389/fnbeh.2014.00365)<br>② [Wang-Chen 외 2024](https://doi.org/10.1038/s41592-024-02497-y)<br>③ [Muijres 외 2015](https://doi.org/10.1242/jeb.114280) | ① 걷고 도는 빠르기<br>② 다리 여섯의 걸음 (진동자의 식과 상수)<br>③ 비행 중 급회전 | `boss/body.c`, `boss/config.ini` |

### C-6. 인용 1: 뇌의 배선 자료

공개 자료 파일만 받아 우리 형식(`data/brain.bin`)으로 바꿉니다. 그 저장소의 코드는 쓰지 않습니다.

| 받은 파일 | 출처 | 들어 있는 것 |
|---|---|---|
| `Connectivity_783.parquet`, `Completeness_783.csv` | [Shiu 외 2024](https://doi.org/10.1038/s41586-024-07763-9)가 공개한 [자료 파일](https://github.com/philshiu/Drosophila_brain_model) | 뉴런 138,639개의 목록, 뉴런 쌍마다의 시냅스 수와 부호(흥분, 억제) |
| `annotations.tsv` | [Schlegel 외 2024](https://doi.org/10.1038/s41586-024-07686-5)의 [세포 유형 표](https://github.com/flyconnectome/flywire_annotations) | 뉴런마다의 세포 유형 이름, 좌우, 종류(감각, 하행, 운동), 위치 |

- 첫째 자료 파일의 바탕: FlyWire v783 배선 ([Dorkenwald 외 2024](https://doi.org/10.1038/s41586-024-07558-y))
- 배선 파일: 첫째 자료를 한 번 읽어 `data/brain.bin`(보내는 뉴런별로 묶은 연결 표)으로 바꿈<br>바꾼 파일은 저장소의 Release(`brain-v783`)에 올림, 형식은 `brain/lif.c`의 `lif_open`
- 세포 유형 표: C 도구 `tools/brain_groups.c`가 게임이 쓰는 뉴런 집단을 이름으로 고름 (집단 표는 `brain/brain_groups.h`)<br>화면의 뇌 지도에는 뉴런의 위치를 씀
- 자료: `make brain-data`가 `data/`에 준비 (저장소에는 넣지 않음, 파이썬 불필요)<br>`brain.bin`은 Release에서 받아 sha256 확인<br>뉴런 목록과 세포 유형 표는 원래 주소에서 받아 C 도구로 변환

### C-7. 인용 2: 뉴런의 발화 계산

[Shiu 외 2024, Nature 634:210](https://doi.org/10.1038/s41586-024-07763-9) "A Drosophila computational brain model reveals sensorimotor processing"의 식과 상수를 `brain/lif.c`에 C로 직접 구현했습니다.

**논문**

- 계산: 뇌 전체의 배선 위에서 뉴런을 가장 단순한 모델로 계산
- 모델: LIF(leaky integrate-and-fire) 뉴런
- 보인 것: 그렇게 계산해도 실제 실험과 맞는 반응이 나옴
- 예: 단맛 감각 뉴런을 켬 → 주둥이를 내미는 운동 뉴런이 켜짐
- 시냅스: 세기는 시냅스 수에 비례, 부호는 신경 전달 물질로 정함

| 가져온 상수 | 값 |
|---|---|
| 막 시간 상수 | 20ms |
| 시냅스 시간 상수 | 5ms |
| 문턱 | -45mV |
| 휴지 전위 | -52mV |
| 발화 뒤 쉬는 시간 | 2.2ms |
| 전달 지연 | 1.8ms |
| 시냅스 하나의 세기 | 0.275mV |

**우리 구현**

- 계산 방법을 새로 짠 까닭: 게임의 한 틱(50ms)을 실시간으로 계산해야 함
- 0.1ms 한 스텝: 미분방정식의 정확한 해로 진행 (작은 걸음의 근사가 아님)
- 입력이 없어 가만히 있는 뉴런: 건너뜀 (대부분의 뉴런은 대부분의 시간에 쉬고 있어 계산량이 크게 줆)
- 발화가 1.8ms 뒤에 전달되도록: 스텝별 발화 목록을 고리 모양으로 들고 있음

**확인과 대처**

- 논문의 결과가 우리 구현에서도 나오는지: 단맛 뉴런을 켬 → 먹기 운동 뉴런(MN9)이 발화<br>쓴맛을 같이 줌 → 줄어듦
- 확인 명령과 기록: `make brain-table BRAIN=real`, brain-notes 1절
- 논문에 없는 문제: 냄새나 센 짠맛 같은 어떤 자극 → 뇌 전체가 스스로 계속 발화하는 상태에 빠짐
- 대처: 그 자극은 게임에서 쓰지 않음<br>그래도 폭주가 시작됨 → 틱이 끝나기를 기다리지 않고 5ms 사이의 발화가 3,000번 또는 그 틱의 발화가 10,000번을 넘는 순간 끊고 뇌를 처음 상태로 되돌림 (`lif_run_capped`, 그 틱도 50ms 안에 끝남, brain-notes 2절)

### C-8. 인용 3: 행동마다 쓴 뉴런

장면을 "넣는 자극" 열의 감각 뉴런 자극으로 바꿔 넣고, "읽는 뉴런" 열의 뉴런이 발화하는 정도를 읽어 초파리를 움직입니다.

| 행동 | 넣는 자극 (감각 뉴런) | 읽는 뉴런 | 근거로 삼은 연구 |
|---|---|---|---|
| 뛰어올라 달아나기 | 다가오는 것을 보는 시각 뉴런 LC4, LPLC2 | 거대 섬유 뉴런 DNp01 | [von Reyn 외 2014](https://doi.org/10.1038/nn.3741) |
| 도약의 방향과 빠르기 | | | [Card와 Dickinson 2008a](https://doi.org/10.1016/j.cub.2008.07.094), [2008b](https://doi.org/10.1242/jeb.012682) |
| 앞으로 걷기 | 물체를 보는 시각 뉴런 LC9 | 걷기 명령 뉴런 DNp09 | [Bidaye 외 2020](https://doi.org/10.1016/j.neuron.2020.07.032) |
| 방향 전환 | | 방향 전환 명령 뉴런 DNa02 | [Rayshubskiy 외 2025](https://doi.org/10.7554/eLife.102230) |
| 뒤로 걷기 | 양쪽에서 다가옴 | 후진 명령 뉴런 MDN | [Bidaye 외 2014](https://doi.org/10.1126/science.1249964) |
| 먹기 | 단맛, 쓴맛, 물, 짠맛 감각 뉴런 | 주둥이를 내미는 운동 뉴런 MN9 | [Shiu 외 2024](https://doi.org/10.1038/s41586-024-07763-9) |
| 날면서 피해 꺾기 | LC4, LPLC2 (위와 같은 입력) | 명령 뉴런 DNp06 | [Kim 외 2023](https://doi.org/10.1016/j.cub.2022.12.014) |
| 내려앉기 | 시각 뉴런 LPLC4 | 착지 명령 뉴런 DNp07 | [Ache 외 2019](https://doi.org/10.1038/s41593-019-0413-4) |

**행동마다 연구가 보인 것과 게임에서 쓰는 법**

| 행동 | 연구가 보인 것 | 게임에서 쓰는 법 |
|---|---|---|
| 뛰어올라 달아나기 | 거대 섬유는 문턱이 높고, 발화하면 하던 행동을 끊고 빠른 도약을 일으킴 | 발화 정도가 기준을 넘음 → 돌진 중이어도 뛰어오름<br>사람이 빨리 다가올수록 자극이 셈, 살금살금 다가가면 기준을 넘지 않음 |
| 도약의 방향과 빠르기 | ① 다가오는 것의 반대쪽으로 뜀(2008a)<br>② 달아나는 도약은 초당 0.48m(2008b) | ① 그 순간 뇌의 방향 출력을 합쳐 반대쪽으로 뜀<br>② 빠르기는 잰 값에 게임용 배율을 곱함 |
| 앞으로 걷기 | 이 뉴런을 켜면 앞으로 걸으며 켠 쪽으로 휨 | 보이는 사람과 먹이를 자극으로 줌<br>LC9을 고른 것은 논문이 아니라 배선에서 직접 센 결과<br>DNp09로 들어오는 연결이 가장 많은 유형이 LC9 |
| 방향 전환 | 좌우 DNa02의 차이가 도는 정도를 정함 (2024년에 사전 공개된 연구) | 좌우 발화의 차이 → 도는 빠르기 |
| 뒤로 걷기 | 이 뉴런을 켜면 뒤로 걸음 | 앞에서 다가옴 → 뒤로 물러나거나 뒤로 뜀 |
| 먹기 | 단맛은 켜고 쓴맛은 끔 | 먹이에 닿음 → 단맛 자극, 발화하면 먹음<br>먹는 중에도 빨리 다가감 → 도약 회로가 먼저 켜짐 |
| 날면서 피해 꺾기 | LPLC2와 DNp06이 비행 중 회피 회전을 일으킴 | 떠 있는 동안 좌우 발화의 차이만큼 날아가는 방향이 돎 |
| 내려앉기 | 이 뉴런을 켜면 날던 초파리가 다리 여섯을 뻗고, 끄면 착지가 줄어듦<br>날 때만 반응함 | 날아가는 쪽의 벽을 자극으로 줌, 발화하면 다리를 뻗고 그 벽에 붙음<br>LPLC4를 고른 것은 배선에서 센 결과<br>그 뉴런이 실제로 무엇을 보는지는 확인된 것이 없어서 가정 |

### C-9. 인용 4: 몸의 수치와 걸음

걷고 도는 빠르기, 다리 여섯의 걸음, 비행 중 급회전 → 연구의 수치와 식을 가져오고 게임에 맞게 배율을 곱했습니다.

| 쓴 것 | 연구 | 논문의 내용 | 게임에 넣은 값 |
|---|---|---|---|
| 걷는 빠르기 | [Mendes 외 2013](https://doi.org/10.7554/eLife.00231) | 자유롭게 걷는 초파리는 초당 7.2~44.7mm, 28mm가 가장 흔함 | 걷기 명령이 1일 때 28mm, 달아날 때 44.7mm<br>몸길이를 기준으로 게임의 칸으로 바꾸고, 사람이 따라갈 수 있게 전체에 배율 |
| 도는 빠르기 | [Geurten 외 2014](https://doi.org/10.3389/fnbeh.2014.00365) | 걷는 초파리는 짧고 빠른 회전으로 방향을 바꿈<br>한 번에 15도쯤을 0.09초쯤에 돎<br>급회전으로 보는 기준이 초당 200도 | 방향 전환 명령이 1일 때 초당 200도 |
| 다리 여섯의 걸음 | [Wang-Chen 외 2024](https://doi.org/10.1038/s41592-024-02497-y) (NeuroMechFly v2) | 다리마다 진동자를 두고 서로 맞물려 세 다리씩 번갈아 딛음<br>뇌의 좌우 두 명령이 보폭과 방향을 정함 | 진동자의 식과 상수 (`boss/body.c`에 직접 구현)<br>맞물리는 세기(10), 따라가는 빠르기(20)<br>발을 드는 구간 (앞 2.37, 가운데 2.23, 뒤 1.95 라디안)<br>그 모형의 코드와 물리 엔진은 쓰지 않음 |
| 비행 중 급회전 | [Muijres 외 2015](https://doi.org/10.1242/jeb.114280) | 몸을 옆으로 기울여 도는 회전, 0.05초쯤에 90도쯤 | 꺾을 때 도는 쪽으로 몸을 기울여 그림<br>초당 1000도에 게임용 배율을 곱함 |

### C-10. 인용한 연구와 다른 점

게임을 위해 연구와 다르게 한 것입니다.

| 무엇 | 연구 | 게임 |
|---|---|---|
| 걸음의 빈도 | 초당 12걸음 | 4.5로 낮춤 (초당 20장인 화면에서 걸음이 보이게) |
| 몸의 힘 계산 | 관절, 근육, 날갯짓, 공기의 힘 | 평면 위의 몸 하나와 용수철 다리 여섯으로 줄임 |
| 비행 중 회피 뉴런과 착지 뉴런 | 날 때만 반응 | 이 뇌 모델은 날고 있는지를 모름<br>떠 있을 때만 그 뉴런을 읽는 것은 게임 쪽이 함 |
| 돌진, 날갯짓으로 밀어내기, 가장 오래 떠 있는 시간 | — | 연구가 아니라 게임 규칙 |
| 자발적 좌우 움직임 (우리가 더한 것) | 논문의 모델은 기저 발화가 0이라 자극이 없으면 뇌가 조용함 | 방향 전환 명령 뉴런 DNa02에 흥분성 시냅스를 가장 많이 보내는 뉴런 좌우 다섯씩에만 평균으로 돌아오는 작은 무작위 입력(시간 상수 1초)을 넣음<br>방향 명령은 넣지 않고 뇌가 계산해서 냄<br>설정 파일의 `brain_wander`: 보트 탈출과 3D 싸움은 1.0, 나머지는 0 (0이면 논문의 모델 그대로)<br>잰 결과(봇, 같은 씨앗): 폭주 0번, 점수와 승률은 거의 같음 (`docs/brain-notes.md` 6절) |
| 헛것 다가옴 (우리가 더한 것) | 감각 입력은 실험에서 준 자극뿐 | 파리채 피하기와 음식 골라 먹기에서 무작위한 때에 한쪽에서 무언가 다가오는 것으로 쳐서, 진짜 물체와 같은 다가옴 자극으로 뇌에 넣음 (바람이나 지나가는 그림자처럼)<br>뇌가 반응하면 초파리가 0.3초 움찔만 함 (쿨다운 없음, 점수와 진짜 회피에는 영향 없음), 진짜 자극이 들어가는 틱에는 쉼<br>설정 `phantom_rate` 2.0(초당), `phantom_gain` 0.6, 0이면 끔 (`stages/phantom.h`) |
| 배경 발화 | 기저 발화 0 | 기능은 있으나 기본은 끔 (`SSP_BRAIN_BG_HZ`)<br>뉴런당 0.001~0.01Hz만 넣어도 몇 초 안에 폭주해서 게임에서는 쓰지 않음 (brain-notes 2절) |
| 폭주 | 다루지 않음 | 틱 도중에 끊고 뇌를 처음 상태로 되돌림 ([C-7](#c-7-인용-2-뉴런의-발화-계산)) |

<p align="right"><a href="#top">↑ 맨 위로</a></p>

## D. 프로포절에서 바뀐 점

<p align="center"><img src="docs/img/banner_d.png" width="900" alt="D장 프로포절에서 바뀐 점, D-1부터 D-3까지: 큰 줄기, 항목 11가지, 바꾼 이유"></p>

<p align="center"><a href="#d-1-큰-줄기">D-1 큰 줄기</a> · <a href="#d-2-항목별-비교">D-2 항목별 비교</a> · <a href="#d-3-바꾼-이유">D-3 바꾼 이유</a></p>

### D-1. 큰 줄기

가장 큰 변화는 겨루는 상대를 사람끼리에서 초파리 뇌 시뮬레이터로 바꾼 것입니다. 나머지 변화는 대부분 여기서 따라 나왔습니다. 프로포절(11월 10일)에서는 "여럿이 하는 터미널 파티 게임"을 만들겠다고 했습니다. 주제와 뼈대(로비, 프로세스로 떼어 낸 미니게임, 랭킹, 재접속)는 그대로입니다.

- **계획대로 한 것**
    - 다중 접속 로비
    - `fork`와 `execv`로 띄운 미니게임 프로세스 (죽거나 멈추면 그 라운드만 무효)
    - 서버를 다시 띄워도 남는 역대 10위 랭킹
    - 세션 토큰으로 점수를 이어받는 재접속
    - `SO_REUSEADDR`와 `TCP_NODELAY`, 터미널 raw 모드, 시그널 전담 스레드
    - 약속한 "게임을 `kill -9`로 죽여도 파티가 이어지는 것" → `make test-fail`의 1번이 확인
- **계획에 없었는데 넣은 것**
    - 초파리 뇌 프로세스와 감시, 재시작, 가짜 뇌 전환
    - 보스전(1페이즈 추격, 2페이즈 3D 싸움), 관전, 혼자일 때 일시 정지
    - 소리: 효과음, 배경 음악, 목소리 (PulseAudio에 UNIX 도메인 소켓으로 직접 붙는 소리 스레드)
    - 같은 망의 서버 찾기(UDP), 관리 창구(FIFO), 데몬
    - 타이머 틱, 병렬 자가 대전 훈련
    - 서버의 스레드 → 다섯 종류에서 여덟 종류로
- 넣지 못한 것: 한글 채팅, 지연 보정 판정, USB 게임패드 (까닭: [D-3](#d-3-바꾼-이유))

### D-2. 항목별 비교

프로포절의 계획 11가지와 실제로 만든 것입니다. 번호는 D-3의 이유와 같습니다.

| # | 프로포절의 계획 | 실제로 만든 것 |
|---|---|---|
| 1 | 사람끼리 겨루는 미니게임 6개 | 초파리와 겨루는 미니게임 6개, 보스전(1페이즈 초파리 추격, 2페이즈 3D 싸움) |
| 2 | 최대 8명 | 참가 3명, 그 뒤로 들어오면 관전. 접속은 16개까지 |
| 3 | 30초 게임, 개인전·팀전·협동전 점수 | 20초 게임 4라운드. 초파리보다 낮으면 기회(3개)가 하나 줄어듦 |
| 4 | 판정은 접속자마다 지연(RTT)을 재서 보정 | 넣지 않음, 서버가 50ms 틱마다 받은 입력으로 계산 |
| 5 | 화면은 공유 메모리, 입력과 결과는 파이프 | 스테이지와 서버 사이는 화면까지 모두 파이프 |
| 6 | USB 게임패드(`/dev/input`)를 꽂으면 참가 | 마우스 장치와 에어팟을 보스전의 시선으로 씀 |
| 7 | 한글 채팅 | 넣지 않음 |
| 8 | 랭킹은 매번 임시 파일에 쓰고 `rename` | 평소에는 잠그고(`flock`) 끝에 붙인 뒤 `fsync` |
| 9 | 시그널 스레드가 종료 때 점수를 저장 | 시그널 스레드는 받은 것을 게임 마스터에게 넘김 |
| 10 | `flock`으로 서버가 두 개 뜨는 것을 막음 | 같은 포트는 `bind`가 막음 |
| 11 | 폴더에 넣으면 게임이 자동으로 추가 | 빌드는 `stages/` 아래 폴더를 자동으로 잡음 |

### D-3. 바꾼 이유

항목마다 바꾼 이유입니다. 번호는 D-2 표와 같습니다.

**1. 미니게임.** 게임 주제는 흔해서 세부 기능과 구현 방식에서 차이를 내야 했습니다. 실제 배선으로 계산한 뇌를 상대로 두면 따로 도는 계산 프로세스, 공유 메모리, 감시와 재시작처럼 수업 내용을 쓸 자리가 늘어납니다. 게임은 뇌에 실제로 있는 반응(다가오면 달아남, 단맛에 먹음, 물체로 걸어감)을 쓰는 것으로 다시 골랐습니다.

- 계획한 6개: 두더지 잡기, 치킨 게임, 줄다리기, A/B 밸런스, 동시 박수, 카드 암기
- 만든 6개: 돌 피하기, 파리채 피하기, 거미줄 탈출, 음식 골라 먹기, 플래핑 플라이, 보트 탈출

**2. 인원.** 화면을 초파리, 나, 다른 참가자로 나눠 한 터미널에 같이 그립니다. 3명을 넘으면 칸이 너무 작아집니다.

**3. 점수 방식.** 라운드마다 초파리의 점수와 견주고, 협동은 보트 탈출과 보스전에서 합니다. 상대가 초파리가 되면서 팀끼리 겨루는 방식이 필요 없어졌습니다. 짧은 게임이 빠르게 이어지는 쪽이 파티 게임에 맞았습니다.

**4. 지연 보정.** "누가 먼저 눌렀나"를 가리는 게임이 없어졌습니다. 점수는 각자 초파리와 견줍니다.

**5. 화면 전달.** 화면은 차례대로 한 장씩 보내면 되어 파이프로 충분했습니다(400장 가운데 399~400장 도착). 매 틱 최신 값만 필요한 쪽은 뇌였습니다. 그래서 공유 메모리와 seqlock은 뇌 프로세스와 주고받는 자극, 반응에 씁니다.

**6. 게임패드.** 3D 보스전에 필요한 것은 버튼이 아니라 시선이었습니다. 장치 파일을 직접 읽는다는 점은 같습니다.

- 마우스 장치 → `/dev/input/eventN`에서 직접 읽음
- 에어팟의 머리 움직임 → 블루투스 소켓으로 읽어 보스전의 시선으로 쓰고, 미니게임에서는 키로 바꿈

**7. 한글 채팅.** 뇌와 보스전에 시간을 썼습니다. 한글은 이름과 화면의 글자(픽셀로 그리는 글꼴)에만 씁니다.

**8. 랭킹 쓰기.** 붙여 쓰기는 도중에 꺼져도 앞의 기록이 그대로 남고, 실패하면 원래 길이로 되돌리면 됩니다. 파일이 커져 줄일 때만 임시 파일과 `rename`을 씁니다.

**9. 점수 저장.** 시그널 스레드(`sigwaitinfo`)는 자식의 종료, 틱의 박자, 끝내기를 받습니다. 순위는 끝난 판의 점수로 매기므로 저장할 것은 판이 끝날 때 생깁니다. 그래서 점수는 판이 끝날 때 저장합니다.

**10. 서버 하나만 뜨게.** 서버를 포트마다 하나씩 띄울 수 있게 했습니다. `flock`은 랭킹 파일과 데몬의 pid 파일에 씁니다.

**11. 게임 추가.** 판에 나올 게임은 `--order`로 정합니다. 시연에서 순서를 정하거나 덜 된 게임을 뺄 수 있어야 했습니다.

<p align="right"><a href="#top">↑ 맨 위로</a></p>

## E. 게임

<p align="center"><img src="docs/img/banner_e.png" width="900" alt="E장 게임, E-1부터 E-10까지: 한 판의 흐름, 화면 모음, 점수 규칙, 보스전 1페이즈 추격"></p>

<p align="center"><a href="#e-1-한-판의-흐름">E-1 한 판의 흐름</a> · <a href="#e-2-미니게임-화면-구성">E-2 미니게임 화면 구성</a> · <a href="#e-3-화면-모음">E-3 화면 모음</a> · <a href="#e-4-콤보-피버-보너스">E-4 콤보, 피버, 보너스</a> · <a href="#e-5-마지막-10초와-연장전">E-5 마지막 10초와 연장전</a> · <a href="#e-6-숨은-보너스">E-6 숨은 보너스</a> · <a href="#e-7-부활">E-7 부활</a> · <a href="#e-8-남은-시간-빨리-감기">E-8 남은 시간 빨리 감기</a> · <a href="#e-9-보스전-1페이즈-추격-규칙">E-9 보스전 1페이즈 추격 규칙</a> · <a href="#e-10-그-밖의-도구">E-10 그 밖의 도구</a></p>

### E-1. 한 판의 흐름

여럿이 접속해 초파리 뇌가 움직이는 초파리와 미니게임 4라운드를 겨루고, 살아남은 사람들이 3D 화면에서 큰 초파리와 싸우는 파티 게임입니다.<br>한 판의 연출 그림: 위 요약의 [11. 화면](#11-화면-모음)

<p align="center"><img src="docs/img/fig_flow.png" width="900" alt="한 판의 흐름: 로비 → 미니게임 4라운드 → 보스전(기회가 남은 사람만 참가) → 랭킹, 보스전 안의 차례: 1페이즈 추격 30초 → 결전 장소 뽑기 → WARNING → 2페이즈 3D 싸움 3분 → 결과"></p>

- 무엇: 터미널에서 여럿이 접속해 하는 파티 게임
- 미니게임의 상대: 초파리 뇌 시뮬레이터가 움직이는 초파리
- 마지막 대결: 살아남은 사람들 → 뒤에서 쫓아오는 큰 초파리를 피해 달린 뒤 3D 화면에서 그 초파리와 싸움
- 진행자: 고양이 "시프봇"이 말풍선으로 안내
- 소리: 장면마다 배경 음악, 효과음, 영어 남자 아나운서 목소리 ("Three! Two! One! Go!!", 5번째 PERFECT마다 "Perfect!", 격파의 "K.O.!", 판정의 두구두구 뒤 팡파르)

**한 판은 다섯 단계**

1. **로비**
2. **미니게임 4라운드**: 여섯 개 가운데 네 개가 판마다 순서를 바꿔 나옴 (`--order`로 순서 지정 가능)
3. **보스전**: 마지막 라운드가 끝났을 때 기회가 남은 사람만 참가<br>1페이즈 초파리 추격(30초) → 결전 장소 뽑기 → WARNING → 2페이즈 3D 싸움(3분) → 결과 ([E-9](#e-9-보스전-1페이즈-추격-규칙))
4. **숨은 보너스 공개**: 상 셋(아까워상, 콤보왕, 막판 역전, 각 +20)을 하나씩 공개 → 누적 점수에 더함
5. **랭킹**

**미니게임의 주요 규칙**

| 규칙 | 조건 | 결과 |
|---|---|---|
| 마지막 10초 | 마지막 10초 동안 늘어난 점수 | 1.2배 (참가자와 초파리에 똑같이) |
| 기회 감소 | 초파리보다 점수가 낮음 | 기회 1개 감소 |
| 연장전 | ① 초파리와 점수가 같음<br>② 연장전 도중 | ① 판정 전에 비긴 사람만 같은 미니게임을 10초 다시<br>② 먼저 1점 앞서는 쪽이 승 |
| 부활전 | ① 기회를 다 잃음<br>② 그 라운드에서 초파리를 이김 | ① 남은 라운드를 계속 뜀<br>② 기회 1개로 복귀 |
| 골든 타임 | 라운드마다 한 번, 라운드 도중 무작위 순간의 3초 | 그 3초 동안 얻은 점수 두 배 (참가자와 초파리에 똑같이) |
| 꼴찌 역전 찬스 | 마지막 라운드에서 누적 꼴찌가 1등보다 20점 이상 뒤처짐 | 그 라운드에서 초파리를 이기면 누적 점수 +30 |

콤보와 피버, 보너스 점수, 마지막 10초, 연장전, 숨은 보너스, 탈락 뒤의 부활, 남은 시간 빨리 감기, 보스전 1페이즈 추격의 자세한 규칙: [E-4](#e-4-콤보-피버-보너스) ~ [E-9](#e-9-보스전-1페이즈-추격-규칙)

### E-2. 미니게임 화면 구성

맨 위 움직이는 그림의 화면에서 자리마다 보이는 것입니다.

<p align="center"><img src="docs/img/game_food.png" width="720" alt="미니게임 진행 화면(음식 골라 먹기): 왼쪽 파란 틀이 내 칸, 가운데 붉은 틀이 초파리 칸, 내가 3층으로 초파리를 앞질러 역전!, 초파리 칸 위에 마지막 10초!, 오른쪽에 다른 참가자의 화면과 점수, 초파리 뇌 칸"></p>

- 왼쪽 파란 틀: 내 칸
- 가운데 붉은 틀: 초파리 칸
- 오른쪽: 시프봇 말풍선, 다른 참가자의 화면과 점수, 초파리 뇌 칸
- 오른쪽 위 칸: 다른 사람의 칸, 키보드 치는 초파리, 진행자가 3초마다 차례로 바뀜 (<kbd>Tab</kbd>으로 바로 넘김)
- 뇌 칸: 실제 뉴런의 3차원 위치로 찍은 점의 입체 뇌가 2.5초에 한 바퀴 돎<br>발화한 뉴런은 주황에서 노랑, 자극받은 감각 뉴런은 파랑, 명령 뉴런은 흰 고리
- 뇌 칸과 초파리 칸을 잇는 선: 감각 신호(초파리 → 뇌)와 명령 신호(뇌 → 초파리)
- 뇌 칸 아래: 뉴런 138,639개와 "초당 발화 N회"(진짜 뇌일 때 이번 틱의 발화 수를 초당으로), 명령 뉴런별 발화 줄이 오른쪽에서 왼쪽으로 흐름
- 초파리가 행동한 순간: "DNp01 발화 → 도약!" 같은 원인 한 줄
- 헛것 다가옴: 파리채 피하기와 음식 골라 먹기에서 무작위한 때에 초파리 뇌에 한쪽에서 다가오는 자극이 들어가고, 초파리 칸에 그쪽에서 밀려오는 바람 줄 셋이 6틱 보임 (뇌가 반응하면 초파리가 0.3초 움찔함, 점수에는 영향 없음)
- 맨 위: 조작 키, 남은 시간 (혼자일 때는 끝에 "ESC 일시 정지")
- 맨 아래: 내 하트와 점수, 초파리의 점수

### E-3. 화면 모음

보스전, 입장 화면, 로비, 랭킹의 실제 화면입니다.<br>미니게임 여섯 가지의 화면: 위 요약의 [11. 화면](#11-화면-모음)

<p align="center"><img src="docs/img/demo_boss.gif" width="720" alt="보스전: 보스전 진출, 1페이즈 추격(앞을 보는 주자, 바닥 화살표, 머리 위 키와 3·2·1, 뒤에서 쫓아오는 거대 초파리), 안 물렸어요, 결전 장소 뽑기(일청담 광장), WARNING, 일청담 3D 싸움(팀원과 함께 파리채, 돌진 예고), 격파!, 최종 1등 발표, 랭킹"></p>

<p align="center"><sub>보스전부터 판의 끝까지입니다.<br>보스전 진출 → 1페이즈 추격 → 안 물렸어요 → 결전 장소 뽑기(일청담 광장) → WARNING → 3D 싸움(팀원과 함께, 돌진 예고) → 격파! → 최종 1등 발표 → 랭킹 순서입니다.</sub></p>

<table>
<tr>
<td width="50%" align="center"><img src="docs/img/boss_fly.png" alt="돌진 예고(일청담 광장, 뒤로 본관과 태극기 둘): 초파리 머리 위의 !와 바닥에 달려갈 길, 진짜 뇌라고 적힌 입체 뇌 칸, 돌진이 온다! R 막기 SPACE 점프"><br><sub><b>보스전: 돌진 예고</b></sub></td>
<td width="50%" align="center"><img src="docs/img/boss_team.png" alt="일청담 3D 싸움: 팀원 둘과 함께 파리채를 오른쪽에서 왼쪽으로 휘두르고, 초파리는 돌진 준비(!)"><br><sub><b>보스전: 팀원과 함께 싸우는 3D 화면</b></sub></td>
</tr>
<tr>
<td width="50%" align="center"><img src="docs/img/screen_title.png" alt="입장 화면"><br><sub><b>입장 화면</b></sub></td>
<td width="50%" align="center"><img src="docs/img/screen_lobby.png" alt="로비: 세 사람 모두 준비, R 시작, B 미니게임 건너뛰고 보스전으로, M 소리, 역대 순위"><br><sub><b>로비</b></sub></td>
</tr>
<tr>
<td colspan="2" align="center"><img src="docs/img/screen_rank.png" width="430" alt="랭킹: 이번 판 1ST, 2ND, 3RD와 역대 TOP 10"><br><sub><b>랭킹</b></sub></td>
</tr>
</table>

- 그림과 움직이는 그림 두 개: 실제 서버, 진짜 뇌 프로세스, 클라이언트를 띄워 만듦<br>클라이언트가 터미널에 보낸 Sixel 그림을 그대로 받음
- 녹화 중의 조작: 실제 서버와 진짜 초파리 뇌 프로세스로 한 판을 돌려 녹화<br>사람 자리(민수): 미리 정해 둔 키와 정해진 간격의 무작위 키 (<kbd>A</kbd> <kbd>D</kbd> <kbd>W</kbd> <kbd>SPACE</kbd>)<br>나머지 두 자리(지우, 하나): 게임에 들어 있는 봇 클라이언트<br>보스전: 격파까지 한 GIF에 담으려고 녹화용 서버에서만 초파리 체력을 낮춤 (저장소의 설정은 그대로)
- 입장 화면, 로비, 랭킹의 배경: 화면을 글자 칸 400 x 134로 나눔 → 칸마다 밝기에 맞는 글자를 찍은 그림 (계속 움직임)
- 장면: 입장 화면: 안개 낀 숲의 햇살<br>로비: 눈 오는 밤의 방<br>랭킹: 언 호수 위의 오로라
- 장면 위: 시프봇과 초파리가 서고 돎
- 이름과 점수: 이름은 녹화용으로 넣은 것, 점수는 녹화한 판의 실제 결과
- 이 배경: 픽셀 그림(Sixel)을 받는 터미널에서만 나옴

### E-4. 콤보, 피버, 보너스

점수가 연달아 오르면 콤보, 콤보가 5 이상이면 피버입니다.<br>미니게임 라운드를 이긴 방식에 따라 누적 점수에 보너스가 붙습니다.

| 규칙 | 조건 | 결과 |
|---|---|---|
| 콤보 | 점수가 연달아 오름 | 콤보가 쌓임 |
| 콤보가 이어지는 조건 | 2.5초 안에 다음 득점 | 숫자는 0.5초에 한 번까지 오름 |
| 콤보가 끊김 | 실점 | 콤보가 끊김 |
| 피버 | 콤보가 5 이상 | 피버 |
| 보너스 | ① 미니게임 라운드의 판정<br>② 그 라운드의 승패 | ① 누적 점수에만 보너스가 붙음<br>② 보너스와 상관없이 라운드 점수만으로 정함 |

**받는 보너스**

| 보너스 | 점수 | 받는 때 |
|---|---|---|
| 역전승 | +10 | 초파리에게 5점 이상 뒤처졌다가 이김 |
| 퍼펙트 | +10 | 점수가 한 번도 내려가지 않고 탈락하지 않고 이김 |
| 피버 | 최고 콤보만큼 15까지 | 최고 콤보가 5 이상 |
| 연승 | 2연승 +5, 3연승 +10, 4연승부터 +15 | 미니게임 라운드를 연달아 이김 |
| 역전 찬스 | +30 | 꼴찌 역전 찬스를 받은 사람이 그 라운드에서 초파리를 이김 (아래) |

**꼴찌 역전 찬스**

- 받는 사람: 마지막 미니게임 라운드에서 둘 이상이 뛸 때, 누적 점수 꼴찌가 1등보다 20점 이상 뒤처져 있으면 그 꼴찌
- 없는 때: 꼴찌가 같은 점수로 둘 이상, 혼자 뛰는 라운드, 보스전 추격
- 보너스: 그 라운드에서 초파리를 이기면 누적(랭킹) 점수 +30, 그 라운드의 점수와 승패는 그대로
- 화면: 규칙 카드의 이름 밑과 카운트다운에 "역전 찬스!", 이기면 판정 화면 오른쪽 위에 "역전 찬스 +30"
- 규칙: `core/chance.h`의 `chance_pick` 한 곳 (서버와 클라이언트가 같이 씀), 보너스 표시는 `core/combo.h`의 `BONUS_F_CHANCE`

**연출**

| 언제 | 화면에 뜨는 것 | 길이 |
|---|---|---|
| 콤보가 쌓이는 동안 | 아래 띠의 점수 옆에 콤보 숫자("X5") | 콤보가 이어지는 동안 |
| 득점 | 내 칸의 테두리가 번쩍이며 가장자리를 따라 불꽃 | 0.5초에 한 번까지 |
| 피버 | 테두리에 무지개가 돎 | 피버 동안 |
| 콤보 단계의 하늘 (픽셀 그림) | 5(피버) → 하늘이 분홍과 주황으로 달아오름, 그 라운드의 첫 피버에 "FEVER!"가 위 띠를 가로지름<br>10 → 속도선: 짙은 파랑 하늘에 흰 속도선과 작은 구름이 오른쪽에서 왼쪽으로, 알림 자리에 "10콤보!"<br>20 → 밤하늘과 별똥별: 달, 잔별, 반짝이는 큰 별, 오른쪽 위에서 왼쪽 아래로 지나가는 별똥별, 위 띠를 가로지르는 "20콤보!"<br>30 → 네온 전광판: 짙은 보라 하늘, 화면 가장자리(분홍)와 두 칸 둘레(하늘색)의 전구가 0.2초마다 한 칸씩 돎, 위 띠를 가로지르는 "30콤보!"<br>어두운 하늘(20, 30) → 두 칸과 뇌 칸의 틀 바깥에 밝은 테 | 단계가 오름 → 아래에서 위로 세 걸음(0.3초)에 바뀜<br>콤보가 끊김 → 바로 보통 하늘<br>큰 글자는 1.4초 |
| 라운드가 끝남 | 화면이 멈추고 "TIME UP!"(또는 "FINISH!") → 판정 화면으로 넘어감 | 판정 화면은 3초 |
| 판정 화면 (픽셀 그림) | 점수를 세어 올리며 받은 보너스를 한 줄씩 더함<br>뜸을 들인 뒤 승패와, 왜 이겼는지 또는 졌는지를 숫자 한 줄로<br>단상 위 순위: 같은 점수는 같은 순위, 아무도 초파리를 넘지 못한 라운드는 순위 없이 X만 | 판정 화면의 3초 안 |
| 사진 판정 | 초파리와 3점 이하(동점 포함)로 붙은 라운드에서만<br>붙은 사람의 단상과 초파리 선이 같은 높이로 함께 오르다 세기의 마지막 10틱에 갈라짐<br>공개 앞 8틱 동안 점수가 멈추고 단상 꼭대기와 초파리 선을 돋보기로 두 배 확대, 두구두구의 마지막 한 번이 공개 순간에 울림 | 판정 3초와 공개 때는 그대로 |
| 이긴 판정 (픽셀 그림) | 뜸: 바탕 조명이 두 단계 낮아짐 (이기든 지든 같음)<br>공개: 흰 화면 한 장 뒤 금빛 바탕, 무지개 고리, 위에서 내려오는 빛 기둥, 한 글자씩 박히는 "이겼어요!", 쏟아지는 별과 메달<br>진 라운드, 비긴 라운드, 관전 → 조용히 | 뜸 1.5~1.9초, 1.9초에 흰 화면, 2.9초에 멈춤 |
| 판정 화면 (글자 칸) | 점수를 세어 올린 뒤 승패를 크게, 받은 보너스를 한 줄씩 | 판정 화면의 3초 안 |
| 랭킹 화면 | 꼴찌부터 한 줄씩 들어와 1등을 금색으로<br>이번 판의 기록이 역대 TOP 10에 들면 그 줄이 표 맨 아래에서 4틱마다 한 줄씩 앞지르며 제자리까지 오름, 앞지를 때마다 순위 숫자가 바뀌고 톡 소리가 한 음씩 높아짐 | — |

- 규칙: `core/combo.h` (서버와 화면이 같이 씀)

### E-5. 마지막 10초와 연장전

미니게임의 마지막 10초 동안 늘어난 점수는 1.2배가 됩니다.<br>라운드 도중에는 한 번 3초짜리 골든 타임이 옵니다.<br>초파리와 점수가 같으면 비긴 사람만 10초 연장전을 하고, 먼저 1점 앞서는 쪽이 이깁니다.

**마지막 10초**

| 규칙 | 조건 | 효과 |
|---|---|---|
| 마지막 10초 1.2배 | ① 남은 시간이 정확히 10초일 때의 점수보다 끝 점수가 높음<br>② 예: 10초 전 50점, 끝 63점 | ① 늘어난 점수에 0.2배를 더 줌<br>② 63 + 2.6 = 65.6, 반올림해 66점 |
| 막판 실점 | 마지막 10초 동안 점수를 잃음 | 더하지도 빼지도 않음 |
| 똑같이 적용 | 참가자와 초파리 | 똑같이 붙음 → 누가 앞서는지와 같은지는 배율 때문에 바뀌지 않음 |
| 1.2배 제외 | ① 점수가 라운드가 끝날 때 정해지는 게임 (보트 탈출, 보스전 1페이즈 추격)<br>② 먼저 도착하는 쪽이 이기는 거미줄 탈출 | 붙지 않음 |
| 마지막 10초 화면 | 남은 10초에 들어섬 | "마지막 10초!", 그 뒤로 시간 판에 "x1.2" |

**골든 타임**

미니게임 라운드마다 한 번, 라운드 도중의 무작위 순간에 3초 동안 얻은 점수가 두 배가 됩니다.<br>언제 올지 모르므로 라운드 내내 긴장을 늦출 수 없습니다.

- 때: 서버가 그 라운드의 씨앗에서 뽑아 스테이지에 `--gold=`로 넘김<br>라운드의 20% 뒤에 시작해 마지막 10초 앞에 끝남 (20초 라운드면 4~7초 사이에 시작, 1.2배 구간과 겹치지 않음)
- 점수: 그 3초 동안 늘어난 점수를 한 번 더 더함, 참가자와 초파리에 똑같이 (줄었으면 더하지도 빼지도 않음)
- 적용: 스테이지 실행기(`core/stage_host.c`)가 마지막 10초 배율 뒤에 더함 → 진행 화면, 콤보, 판정, 누적 점수가 같은 값
- 없는 라운드: 연장전, 보스전 추격, 끝에 점수를 매기는 게임(보트 탈출, 거미줄 탈출)
- 화면: 1초 전 금빛 "?" 예고 → "골든 타임!"이 위 띠를 가로지르고 두 칸의 테두리가 금빛, 시간 판에 "x2"<br>화면 메시지 머리(`frame_head_t`의 `pad`)의 두 비트로 알림 (통신 규격 버전 12를 바꾸지 않음)
- 규칙: `core/late.h`의 `gold_pick`, `gold_apply`

**연장전**

| 규칙 | 조건 | 효과 |
|---|---|---|
| 연장전 | ① 미니게임 라운드가 끝났을 때 초파리와 점수가 같음<br>② 연장전의 시작<br>③ 비기지 않은 사람 | ① 판정 전에 같은 미니게임을 처음부터 10초 다시<br>② 규칙 설명 없이 3, 2, 1부터, 제목 "연장전", 할 일 "먼저 1점!"<br>③ 그동안 관전 |
| 연장전 승패 | ① 연장전에서 얻은 점수를 틱마다 견주어 한쪽이 1점이라도 앞섬<br>② 모두 정해짐 | ① 그 순간 그 사람의 승패가 정해짐<br>② 바로 판정 |
| 연장전 시간 끝 | ① 10초 동안 정해지지 않음<br>② 그래도 같음 | ① 연장전의 끝 점수로 정함<br>② 사람이 이김 |
| 연장전 점수 | ① 이김<br>② 짐 | ① 그 1점을 라운드 점수에 더함 (51 대 50)<br>② 50 대 50으로 지고 판정 화면에 "연장전 패" |
| 연장전 제외 | 보스전 1페이즈 추격, 접속이 끊긴 사람 | 연장전 없음 |
| 연장전 화면 | 연장전 진행 동안 | 바탕이 한 단계 어두워지고 심장 소리가 0.8초마다 울림, 위쪽에 "나 3 : 3 초파리"처럼 두 점수를 크게 |

- 규칙: `core/late.h`

### E-6. 숨은 보너스

판이 끝나면 랭킹을 보여 주기 전에 상 셋을 하나씩 공개하고, 받은 사람의 누적 점수에 더합니다.

| 상 | 점수 | 받는 사람 |
|---|---|---|
| 아까워상 | +20 | 미니게임에서 초파리에게 10점 차 이하로 진 라운드(연장전에서 진 라운드 포함)가 가장 많은 사람. 1라운드 이상 |
| 콤보왕 | +20 | 미니게임 한 라운드의 최고 콤보가 가장 높은 사람. 3 이상 |
| 막판 역전 | +20 | 마지막 미니게임 판정에서 누적 점수로 앞지른 사람이 가장 많은 사람. 1명 이상 |

**정하는 법: 서버가 판 내내 센 기록**

- 공동 수상: 같은 기록 → 모두 받음
- 공개 생략: 받을 사람이 없는 상 → 공개하지 않음
- 받을 자격: 판이 끝날 때 앉아 있고 접속해 있는 참가자 → 이 사람만 받음
- 보스전 기록: 보스전에서 낸 기록 → 세지 않음
- 랭킹 반영: 상을 받음 → 랭킹 파일과 역대 순위에 상을 더한 점수가 들어감

**공개하는 법**

- 조명: 후보 이름들 위를 한 칸씩 오가며 느려짐(4 → 6 → 9틱), 받는 사람 옆에서 한 번 멈칫한 뒤 받는 사람에 닿음
- 소리: 조명이 자리에 닿을 때마다 톡 소리가 한 음씩 높아짐
- 같은 장면: 상은 서버가 이미 정했고 조명의 길은 받는 사람으로만 정해짐 → 모든 참가자가 같은 장면을 봄 (`ui/award_show.c`의 `award_show_path`)
- 길이: 상 하나 2.2초, 상 셋이면 머리 0.6초와 합쳐 7.2초

- 규칙: `core/awards.h` (서버와 화면이 같이 씀)

### E-7. 부활

거미줄 탈출, 파리채 피하기, 음식 골라 먹기에서 탈락하면 <kbd>R</kbd>로 그 자리에서 되살아납니다.<br>대신 점수가 깎입니다.

- 부활: 스테이지 안의 생명이 다해 탈락 → <kbd>R</kbd> → 그 자리에서 생명 1개로 되살아남
- 벌점: 부활함 → 점수가 깎임, 횟수 제한 없음
- 벌점의 크기: 스테이지마다 `config.ini`의 `revive_penalty`로 정함 → 기본 5점
- 초파리: 초파리가 탈락 → 되살아나지 않음

### E-8. 남은 시간 빨리 감기

접속해 있는 사람 참가자가 모두 더 뛰지 않게 되면 서버가 남은 틱을 저절로 **5배 빠르게** 보냅니다 (50ms 대신 10ms 간격).

**언제 시작하나**

- 모두 더 할 일이 없음 (완주, 잡힘, 물림): 바로 시작
- <kbd>R</kbd>로 되살아날 수 있는 탈락자 가운데 <kbd>스페이스</kbd>를 누르지 않은 사람이 있음: 3초를 기다림
- 그 3초 동안 <kbd>R</kbd>을 누름: 되살아나 다시 뛰고 빨리 감지 않음 (<kbd>스페이스</kbd>는 되살아나지 않고 넘기겠다는 뜻)
- 그런 사람이 모두 <kbd>스페이스</kbd>를 누름: 바로 시작
- 아무도 되살아나지 않고 3초가 지남: 저절로 시작

**점수와 범위**

- 더 뛰지 않게 되는 것: 탈락, 거미줄 탈출의 완주, 보트 탈출에서 잡힘, 초파리 추격에서 물림
- 틱 수: 그대로 → 초파리도 끝까지 가고, 점수는 기다렸을 때와 같음
- `--bot`으로 띄운 봇과 끊긴 사람: 세지 않음
- 한 명이라도 뛰고 있음: 아무 일도 없음
- 한 번 빨리 감기 시작: 그 라운드가 끝날 때까지 가고, 그동안의 입력은 버림

**화면에 뜨는 말**

- 탈락했을 때: 내 칸 아래쪽에 "R 부활"과 "SPACE 넘기기"
- 그 밖에 뛰지 않을 때 (더 할 일이 없거나 넘기기를 누른 뒤): "다른 사람 대기"
- 3초를 기다리는 동안: 앞의 것에 남은 초가 붙음 ("SPACE 넘기기 3")<br>뒤의 것은 "곧 넘어감 3"으로 바뀜
- 빨리 감는 동안: "빨리 감기"

- `make run STAGE=이름`에서도 같음

### E-9. 보스전 1페이즈 추격 규칙

보스전은 1페이즈 초파리 추격(30초) 뒤에 2페이즈 3D 싸움(3분)을 합니다.<br>추격에서는 화면 쪽으로 달려오는 내 캐릭터를 큰 초파리가 뒤에서 쫓아오고, 물린 사람은 탈락하지 않고 체력이 하나 깎인 채로 3D 싸움에 들어갑니다.

<p align="center"><img src="docs/img/game_run.png" width="720" alt="보스전 1페이즈(초파리 추격): 앞을 보고 달려오는 주자, 머리 위의 2와 D 신호, 바닥 화살표와 오른쪽으로!, 콤보 X39, 뒤에서 쫓아오는 거대 초파리"></p>

1. 갈림길 "보스전 진출!" → 1페이즈의 규칙 카드와 카운트다운
2. 30초 동안 세 차선을 달리며 장애물을 넘음: <kbd>A</kbd> <kbd>D</kbd> 차선, <kbd>W</kbd>나 <kbd>스페이스</kbd> 점프, <kbd>S</kbd> 슬라이드
3. 판정 → "안 물렸어요!" 또는 "물렸어요...", 물린 사람은 3D 싸움 체력 3 → 2 (모두 물려도 3D 싸움은 함)
4. 결전 장소 뽑기 ("결전 장소는?" 돌림판, 경북대 맵 셋 가운데 하나) → WARNING 등장 컷과 키 안내
5. 2페이즈 3D 싸움 → 초파리 체력을 0으로 만들면 승 (참가자 1, 2, 3명일 때 20, 60, 90), 모두 쓰러지거나 3분이 지나면 패
6. 막타 → 초파리의 체력을 0으로 만든 마지막 일격의 주인이 보스전 점수 +30 (`boss/boss.h`의 `BOSS_LAST_BONUS`), 지면 아무도 받지 않음<br>체력 10% 이하 → 체력 막대가 금빛으로 숨 쉬고 "막타 찬스!", 격파 결과에 "막타 +30 · 이름"

**추격을 돕는 것**

- 바닥 칸의 화살표: 다가오는 장애물을 그 차선의 바닥에 미리 칠함: 노랑 위 점프, 주황 아래 슬라이드, 빨강 옆 열린 차선 쪽으로, 초록 위 끈끈이 뛰어넘기
- 머리 위 알림: 내 차선을 막는 장애물 → 머리 위에 같은 색 동그라미의 화살표와 누를 키, 옆에 0.5초마다 바뀌는 큰 숫자 3 → 2 → 1 → "지금!"<br>내 알림에만 같은 음의 삑 셋과 "지금!"의 높은 삑 하나
- 누른 키 기억: 차선을 옮기는 중, 떠 있는 중, 미끄러지는 중에 누른 키 → 세 개까지 0.4초 기억했다가 할 수 있게 되는 첫 틱에 차례대로<br>"1"이 뜬 뒤 누른 점프와 슬라이드 → 누른 틱에 바로 시작해 알맞은 때에 누른 것과 똑같이 넘음
- 멀어지기: 장애물을 깨끗이 넘길 때마다 초파리와 0.5 멀어짐, 세 번 연달아 넘기면 1.0 더 멀어지며 "멀어졌다!" (초파리와 12보다 멀면 더 벌리지 않음)
- 가까움: 초파리가 가까울수록 바깥 바탕이 붉고 짙어짐, 3 안으로 오면 화면이 떨리고 같은 차선이면 "옆으로 피해!"
- 물리는 장면: 초파리가 덮쳐 사람이 엎어지고 무는 장면 → 1.2초 뒤 물린 사람의 칸은 살아 있는 사람을 따라감
- 배경: 경북대 셋(정문에서 일청담까지의 낮의 캠퍼스 길, IT대학 건물 안 복도, 해 질 녘에서 밤의 캠퍼스) 가운데 하나를 판마다 뽑음

- 수치: 추격은 `stages/run/config.ini` (`pass_gain`, `streak_n`, `streak_gain`, `gap_cap`, `front_warn`), 길이는 `boss/config.ini`의 `chase_ticks` (600틱 = 30초, 0이면 추격 없이 바로 3D 싸움)
- 서버가 추격을 띄우는 방법: [A-7](#a-7-보스전-1페이즈-추격과-2페이즈-3d-싸움)

### E-10. 그 밖의 도구

시스템 프로그래밍과는 상관이 적은 부분입니다.<br>크기, 시간, 틱 같은 세부 수치는 "자세한 곳"에 있습니다.

| 도구 | 하는 일 | 자세한 곳 |
|---|---|---|
| 규칙 카드와 카운트다운 (픽셀 그림) | 미니게임 앞 → 진행 화면과 같은 하늘 무대에 띄움<br>처음 1.2초 → "다음 게임은?"과 함께 여섯 미니게임의 미리보기가 돌림판처럼 돌다 느려져 이번 라운드의 게임에 멈춤 (모든 참가자가 같은 때 같은 그림, 보스전 추격 카드에는 없음)<br>멈추면 게임 이름이 내려오고 시프봇이 규칙을 말하기 시작<br>띄우는 것: 그 게임의 미리보기(실제 장면 2~4장과 누를 키)와 시프봇의 규칙 설명<br>모두 <kbd>SPACE</kbd>를 눌러도 카드는 1.5초까지 (`include/card_time.h`의 `CARD_HOLD_MS`)<br>카운트다운 → 카드에서 진행 화면으로 이어짐 | [규칙 카드와 보스전 등장 컷](docs/guide.md#규칙-카드와-보스전-등장-컷) |
| 보스전 등장 컷 (픽셀 그림) | 보스전 앞 2초 → 글자로 그린 거대 초파리<br>실제 뉴런 자리로 그린 뇌가 시엽부터 켜지는 장면 | [규칙 카드와 보스전 등장 컷](docs/guide.md#규칙-카드와-보스전-등장-컷) |
| 라운드의 끝과 판정 화면 (픽셀 그림) | 라운드가 끝남 → 화면을 멈추고 "TIME UP!"(또는 "FINISH!")<br>원 넘김 뒤 점수 세기, 승자 공개, 이유 한 줄<br>초파리와 3점 이하로 붙은 라운드 → 사진 판정(함께 오르다 갈라지는 단상과 초파리 선, 공개 앞 돋보기, [E-4](#e-4-콤보-피버-보너스))<br>서버의 판정 단계 3초는 그대로 | [미니게임 진행 화면과 판정 화면](docs/guide.md#미니게임-진행-화면과-판정-화면) |
| 진행 화면 연출 (픽셀 그림) | 득점, 콤보 마디, 역전, 마지막 10초 → 점수 옆 "+N"과 위 띠의 큰 글자<br>칸 안 → 맞은 대상의 흰 실루엣·멈춤·판정 도장·알갱이<br>도장은 스테이지가 칸에 쓴 글을 피해 찍히고 의성어는 다른 줄에 뜸<br>골든 타임 → 1초 전 금빛 "?", "골든 타임!"과 금빛 테두리와 "x2" · 연장전 → 어두운 바탕과 두근 소리, 두 점수를 크게 ([E-5](#e-5-마지막-10초와-연장전)) | [미니게임 진행 화면과 판정 화면](docs/guide.md#미니게임-진행-화면과-판정-화면) |
| 보스전 연출 (픽셀 그림) | 돌진 전 → 초파리 머리 위 "!"와 바닥에 달려갈 길의 띠<br>발이 띠 안에 있음 → 맞음<br>날갯짓 앞 → 바닥의 고리<br>판을 끝내는 일격과 전멸 → 짧은 정지<br>보스전에 들어갈 때 → 가운데로 줄어드는 넘김<br>맞힘 → 머리 위로 깎인 체력("-10"), 누가 때렸든 2초 안에 이어지면 "연타 x2, x3…"와 한 음씩 높아지는 맞힘 소리<br>망설임 게이지 → 초파리 머리 위 막대가 뇌의 달아남 반응과 뛰는 기준선을 그대로 보임, 기준에 가까우면 떨리고 땀방울, 넘으면 "도망!"<br>체력 40% 밑 → 잠깐 굳은 뒤 겹눈이 짙은 빨강, "초파리가 화났다!"<br>돌진을 <kbd>R</kbd>로 막음 → 초파리가 잠깐 굳고 머리 둘레를 별이 돌며 모두의 화면에 "지금 때려!"<br>체력 10% 이하 → 체력 막대가 금빛으로 숨 쉬고 "막타 찬스!" | [보스전 조작](docs/guide.md#보스전-조작) |
| 숨은 보너스 공개 | 랭킹 앞 → 상마다 이름과 기준, 뜸을 들인 뒤 받은 사람과 "+20"<br>글자 칸 화면에서도 같은 그림<br>상 하나(2.2초) 안에서 조명이 후보 이름들 위를 오가며 느려지다 받는 사람 옆에서 멈칫한 뒤 받는 사람에 닿고 "+20"이 터짐, 닿을 때마다 톡이 한 음씩 높아짐 | [점수 규칙](docs/guide.md#점수-규칙) |
| 가장 큰 순간 (픽셀 그림) | 이긴 판정 → 금빛 바탕과 "이겼어요!" ([E-4](#e-4-콤보-피버-보너스))<br>1등 발표 → 숨은 보너스 공개 뒤 2.6초(뜸 0.5초), 조명 둘이 1등 자리로 모이고 1등이 단상에 내려앉음, 왕관, 큰 이름, 트로피<br>1등 발표 뒤 → 랭킹 표가 3초 넘게 남음 (서버의 랭킹 단계 길이는 그대로)<br>보스 격파 → 결정타 정지 0.4초 뒤 흰 화면 한 장, 큰 "격파!"와 금빛 쏟아짐, 0.9초 뒤 결과 띠<br>코드 `ui/fx_big.c`, 검사 `tests/test_fx_big.c` | [미니게임 진행 화면과 판정 화면](docs/guide.md#미니게임-진행-화면과-판정-화면)의 "가장 큰 순간" |
| 뇌 그림 자료 | 저장소에 넣은 작은 자료(`ui/assets/brain_front.bin`, 입체 뇌는 `ui/assets/brain_points.bin`) → 모든 클라이언트가 실제 뇌 모양을 그림<br>통신 규격은 바꾸지 않음<br>없거나 틀림 → 식으로 그린 뇌로 대신<br>파일 형식 → `ui/brain_art.c`의 주석 | [규칙 카드와 보스전 등장 컷](docs/guide.md#규칙-카드와-보스전-등장-컷) |
| 결전 장소 뽑기 | 3D 싸움의 등장 컷 앞 2.5초 → "결전 장소는?" 돌림판, 세 맵 카드가 돌다 서버가 정한 맵에 멈춤<br>맵: IT대학 강의실, 일청담 광장, 밤의 실습실 (교표와 KNU 글자) | [보스전 조작](docs/guide.md#보스전-조작) |
| 효과음 | 녹음 파일 없이 코드로 합성, 게임마다 다른 음색, 내 조작에 바로 나는 소리, 같은 소리도 매번 조금씩 다르게<br>1등 발표의 두구두구 → "두"와 "구" 두 음색을 번갈아 치는 스네어 롤이 0.11초에서 0.033초 간격으로 매끄럽게 빨라지며 커지고 높아짐, 쾅 바로 앞에 짧은 숨, 그동안 배경 음악을 낮춤<br>보트 탈출 → 코드로 합성한 강물 소리를 배경 음악 밑에 깖 (일시 정지 동안 잦아듦)<br>판정 도장은 이어질수록 음계가 오름 | [소리](docs/guide.md#소리) |
| 배경 음악 | 화면마다 그 화면의 곡: 코드로 지은 합성 곡과 받은 곡 다섯(로비, 음식 골라 먹기, 거미줄 탈출, 추격, 3D 싸움, [G-4](#g-4-출처와-라이선스))<br>고조(피버, 마지막 10초, 보스 체력)에 겹이나 음량을 더함 | [배경 음악](docs/guide.md#배경-음악) |
| 안내 음성 | 영어 남자 아나운서의 외침 20가지: 카운트다운 "Three! Two! One! Go!!", 이어서 5번째 PERFECT마다 "Perfect!", 격파 "K.O.!", 판정의 "You win!"과 "You lose"<br>화면 사건의 순간에 맞춰 출력 지연(60ms)만큼 미리 넣음 | [소리](docs/guide.md#소리) |
| 일시 정지 | 혼자 할 때 <kbd>ESC</kbd> → 그림을 어둡게 하고 "일시 정지", 남은 시간은 그대로, 다시 <kbd>ESC</kbd> → 0.8초 뒤 계속<br>다른 사람이 들어오면 저절로 계속 | [일시 정지](docs/guide.md#일시-정지) |

- 라운드의 끝, 진행 화면, 보스전 연출의 사건 → 클라이언트가 이미 받는 값(점수, 콤보, 남은 시간, 칸 그림, 보스전 상태)만으로 가림
- 번쩍이는 연출 → 같은 자리를 1초에 세 번보다 자주 번쩍이지 않음

<p align="right"><a href="#top">↑ 맨 위로</a></p>

## F. 사용 설명

<p align="center"><img src="docs/img/banner_f.png" width="900" alt="F장 사용 설명, F-1부터 F-7까지: 설치와 실행, 여러 명이 같이 하기, 막힐 때, 조작 키"></p>

<p align="center"><a href="#f-1-설치와-실행">F-1 설치와 실행</a> · <a href="#f-2-여러-명이-같이-하기">F-2 여러 명이 같이 하기</a> · <a href="#f-3-손으로-실행하기">F-3 손으로 실행하기</a> · <a href="#f-4-막힐-때">F-4 막힐 때</a> · <a href="#f-5-터미널-화면-방식">F-5 터미널 화면 방식</a> · <a href="#f-6-뇌-자료가-없을-때">F-6 뇌 자료가 없을 때</a> · <a href="#f-7-조작-키">F-7 조작 키</a></p>

### F-1. 설치와 실행

리눅스와 WSL2에서는 Ubuntu 24.04에 `gcc`와 `make`만 있으면 됩니다.<br>윈도우에서는 WSL 안의 우분투에서 빌드하고 실행합니다.<br>**명령은 모두 저장소 맨 위 폴더에서 칩니다.**<br>한 컴퓨터에서 바로 해 보는 명령 두 줄: 위 요약의 [9. 실행](#9-빌드--실행--사용-명령-두-줄로-한-컴퓨터에서-바로)

윈도우에서는 처음 한 번 차례로 다음을 합니다. 1~2의 명령은 [F-3](#f-3-손으로-실행하기)의 "1. 설치와 빌드"에 있습니다.

1. WSL과 우분투 설치 (`wsl --install -d Ubuntu-24.04`)
2. 우분투에서 `gcc`, `make`, `git`을 깔고 코드를 받음 (`git clone` 뒤 `cd 2026_sysprog`)
3. 터미널 프로필 넣기 (`tools/wt_profile.json`, 넣는 법은 [`docs/guide.md`의 "화면을 좋게 보기"](docs/guide.md#화면을-좋게-보기))
4. 우분투 창을 전체 화면으로 하고 저장소 폴더에서 실행 (셋 가운데 하나)
    - 한 컴퓨터에서 혼자: `make` → `make demo-local` (서버 + 봇 2명 + 나, `build/dev`)
    - 방 만들기, 방 참가: `make release` → `build/release/client` (입장 화면에서 <kbd>1</kbd> 방 만들기 또는 <kbd>2</kbd> 방 참가)
    - 게임 창 열기: `make play` (발표용 빌드를 만들고, Windows Terminal에 글자 크기를 맞춘 프로필 `tools/wt_profile.json`을 넣어 그 프로필의 전체 화면 창을 새로 열어 실행)
- 소리: WSL에서는 WSLg의 PulseAudio로 나옴 (게임 중 <kbd>M</kbd> 켜고 끄기, 클라이언트의 `--no-sound`, 음악만 `--no-music`, 목소리만 `--no-voice`)
- 창이 240칸 x 67줄보다 작음: 게임 대신 지금 몇 칸인지와 글자를 줄이라는 안내 (창을 키우면 바로 이어짐)
- `make`: 메모리 검사를 켠 빌드를 `build/dev`에 생성 (검사 도구가 없으면 저절로 검사 없이 빌드)
- 진짜 뇌(기본): `make demo-local`과 `make server`가 처음 실행 때 자료(약 126MB)를 `curl`로 받아 `data/`에 준비, 터미널에서는 진행 막대가 보임 (미리 받으려면 `make brain-data`)<br>파이썬 불필요, 받는 시간 말고는 몇 초
- 가짜 뇌: `BRAIN=fast`를 붙였거나 자료를 받지 못함 → 규칙으로 만든 가짜 뇌로 실행 ([F-6](#f-6-뇌-자료가-없을-때))
- 여러 명이 할 때: 한 사람이 입장 화면에서 <kbd>1</kbd> 방 만들기 후 방 번호를 불러 줌<br>나머지는 <kbd>2</kbd> 방 참가에서 그 번호 입력 ([F-2](#f-2-여러-명이-같이-하기))
- 명령의 전체 목록: `make help` (`Makefile` 맨 위에도 있음), 서버와 클라이언트의 옵션은 `--help`

### F-2. 여러 명이 같이 하기

한 사람이 방을 만들고(서버) 나머지는 그 방에 들어갑니다.<br>참가자 자리는 3개이고, 그 뒤로 들어온 사람은 관전합니다.

0. 모두: 같은 Wi-Fi(또는 같은 휴대폰 핫스팟)에 붙음
1. 모두: 우분투의 저장소 폴더에서 `make release` 뒤 `build/release/client` 실행 (처음이면 [F-1](#f-1-설치와-실행)의 설치부터)
2. 방을 만드는 사람: 입장 화면에서 <kbd>1</kbd> 방 만들기<br>크게 뜨는 방 번호(예: `0.12`)를 불러 주고 <kbd>ENTER</kbd>로 로비에 들어감
3. 들어가는 사람: 입장 화면에서 <kbd>2</kbd> 방 참가<br>목록에 뜬 방을 고르거나 방 번호를 치고 <kbd>ENTER</kbd>
4. 모두: 로비에 모두 보이면 각자 <kbd>스페이스</kbd>(준비), 방장이 <kbd>R</kbd>(시작)

- 처음 방 만들기나 방 참가를 고름: 이름을 물음 (한 번 정하면 다음부터 그 이름, <kbd>N</kbd>으로 바꿈)
- WSL에서 방을 만듦: 다른 컴퓨터가 들어올 수 있게 포트를 열려고 윈도우가 허락 창을 한 번 띄움 → "예"를 누름
- 허락 창을 거절: 방은 되지만 이 컴퓨터 안의 사람만 들어옴
- 연 포트: 게임이 끝나면 저절로 닫힘
- 다른 컴퓨터의 WSL에서 만든 방: 목록에 뜨지 않음 → 방 번호를 침

자세히: [`docs/guide.md`의 "방 만들기와 방 참가"](docs/guide.md#방-만들기와-방-참가)

### F-3. 손으로 실행하기

방 만들기를 쓰지 않을 때(또는 그것으로 안 될 때)의 방법입니다.<br>게임은 리눅스에서만 돌므로 윈도우는 WSL 안의 우분투, 맥은 가상 머신 안의 우분투에서 실행합니다.<br>자세히: [`docs/network.md`](docs/network.md)

0. 모두: 같은 Wi-Fi(또는 같은 휴대폰 핫스팟)에 붙음
1. 모두: 설치와 빌드(처음 한 번)
2. 서버를 띄우는 사람: 포트 열기, 주소 확인, 서버 띄우기, 자기도 입장
3. 접속하는 사람: 받은 주소로 입장
4. 모두: 준비하고 시작

- 윈도우나 맥의 터미널에서 바로 빌드할 수는 없음
- 서버와 클라이언트가 받는 옵션: `build/release/server --help`, `build/release/client --help` (모르는 옵션을 주면 "(--help로 옵션 보기)"와 함께 끝남)
- 손으로 넣은 방화벽 규칙("Super Syp Party")과 포트 포워딩을 방 만들기가 어떻게 다루는지: [A-6](#a-6-방-만들기와-방-참가)

<details>
<summary>네 단계의 명령 (설치와 빌드, 서버 띄우기, 접속하기, 시작과 끝내기)</summary>

**1. 설치와 빌드.** 모두 처음 한 번 합니다. 우분투에 `gcc`, `make`, `git`을 깔고 코드를 받아 `make release`로 빌드합니다.

1. 윈도우라면 시작 버튼을 우클릭해 "터미널(관리자)"을 열고 아래를 입력 (재부팅하라고 나오면 재부팅)
   ```
   wsl --install -d Ubuntu-24.04
   ```
2. 우분투가 사용자 이름과 비밀번호를 물으면 정함 (비밀번호는 칠 때 화면에 보이지 않음)
3. 우분투 창에서 받고 빌드
   ```sh
   sudo apt update && sudo apt install -y gcc make git
   git clone https://github.com/2026SuperSyp/2026_sysprog.git
   cd 2026_sysprog && make release
   ```
4. 뇌 자료는 서버를 띄우는 사람만 필요 (`make server`가 처음 실행 때 받음, 미리 받으려면 `make brain-data`)

전에 받아 둔 사람은 1~3 대신 새 버전만 받아 다시 빌드합니다. 서버와 버전이 다르면 접속이 거절되므로 모이기 전에 모두 합니다.

```sh
cd 2026_sysprog && git pull && make release
```

맥의 가상 머신 같은 ARM 컴퓨터에서도 같은 명령으로 빌드됩니다.

**2. 서버를 띄우는 사람.** 윈도우에서 포트 4620을 열고 Wi-Fi 주소를 확인한 뒤, 우분투에서 서버를 띄웁니다.

1. "터미널(관리자)"에서 포트 4620을 엶 (WSL은 윈도우 뒤에 숨어 있어서 이렇게 해야 다른 컴퓨터가 들어옴)<br>컴퓨터를 다시 켜면 다시 해야 함, 한 번만 해 두는 방법은 `docs/network.md`의 방법 1
   ```powershell
   $ip = (wsl hostname -I).Trim().Split(' ')[0]
   netsh interface portproxy add v4tov4 listenport=4620 listenaddress=0.0.0.0 connectport=4620 connectaddress=$ip
   New-NetFirewallRule -DisplayName "Super Syp Party" -Direction Inbound -Protocol TCP -LocalPort 4620 -Action Allow
   ```
2. 같은 창에서 `ipconfig`를 치고 "무선 LAN 어댑터 Wi-Fi"의 IPv4 주소(예: 192.168.0.12)를 적어 둠 ("vEthernet (WSL)"의 주소는 쓰지 않음)
3. 우분투 창 하나에 서버를 띄움 (이 창은 끄지 않고 둠, 다른 포트는 `PORT=N`)
   ```sh
   cd 2026_sysprog && make server MODE=release PORT=4620
   ```
4. 우분투 창을 하나 더 열어 <kbd>F11</kbd>로 전체 화면을 만들고 자기도 입장 (입장 화면에서 <kbd>2</kbd> 방 참가를 고르면 이 컴퓨터의 서버가 목록에 뜸)
   ```sh
   cd 2026_sysprog && make client MODE=release NAME=이름
   ```
5. 2번에서 적은 주소를 다른 사람에게 알려 줌

**3. 접속하는 사람.** 받은 주소를 `HOST=`에 넣어 클라이언트를 띄웁니다.

1. 우분투 창을 <kbd>F11</kbd>로 전체 화면으로 만듦
2. 받은 주소를 `HOST=`에 넣어 띄움 (입장 화면에서 <kbd>2</kbd> 방 참가를 고르면 그 주소가 목록의 맨 위에 있음)
   ```sh
   cd 2026_sysprog && make client MODE=release HOST=192.168.0.12 PORT=4620 NAME=이름
   ```
   입장 화면 없이 바로 접속하려면 `build/release/client --no-title --host=192.168.0.12 --port=4620 --name=이름`

**4. 시작과 끝내기.** 로비에서 각자 <kbd>스페이스</kbd>를, 방장이 <kbd>R</kbd>을 누릅니다. 다 끝나면 서버를 띄운 사람이 연 포트를 닫습니다.

1. 로비에 모두 보이면 각자 <kbd>스페이스</kbd>를 누름(준비)
2. 로비에 방장으로 표시된 사람이 <kbd>R</kbd>을 누름(시작)
3. 나갈 때는 로비에서 <kbd>Q</kbd>, 입장 화면에서는 <kbd>6</kbd> 나가기<br>서버는 띄운 창에서 <kbd>Ctrl</kbd> + <kbd>C</kbd>로 끔
4. 다 끝나면 서버를 띄운 사람은 "터미널(관리자)"에서 열어 둔 포트를 닫음
   ```powershell
   netsh interface portproxy delete v4tov4 listenport=4620 listenaddress=0.0.0.0
   Remove-NetFirewallRule -DisplayName "Super Syp Party"
   ```

</details>

### F-4. 막힐 때

증상마다 까닭과 할 것을 적었습니다.

| 증상 | 까닭 | 할 것 |
|---|---|---|
| 접속이 안 됨 | 다른 Wi-Fi에 있거나, 학교·카페의 Wi-Fi가 기기끼리의 접속을 막음 | 모두 같은 휴대폰 핫스팟에 붙임<br>서버 쪽은 `ipconfig`로 주소를 다시 확인해 알려 줌 |
| "버전이 다릅니다" | 받은 코드가 서버와 다름 | `git pull && make release` |
| "포트 4620번을 이미 다른 프로그램이 쓰고 있습니다" | 먼저 띄운 서버가 그 포트에 떠 있음 | 그 서버를 끄거나 다른 포트로: `--port=N` (`make server PORT=N`), 접속하는 쪽도 같은 번호 |
| "모르는 옵션" | 서버나 클라이언트가 받지 않는 옵션 | `--help`로 받는 옵션 확인 |
| `data/`나 `ui/assets/`를 찾지 못함 | 저장소 맨 위가 아닌 폴더에서 실행함 | `cd 2026_sysprog` 뒤 다시 실행 |
| 창이 작다는 안내가 뜸 | 터미널이 240칸 x 67줄보다 작음 | <kbd>F11</kbd>로 전체 화면을 만들고 <kbd>Ctrl</kbd> + <kbd>-</kbd>로 글자를 줄임 |
| 로비와 보스전이 다른 사람 화면보다 거칠고 단순함 | 터미널이 픽셀 그림(Sixel)을 받지 못해 글자 칸으로 그림 (게임 진행과 판정은 같음) | [F-5](#f-5-터미널-화면-방식)의 그림을 받는 터미널 |
| 소리가 나지 않음 | WSLg가 꺼져 있어 PulseAudio 서버(`/mnt/wslg/PulseServer`)가 없음, 또는 <kbd>M</kbd>으로 꺼 둠 | `build/logs/sound.log`에서 붙은 곳과 끊긴 까닭 확인, <kbd>M</kbd>으로 다시 켬 |
| 에어팟 고개 인식을 켠 뒤 블루투스 헤드셋 소리가 끊김 | WSL이 윈도우의 블루투스 어댑터를 넘겨받음 | 그동안 PC 스피커나 유선 이어폰으로 들음, 게임을 끄면 돌려줌 |
| `apt update`가 "is not valid yet"으로 실패함 | 컴퓨터의 시계가 틀림 (가상 머신에서 자주 그럼) | `sudo date -s "2026-12-01 13:00:00"`처럼 지금 시각으로 맞추고 다시 함 |

- 프로그램이 죽어도 터미널은 원래대로 돌아옴, 그래도 화면이 이상하면 `reset`

### F-5. 터미널 화면 방식

화면을 터미널에 보내는 방법은 픽셀 그림(Sixel)과 글자 칸 둘입니다.<br>클라이언트가 시작할 때 터미널에 물어보고 고릅니다.

| 방법 | 언제 | 보이는 것 |
|---|---|---|
| 픽셀 그림(Sixel) | 터미널이 Sixel 그림을 받을 때 (Windows Terminal은 1.22부터 받음) | 실제 해상도의 그림 (README의 화면 그림이 이것) |
| 글자 칸 | 그 밖의 터미널 | 글자 한 칸을 픽셀 가로 1개, 세로 2개로 쓴 그림 |

- 글자 칸으로 볼 때: 게임은 똑같이 되고 그림만 거침 (로비와 보스전은 해상도가 낮아 더 단순한 그림)
- 고르는 것을 직접 정하기: `client --gfx=sixel` 또는 `--gfx=cell`
- 터미널이 화면을 제때 그리는지: `make termbench`로 잼

**그림을 받는 터미널**

- 윈도우: Windows Terminal 1.22 이상. Microsoft Store에서 업데이트<br>시작 메뉴의 "터미널"을 열어 `wsl`을 친 뒤 접속<br>검은 "Ubuntu" 창은 그림을 받지 못할 수 있음
- 리눅스, 맥의 가상 머신 안 우분투: 기본 터미널은 그림을 받지 못함<br>`sudo apt install -y foot`으로 깔고 `foot`을 침 → 뜨는 새 창을 크게 키운 뒤 거기서 접속<br>`foot` 창이 뜨지 않음 → 글자 칸 화면으로 그냥 함

### F-6. 뇌 자료가 없을 때

뇌 자료가 없어도 게임은 됩니다.<br>이때는 가짜 뇌로 진행합니다.

- `make demo-local`, `make server`: 자료가 없으면 먼저 받고 진짜 뇌로 시작 (`BRAIN=fast` → 받지 않고 가짜 뇌)
- 자료를 받지 못했거나 뇌가 뜨지 못함: 서버가 알리고 가짜 뇌로 바꿔 진행
- 진짜 뇌가 아니면 띄우지 않게 하려면: `server --brain-strict`
- 받는 자료: 저장소에 들어 있지 않음 (`data/`는 올리지 않음)<br>터미널에서 받으면 `curl`의 진행 막대, 뉴런 집단은 한 줄 요약 (집단마다 보려면 `BRAIN_GROUPS_VERBOSE=1`)
- 자료가 없는 컴퓨터에서 방 만들기: 클라이언트가 자료를 뒤에서 받기 시작 (몇 분 걸림)<br>그 방은 가짜 뇌로 돌고, 다 받은 뒤에 만드는 방부터 진짜 뇌를 씀

### F-7. 조작 키

화면마다 주요 키입니다.<br>화면마다의 키 전부는 아래 접는 칸에 있습니다.

- 입장 화면: <kbd>1</kbd> 방 만들기, <kbd>2</kbd> 방 참가, <kbd>3</kbd> 에어팟 연결하기, <kbd>4</kbd> 설정, <kbd>5</kbd> 지난 랭킹, <kbd>6</kbd> 나가기
- 로비: <kbd>스페이스</kbd> 준비, <kbd>R</kbd> 시작(방장), <kbd>Q</kbd> 나가기
- 미니게임: <kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd> 이동, <kbd>스페이스</kbd> 쓰기
- 보스전 1페이즈 (추격): <kbd>A</kbd> <kbd>D</kbd> 차선, <kbd>W</kbd>나 <kbd>스페이스</kbd> 점프, <kbd>S</kbd> 슬라이드
- 보스전 2페이즈 (3D 싸움): <kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd> 이동, <kbd>Shift</kbd>를 누른 채 이동하면 살금살금, 마우스로 시선, 클릭이나 <kbd>E</kbd>로 도구 쓰기
- 일시 정지: 혼자 할 때는 <kbd>ESC</kbd>로 일시 정지/계속 (미니게임, 추격, 3D 싸움)
- 소리: <kbd>M</kbd> 켜고 끄기
- 게임 도중 나가기: <kbd>Q</kbd>를 1.5초 안에 두 번

<details>
<summary>전체 조작 키 (화면마다의 키 전부)</summary>

- 입장 화면: 고르기: 방향키로 고르고 <kbd>스페이스</kbd>나 <kbd>엔터</kbd>, 숫자 키로 바로 고를 수도 있음
- 입장 화면: 메뉴: <kbd>1</kbd> 방 만들기, <kbd>2</kbd> 방 참가, <kbd>3</kbd> 에어팟 연결하기, <kbd>4</kbd> 설정, <kbd>5</kbd> 지난 랭킹, <kbd>6</kbd> 나가기
- 입장 화면: 나가기: <kbd>6</kbd> 나가기 또는 <kbd>Ctrl</kbd> + <kbd>C</kbd> (<kbd>Q</kbd>로는 나가지 않음)
- 이름 넣기: 처음 방 만들기나 방 참가를 고르면 물음, 글자 치기, <kbd>Backspace</kbd>, <kbd>ENTER</kbd> (한글도 됨)
- 설정: <kbd>W</kbd> <kbd>S</kbd>(또는 <kbd>↑</kbd> <kbd>↓</kbd>) 줄 고르기, <kbd>A</kbd> <kbd>D</kbd>(또는 <kbd>←</kbd> <kbd>→</kbd>) 값 바꾸기, <kbd>Q</kbd>나 <kbd>ESC</kbd> 돌아가기
- 설정: 이름 줄: <kbd>ENTER</kbd> 고치기 시작, <kbd>ENTER</kbd> 정하기, <kbd>ESC</kbd> 그만두기
- 방 만들기: <kbd>ENTER</kbd> 로비로 들어가기, <kbd>N</kbd> 이름 바꾸기, <kbd>Q</kbd> 방 취소
- 방 참가: <kbd>↑</kbd> <kbd>↓</kbd> 방 고르기, 방 번호 치기, <kbd>ENTER</kbd> 들어가기, <kbd>N</kbd> 이름 바꾸기
- 로비: <kbd>스페이스</kbd> 준비, <kbd>R</kbd> 시작(방장), <kbd>B</kbd> 바로 보스전(방장), <kbd>Q</kbd> 나가기
- 규칙 설명: <kbd>스페이스</kbd> 건너뛰기 (이번 라운드에 뛰는 사람이 모두 누르면 바로 시작)
- 미니게임: <kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd> 이동, <kbd>스페이스</kbd> 쓰기
- 미니게임: 고개로: 에어팟을 연결했으면 고개를 오른쪽, 왼쪽으로 돌려 <kbd>D</kbd> <kbd>A</kbd>, 숙여 <kbd>S</kbd>, 들어 <kbd>W</kbd>
- 탈락했을 때: <kbd>R</kbd> 부활 (거미줄 탈출, 파리채 피하기, 음식 골라 먹기에서 됨)
- 더 뛰지 않을 때: <kbd>스페이스</kbd> 부활하지 않고 넘기기 (빨리 감기 전의 3초를 기다리지 않음)
- 보트 탈출 (협동): 차례가 오면 <kbd>A</kbd>(왼쪽 노)나 <kbd>D</kbd>(오른쪽 노)로 노 젓기
- 보트 탈출: 그 밖의 키: <kbd>스페이스</kbd> 차례 넘기기, <kbd>W</kbd> 물 튀기기, <kbd>F</kbd> 쓴 열매
- 보스전 1페이즈 (초파리 추격): <kbd>A</kbd> <kbd>D</kbd> 차선, <kbd>W</kbd>나 <kbd>스페이스</kbd> 점프, <kbd>S</kbd> 슬라이드 (물리면 3D 싸움 체력 하나가 깎임)
- 3D 싸움: 움직이기: <kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd> 이동, 마우스나 <kbd>←</kbd> <kbd>→</kbd>로 시선(에어팟을 연결했으면 고개로도)
- 3D 싸움: 도구: 클릭이나 <kbd>E</kbd> 도구 쓰기, <kbd>1</kbd>~<kbd>4</kbd> 도구 고르기(파리채, 스프레이, 끈끈이, 먹이), <kbd>F</kbd>나 마우스 휠 다음 도구
- 3D 싸움: 몸: <kbd>R</kbd>이나 오른쪽 클릭 막기, <kbd>스페이스</kbd> 뛰기, <kbd>Shift</kbd>를 누른 채 이동하는 동안 살금살금 (<kbd>Caps Lock</kbd>은 꺼 둠), <kbd>H</kbd> 안내
- 어디서나: <kbd>Tab</kbd> 볼 화면 바꾸기(관전), 미니게임의 오른쪽 위 칸은 <kbd>Tab</kbd> 없이도 3초마다 다음 사람으로
- 일시 정지: 혼자 할 때는 <kbd>ESC</kbd>로 일시 정지/계속 (미니게임, 추격, 3D 싸움. 3D 싸움에서 <kbd>H</kbd> 안내가 떠 있으면 먼저 닫음)
- 소리: <kbd>M</kbd> 켜고 끄기 (입장 화면에서도)
- 게임 도중 나가기: 미니게임과 보스전에서는 <kbd>Q</kbd>를 1.5초 안에 두 번 누름

**그 밖에**

- 미니게임의 조작 키: 게임 내내 화면 맨 위 왼쪽에 표시
- 규칙 설명을 픽셀 그림으로 볼 때: 시프봇 옆 땅 위에 선 참가자가 준비하면 깡충 뛰고 머리 위에 체크
- 고개로 하는 조작: 보스전 1페이즈 추격에서도 같음
- 추격에서 초파리와 차선이 다름: 물리지 않음 (뒤에서 쫓아오는 초파리가 화면에 그대로 보이고, 거리는 위 띠의 막대)
- 게임 도중 <kbd>Q</kbd>를 두 번 눌러야 하는 까닭: <kbd>Q</kbd>가 <kbd>W</kbd> <kbd>A</kbd> 옆에 있어서 (한 번으로는 나가지 않음)

더 알아볼 것: [에어팟 연결](docs/guide.md#에어팟), [설정](docs/guide.md#설정), [미니게임을 고개로](docs/guide.md#미니게임을-고개로)

</details>

<p align="right"><a href="#top">↑ 맨 위로</a></p>

## G. 폴더와 문서

<p align="center"><img src="docs/img/banner_g.png" width="900" alt="G장 폴더와 문서, G-1부터 G-4까지: 폴더, tools/, 더 자세한 문서, 출처와 라이선스"></p>

<p align="center"><a href="#g-1-폴더">G-1 폴더</a> · <a href="#g-2-tools에-있는-것">G-2 tools/에 있는 것</a> · <a href="#g-3-더-자세한-문서">G-3 더 자세한 문서</a> · <a href="#g-4-출처와-라이선스">G-4 출처와 라이선스</a></p>

### G-1. 폴더

폴더 하나에 한 가지 일을 맡겼습니다.

- `core/`: 서버, 클라이언트, 스테이지를 띄우는 코드, 랭킹, 뇌 프로세스 감시, 서버와 화면이 같이 쓰는 점수 규칙(`combo.h`, `late.h`, `awards.h`, `chance.h`)
- `brain/`: 뇌 시뮬레이터와 뇌 프로세스, 공유 메모리
- `boss/`: 보스전의 계산(규칙, 초파리의 몸)과 3D 그리기
- `ui/`: 터미널, 입력, 글자와 그림, 화면 내보내기, 소리(효과음, 배경 음악, 목소리)
- `ui/assets/`: 글꼴, 그림, 뇌 그림 자료(`brain_front.bin`), 입체 뇌의 점 자료(`brain_points.bin`), 규칙 카드의 미리보기 자료(`preview/`), 배경 음악(`bgm/`), 목소리 조각(`voice/`)
- `stages/`: 미니게임 (폴더 하나가 게임 하나)
- `include/`: 미니게임이 쓰는 헤더 네 개, 통신 규격, 서버와 클라이언트가 같이 쓰는 규칙 카드의 때(`card_time.h`)
- `tools/`: 자료 준비, 검사, 측정 도구 ([G-2](#g-2-tools에-있는-것))
- `screens/`: 로비, 결과, 랭킹, 관전 화면을 따로 만들 때 넣는 자리 (비어 있으면 코어의 기본 화면을 씀)
- `tests/`: 자동 검사
- `docs/`: 문서

### G-2. tools/에 있는 것

자료 준비, 검사, 측정 도구입니다.

- 뇌 자료 준비: `brain_data.c`(받기와 sha256 확인), `brain_groups.c`(뉴런 집단과 위치), `brain_points.c`(입체 뇌의 점 자료 `ui/assets/brain_points.bin`)
- 뇌 탐침과 반응 표: `brainprobe.c`, `braintable.c`
- 대조 실험: `brain_compare.c`(섞은 배선 만들기와 반응 나란히 보기), `make brain-compare`
- 보스전 봇과 훈련: `bossbot.c`
- 터미널 속도 측정: `termbench.c`
- 스테이지 검사: `stagecheck.c`(쓰면 안 되는 함수), `botcheck.c`(`make bot`)
- 화면 하나 띄워 보기: `screen_preview.c`, `make screen SCREEN=이름`
- 시스템 콜 세기: `syscalls.c`, `make syscalls`
- 규칙 카드의 미리보기 자료 만들기: `preview_cap.c`, `make previews`
- 소리 들어 보기: `sound_test.c`, `make sound-test`(효과음), `build/dev/sound_test bgm`(배경 음악), `build/dev/sound_test voice`(목소리)
- 게임 창 열기: `play.c`, `make play` (Windows Terminal 프로필 `wt_profile.json`을 넣고 전체 화면 창을 새로 엶)
- 다른 프로그램 띄우기: `spawn.h` (셸을 거치지 않고 `fork`, `execvp`, `waitpid`)

### G-3. 더 자세한 문서

README 밖의 문서 네 가지입니다.

- [`docs/guide.md`](docs/guide.md): 팀원 안내: 스테이지와 화면을 만드는 법, 명령, 바뀐 것, 방 만들기와 방 참가, 에어팟 연결
- [`docs/network.md`](docs/network.md): 여러 대로 접속하는 법: 손으로 할 때, 그리고 방 만들기가 그 밑에서 하는 일
- [`docs/brain-notes.md`](docs/brain-notes.md): 초파리 뇌 실험 기록, 보스전 초파리의 몸과 비행의 근거
- [`docs/skeleton-design.md`](docs/skeleton-design.md): 설계서

### G-4. 출처와 라이선스

게임에 넣은 곡, 목소리, 글꼴과 그림 가운데 남이 만든 것의 출처와 라이선스입니다. 코드는 모두 직접 작성했고, 논문과 뇌 자료의 출처는 [C-5](#c-5-인용한-연구와-쓴-방법)에 있습니다.

**배경 음악** 모두 [OpenGameArt.org](https://opengameart.org)에서 받음 (곡마다 받은 파일과 되풀이 구간: `ui/assets/bgm/SOURCE.txt`)

- 입장 화면, 로비: "Summer Sunday" · celestialghost8 · CC0 · <https://opengameart.org/content/summer-sunday>
- 음식 골라 먹기: "Jump and Run (8-bit)" · bart · CC-BY 3.0 · <https://opengameart.org/content/jump-and-run-8-bit>
- 거미줄 탈출: "Backup Plan" (묶음 "10 More Chiptune Tracks" 가운데 한 곡) · Zane Little Music · CC0 · <https://opengameart.org/content/10-more-chiptune-tracks-another-bag-of-chips>
- 초파리 추격 (보스전 1페이즈): "Space Dimensions (8bit/Retro Version)" · Matthew Pablo · CC-BY 3.0 · <https://opengameart.org/content/space-dimensions-8bitretro-version>
- 3D 싸움 (보스전 2페이즈): "Space Boss Battle Theme" · Matthew Pablo · CC-BY 3.0 · <https://opengameart.org/content/space-boss-battle-theme>
- CC-BY 3.0 라이선스: <https://creativecommons.org/licenses/by/3.0/>
- 바꾼 것 (다섯 곡 모두): 모노로 섞고 22050Hz로 바꿈, 크기를 고르게 맞춤(정규화), 되풀이 구간을 골라 그 뒤를 잘라 냄, IMA ADPCM으로 다시 적음
- 나머지 화면의 곡: 이 게임을 위해 코드로 지은 합성 곡 (`ui/bgm.c`)

**안내 음성**

- 안내 음성: Kenney의 'Voiceover Pack: Fighter'(kenney.nl, CC0 1.0)와 Kokoro-82M 음성 합성 모델(hexgrad, Apache License 2.0, 목소리 am_michael)
- 주소: <https://kenney.nl/assets/voiceover-pack-fighter>, <https://huggingface.co/hexgrad/Kokoro-82M>
- 대사별 출처와 처리: `ui/assets/voice/SOURCE.txt` (음높이와 빠르기 맞추기, 압축, 짧은 메아리, 16000Hz 모노로 바꿈)

**글꼴** (라이선스 전문: `ui/assets/FONT_LICENSE.txt`)

- Freesentation 2.001: Copyright 2024 The Freesentation Authors · SIL Open Font License 1.1 · <https://freesentation.blog/> · 글자 그림과 윤곽선으로 바꿔 담음 (`hangul12.fnt`, `font_outline.fnt`)
- Galmuri 2.40.4: Copyright (c) 2019–2025 Lee Minseo · SIL Open Font License 1.1 · <https://github.com/quiple/galmuri> · 쓰는 글자의 비트맵만 골라 담음 (`galmuri.fnt`)

**그 밖에 참고한 것**

- 에어팟 통신 규격: 공개 분석 문서의 사실만 참고, 코드는 가져오지 않음: LibrePods의 "AAP Definitions" 문서(<https://github.com/librepods-org/librepods>), MousePods의 문서(<https://github.com/starman-tech/mousepods>) (출처는 `ui/airpods.c`의 맨 위)
- 경북대 교표와 KNU 워드마크: 학교 UI 안내(en.knu.ac.kr의 Symbols)에 실린 모양과 비율을 식으로 옮겨 3D 싸움의 맵에 그림 (`boss/boss_view_hd.c`의 맵 셋 부분)

<p align="right"><a href="#top">↑ 맨 위로</a></p>

## English summary

**Super Syp Party** is the ELEC462 System Programming team project of Team 5: a multiplayer party game that runs entirely in the terminal. Up to three players join one server (later arrivals spectate) and play four 20-second mini-game rounds against a fruit fly driven by a whole-brain simulation (FlyWire v783 wiring data, 138,639 neurons, a leaky integrate-and-fire simulator we wrote ourselves). The four rounds are drawn from six mini-games in a new order every game: Food Pick, Swatter Dodge, Rock Dodge, Web Escape, Boat Escape (co-op) and Flapping Fly. Each player starts with three chances and loses one for every round lost to the fly. Players with chances left after the last round face the boss in two phases: phase 1 is a 30-second chase in which a giant fly runs after the players from behind (players who get bitten lose one of their three hearts for the fight but keep playing), then a spinning wheel picks one of three campus maps and phase 2 is a 3-minute 3D fight against the fly. The game ends with three hidden bonus awards (+20 each) and the ranking.

- Written in C (gnu11) with Linux system calls and pthreads only, no external libraries. About 62,000 lines without comments and blank lines (about 18,300 of them tests). It uses 64 distinct system calls, counted from the built object files by `make syscalls`. `make test` runs 45 unit test programs and 9 scenarios; `make test-fail` runs 12 failure cases. By default both run on a build with AddressSanitizer and UBSan.
- Threads and sockets: the server runs 8 kinds of threads (game master, accept, per-connection reader, per-connection writer, signal, server discovery, admin FIFO, brain watchdog). Only the game master changes the game state; the other threads put events in a queue and wake it with `eventfd`. The client runs five threads (receive, input, draw, terminal output, sound) plus worker threads that split the 3D frame by rows. Four kinds of sockets: TCP (game connection), UDP broadcast (finding rooms), Bluetooth L2CAP (AirPods) and UNIX domain (sound).
- Eight key features, counted by what a player does: making and joining a room, mini-games against the brain, the two-phase boss fight, spectating, reconnecting, the saved ranking, AirPods and mouse input, and server administration. The system programming behind them:
  - Rooms over TCP: one player makes a room, which starts a server (`fork`, `execv`), and the others find it by UDP broadcast or type its room number (`socket`, `accept4`, `sendto`, `poll`, `eventfd`, threads, mutexes, condition variables). Late joiners can watch any player's screen, and a slow connection is sent only the latest frame. A player who drops and comes back within 10 seconds keeps score, chances and seat (session token from `getrandom`)
  - Each mini-game and the boss chase runs as its own process, so a crashed or stuck game only voids that round (`fork`, `execv`, `pipe`, `kill`, `waitpid`, `SIGCHLD`, a signal thread with `sigwaitinfo`, `setitimer`)
  - The fly brain runs as a separate process and talks through shared memory (`shm_open`, `mmap`, semaphores, seqlock); a watchdog thread restarts it when it hangs or dies and switches to a rule-based stand-in if it keeps failing, and a runaway tick is cut short and the brain reset
  - Crash-safe ranking file that several servers can share (`flock`, `fsync`, `rename`); a FIFO control channel and daemon mode for the server (`mkfifo`, `setsid`, `umask`, `dup2`)
  - Uncertainty until the reveal: once per round, a 3-second golden time at a random moment doubles the points scored (not in Boat Escape, Web Escape or overtime), a photo finish on the verdict screen when a player is within 3 points of the fly, a +30 comeback chance in the final round for the last-placed player who trails the leader by 20 or more points and beats the fly, and +30 for the player who lands the last blow in the 3D fight
  - Sound: a client thread mixes sound effects, music and an English announcer voice and streams them to PulseAudio over a UNIX domain socket using its native protocol (WSLg on Windows); a single player can pause and resume with ESC (mini-games, chase, 3D fight)
  - AirPods Pro head tracking read directly from a Bluetooth L2CAP socket, with no Bluetooth library: turning the head moves the view in the 3D fight and works as W A S D in the mini-games. The mouse is read directly from `/dev/input/eventN` (`ioctl`, `read`) on a machine booted into Linux. On WSL the game takes over the Windows Bluetooth adapter only after the player confirms with ENTER (Bluetooth headset audio stops meanwhile and is given back on exit)
- The brain is not decoration: every neuron is updated in 0.1 ms steps, and 50 ms of game time takes 4.5 to 5.2 ms on average (20 ms at most, no late ticks). With the same simulator and a shuffled wiring, the fly never responds (`make brain-compare`).
- Our addition to the published brain model: optional spontaneous left/right turning (small mean-reverting noise on the five strongest excitatory inputs to the DNa02 steering neurons on each side), turned on only for Boat Escape and the 3D fight (`brain_wander = 1.0`); 0 is the paper's model as is. Also our addition: in Swatter Dodge and Food Pick a random "phantom approach" feeds the brain a looming stimulus from one side through the same sensory path as real objects (`phantom_rate`, `phantom_gain`; 0 = off), and when the brain responds the fly only flinches for 0.3 s (drawing only: no effect on hits, score or its jump cooldown).
- Credits: music from OpenGameArt.org (CC0 and CC-BY 3.0, Matthew Pablo, bart, celestialghost8, Zane Little Music), voice from Kenney's Voiceover Pack: Fighter (CC0) and the Kokoro-82M speech model (Apache 2.0), fonts Freesentation and Galmuri (SIL OFL 1.1). The AirPods protocol follows facts from public write-ups (LibrePods, MousePods) without taking their code, and the KNU emblem on the 3D maps is redrawn from the university's published proportions. All code is our own. Details and the changes made are in section G-4.
- On Windows, install WSL with Ubuntu 24.04 (`wsl --install -d Ubuntu-24.04`), then install `gcc`, `make` and `git` in Ubuntu, clone the repository and use the commands below, always from the repository root (the programs read `data/`, `build/logs/`, `ui/assets/` and `stages/` relative to it).
- To play together on several computers (same Wi-Fi), everyone builds with `make release` and runs `build/release/client`. One player presses 1 "방 만들기" (make a room) and reads out the room number; the others press 2 "방 참가" (join) and type it.
- To build, use Ubuntu 24.04 (WSL2 works) with `gcc` and `make`:

```sh
make                      # build everything
make test                 # automated tests
make demo-local           # server + 2 bots + you, on one machine (dev build)
make release              # optimised build for hosting or joining a room: build/release/client
make play                 # open a full-screen game window (Windows Terminal on WSL)
make syscalls             # list the system calls the game really calls
```

- `make` and `make demo-local` use the dev build in `build/dev`: AddressSanitizer and UBSan on, `-O1`, with only the brain simulator (`brain/lif.c`) at `-O2` so the real brain keeps the 50 ms tick. `make release`, `make play` and `make demo-local MODE=release` use the optimised build in `build/release`.
- The terminal must be at least 240 x 67 cells: go full screen, then press `Ctrl` + `-` to shrink the font.
- `make demo-local` and `make server` use the real brain by default and download its data once on first run (about 126 MB with `curl`, no Python: the converted wiring comes from the repository's Release and a small C tool builds the neuron groups). With `BRAIN=fast`, or if the download fails, the game runs with a rule-based stand-in brain.
