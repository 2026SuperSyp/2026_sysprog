/* 효과음의 합성과 섞기(ui/snd.h). 녹음한 파일 없이 음 하나하나를 파형, 음량 변화, 음 높이 미끄러짐으로 만든다.
 * 소리 종류마다 음 목록(아래 표)이 있고, 소리를 내면 그 음들이 각자의 때에 나온다. 섞은 값은 마지막에 한 번 자른다.
 *
 * 표현 수단(음 하나에 겹쳐 쓴다)
 *   파형       폭이 다른 사각파(50, 25, 12.5%), 폭이 바뀌는 사각파, 삼각파, 사인파, 걸러 낸 잡음(높은 "칙", 낮은 "쿵"),
 *              주파수 변조(금속성과 종소리: 흔드는 깊이가 음량을 따라 줄어 처음만 쨍하다)
 *   음량 변화  곧게, 타악기처럼 빨리 줄어듦, 네 구간(올라감, 내려감, 머묾, 사라짐)
 *   높이       처음에서 끝으로 미끄러짐, 떨림, 두 음 화음, 빠른 분산 화음
 *   메아리     몇 번, 작아지며 좌우를 번갈아
 *   좌우       소리의 좌우 + 음마다 더하는 값(오른쪽에서 왼쪽으로 지나가는 휙)
 *
 * 같은 소리가 매번 똑같지 않게(snd_mix_play)
 *   변형       음마다 어느 변형에서 나는지 적어 두고, 낼 때마다 변형을 번갈아 고른다(발소리의 왼발, 오른발)
 *   흔들림     종류마다 정한 만큼(몇 %) 높이를 무작위로 흔들고 크기도 조금 흔든다. 가락이 있는 결과음은 흔들지 않는다
 *   step       부르는 쪽이 반음 단위로 옮긴다(연속 득점이 음계를 타고 오름, ui/snd_cue.c)
 *   세기       음마다 세기의 문턱이 있어서 큰 점수일수록 반짝임과 화음이 더 붙는다
 *
 * 균형: 갈래(조작, 화면, 사건, 결과, 경고)마다 음량이 있고 조작음이 가장 작다. 같은 종류는 40ms 안에 다시 내지 않는다.
 * 동시에 나는 소리는 SND_MAX_SOUNDS까지이고, 넘치면 덜 중요한 소리를 끊거나 새 소리를 버린다. 한꺼번에 몰린 요청은
 * snd_mix_batch가 중요한 차례로 줄인다.
 *
 * 가락은 모두 이 게임을 위해 지은 것이다(장3화음과 5도를 오르내리는 짧은 음형). 알려진 게임의 소리를 본뜨지 않았다.
 * 상태는 snd_mix_t 하나에 다 있고 전역 상태가 없다: 소리 스레드가 하나를 쓰고 검사는 따로 만들어 본다. */
#include "ui/snd.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TWO_PI 6.283185307179586

/* 음 이름(Hz) */
#define C3 130.81f
#define E3 164.81f
#define F3 174.61f
#define G3 196.00f
#define GS3 207.65f
#define A3 220.00f
#define B3 246.94f
#define C4 261.63f
#define D4 293.66f
#define E4 329.63f
#define F4 349.23f
#define FS4 369.99f
#define G4 392.00f
#define A4 440.00f
#define B4 493.88f
#define C5 523.25f
#define D5 587.33f
#define E5 659.26f
#define F5 698.46f
#define G5 783.99f
#define A5 880.00f
#define B5 987.77f
#define C6 1046.50f
#define D6 1174.66f
#define E6 1318.51f
#define F6 1396.91f
#define FS6 1479.98f
#define G6 1567.98f
#define A6 1760.00f
#define B6 1975.53f
#define C7 2093.00f
#define E7 2637.02f
#define G7 3135.96f

/* 음 하나: 때(ms), 길이(ms), 파형, 음량 변화, 올라오는 시간(ms), 높은 쪽만(잡음), 처음과 끝 주파수, 음량, 그 밖(.이름 = 값) */
#define N(at_, dur_, w_, e_, atk_, hp_, f0_, f1_, vol_, ...) { .at_ms = at_, .dur_ms = dur_, .wave = SND_W_##w_, .env = SND_E_##e_, \
    .atk_ms = atk_, .hp = hp_, .f0 = f0_, .f1 = f1_, .vol = vol_, __VA_ARGS__ }
#define TONE(at, dur, w, f, vol, ...) N(at, dur, w, LINE, 3, 0, f, f, vol, __VA_ARGS__)
#define PING(at, dur, w, f0, f1, vol, ...) N(at, dur, w, PERC, 1, 0, f0, f1, vol, __VA_ARGS__)
/* 잡음: HISS는 높은 쪽만 남긴 칙, THUD는 낮게 거른 쿵. f는 거르는 주파수 */
#define HISS(at, dur, e, atk, f0, f1, vol, ...) N(at, dur, NOISE, e, atk, 1, f0, f1, vol, __VA_ARGS__)
#define THUD(at, dur, e, atk, f0, f1, vol, ...) N(at, dur, NOISE, e, atk, 0, f0, f1, vol, __VA_ARGS__)
/* 종: 주파수 변조. r은 흔드는 배율(정수면 맑고, 1.41이나 3.5처럼 어긋나면 금속성), k는 깊이 */
#define BELL(at, dur, f, r, k, vol, ...) N(at, dur, FM, PERC, 1, 0, f, f, vol, .fm_ratio = r, .fm_idx = k, __VA_ARGS__)
/* 네 구간 */
#define ADSR(at, dur, w, f0, f1, vol, atk, dec, s, rel, ...) \
    N(at, dur, w, ADSR, atk, 0, f0, f1, vol, .dec_ms = dec, .sus = s, .rel_ms = rel, __VA_ARGS__)
#define V0 .var = 1                  /* 변형 0에서만 */
#define V1 .var = 2                  /* 변형 1에서만 */
#define V2 .var = 4                  /* 변형 2에서만 */

/* ================= 공통 ================= */
static const snd_note_t K_MENU[]   = { PING(0, 25, SQ12, G6, G6, 0.35f, V0), PING(0, 25, SQ12, A6, A6, 0.32f, V1) };
static const snd_note_t K_SELECT[] = { PING(0, 35, SQ25, D6, D6, 0.36f), PING(45, 35, SQ25, D6, D6, 0.36f),
                                       PING(90, 100, SQ25, FS6, FS6, 0.38f, .ratio2 = 1.5f) };
static const snd_note_t K_COUNT[]  = { TONE(0, 80, SQ25, D5, 0.45f), TONE(0, 80, TRI, D4, 0.35f) };
static const snd_note_t K_GO[]     = { ADSR(0, 420, PULSE, D6, D6, 0.42f, 2, 60, 0.7f, 120, .pw0 = 0.5f, .pw1 = 0.15f,
                                            .vib_hz = 7.0f, .vib_dep = 0.008f),
                                       TONE(0, 400, TRI, D5, 0.45f), HISS(0, 60, PERC, 1, 4000.0f, 4000.0f, 0.25f),
                                       N(0, 300, SQ12, LINE, 2, 0, D6, D6, 0.16f, .arp_ms = 30, .arp = { 4, 7, 12 }) };
static const snd_note_t K_CLOCK[]  = { HISS(0, 18, PERC, 0, 5000.0f, 5000.0f, 0.45f), PING(0, 30, SINE, 2000.0f, 2000.0f, 0.35f, V0),
                                       PING(0, 30, SINE, 1500.0f, 1500.0f, 0.35f, V1) };
static const snd_note_t K_CLOCK_HI[] = { HISS(0, 22, PERC, 0, 6000.0f, 6000.0f, 0.50f), PING(0, 60, SINE, 2600.0f, 2600.0f, 0.40f),
                                         PING(0, 70, SQ25, E6, E6, 0.30f, .ratio2 = 2.0f), PING(0, 90, TRI, E5, E5, 0.30f) };
static const snd_note_t K_TIMEUP[] = { TONE(0, 450, SQ50, G3, 0.32f), TONE(0, 450, SQ50, GS3, 0.32f),
                                       ADSR(0, 450, PULSE, G4, G4 * 0.97f, 0.22f, 2, 80, 0.6f, 120, .pw0 = 0.5f, .pw1 = 0.08f),
                                       THUD(0, 120, PERC, 1, 900.0f, 200.0f, 0.35f) };
/* 점수: 두 변형이 번갈아, 세기가 크면 반짝임과 위의 분산 화음 */
static const snd_note_t K_GAIN[]   = { PING(0, 60, SQ25, E6, G6, 0.40f, V0), PING(0, 60, SQ25, G6, B6, 0.38f, V1),
                                       HISS(10, 40, PERC, 0, 7000.0f, 7000.0f, 0.22f, .lvl = 1),
                                       PING(40, 70, SQ12, E7, E7, 0.20f, .lvl = 2, .arp_ms = 20, .arp = { 3, 7 }) };
static const snd_note_t K_LOSS[]   = { THUD(0, 90, PERC, 1, 900.0f, 300.0f, 0.60f, V0), PING(0, 120, TRI, 160.0f, 70.0f, 0.60f, V0),
                                       THUD(0, 100, PERC, 1, 1100.0f, 250.0f, 0.60f, V1), PING(0, 130, TRI, 180.0f, 60.0f, 0.60f, V1),
                                       PING(0, 80, SQ50, 220.0f, 110.0f, 0.18f, .lvl = 1) };
static const snd_note_t K_OUT[]    = { N(0, 450, SQ25, LINE, 3, 0, E5, E4 / 2.0f, 0.36f, .vib_hz = 9.0f, .vib_dep = 0.015f),
                                       N(0, 450, TRI, LINE, 3, 0, E4, E4 / 4.0f, 0.40f),
                                       THUD(0, 120, PERC, 1, 1500.0f, 400.0f, 0.30f, .echo_n = 1, .echo_ms = 140) };
static const snd_note_t K_REVIVE[] = { N(0, 260, PULSE, LINE, 2, 0, C5, C5, 0.30f, .pw0 = 0.12f, .pw1 = 0.5f, .arp_ms = 40, .arp = { 4, 7, 12 }),
                                       BELL(240, 380, C7, 2.0f, 1.2f, 0.30f), TONE(0, 600, TRI, C4, 0.35f),
                                       HISS(240, 160, PERC, 2, 8000.0f, 8000.0f, 0.18f) };
/* 콤보 마디: 도 미 솔 도 미 솔을 위로 쌓는다. 마디가 클수록 더 높이 오르고 메아리가 붙는다 */
#define STEP(i, f) N((i) * 60, 90, SQ25, PERC, 2, 0, f, f, 0.38f)
static const snd_note_t K_C3[]  = { STEP(0, C6), N(60, 150, PULSE, PERC, 2, 0, E6, E6, 0.38f, .pw0 = 0.25f, .pw1 = 0.1f) };
static const snd_note_t K_C5[]  = { STEP(0, C6), STEP(1, E6), N(120, 160, PULSE, PERC, 2, 0, G6, G6, 0.38f, .pw0 = 0.25f, .pw1 = 0.1f),
                                    HISS(120, 60, PERC, 1, 7000.0f, 7000.0f, 0.18f) };
static const snd_note_t K_C10[] = { STEP(0, C6), STEP(1, E6), STEP(2, G6),
                                    N(180, 180, PULSE, PERC, 2, 0, C7, C7, 0.36f, .pw0 = 0.3f, .pw1 = 0.1f, .echo_n = 1, .echo_ms = 90),
                                    TONE(180, 180, TRI, C5, 0.35f) };
static const snd_note_t K_C20[] = { STEP(0, C6), STEP(1, E6), STEP(2, G6), STEP(3, C7),
                                    N(240, 220, PULSE, PERC, 2, 0, E7, E7, 0.34f, .pw0 = 0.3f, .pw1 = 0.1f, .echo_n = 2, .echo_ms = 90),
                                    TONE(240, 220, TRI, C5, 0.35f), HISS(240, 100, PERC, 1, 7000.0f, 7000.0f, 0.20f) };
static const snd_note_t K_C30[] = { STEP(0, C6), STEP(1, E6), STEP(2, G6), STEP(3, C7), STEP(4, E7),
                                    N(300, 280, PULSE, PERC, 2, 0, G7, G7, 0.32f, .pw0 = 0.3f, .pw1 = 0.08f, .echo_n = 2, .echo_ms = 90),
                                    TONE(300, 280, TRI, C5, 0.35f), HISS(300, 120, PERC, 1, 6000.0f, 6000.0f, 0.25f),
                                    BELL(300, 500, C7, 2.0f, 1.5f, 0.18f) };
static const snd_note_t K_FEVER[] = { TONE(0, 80, SQ25, G5, 0.40f), TONE(100, 80, SQ25, G5, 0.40f), TONE(200, 80, SQ25, C6, 0.40f),
                                      ADSR(300, 360, PULSE, E6, E6, 0.40f, 2, 60, 0.7f, 120, .pw0 = 0.25f, .pw1 = 0.5f,
                                           .vib_hz = 7.0f, .vib_dep = 0.01f),
                                      N(300, 320, SQ12, LINE, 3, 0, C6, C6, 0.20f, .arp_ms = 25, .arp = { 4, 7, 12 }),
                                      TONE(0, 660, TRI, C4, 0.40f), HISS(300, 150, PERC, 1, 5000.0f, 5000.0f, 0.30f) };
static const snd_note_t K_FLY_GAIN[] = { PING(0, 45, TRI, 700.0f, 520.0f, 0.55f, V0), PING(0, 45, TRI, 620.0f, 470.0f, 0.55f, V1) };
/* 역전: 폭이 줄며 한 옥타브를 훑어 올라가고 종이 친다 */
static const snd_note_t K_FLIP[]  = { N(0, 130, PULSE, LINE, 2, 0, C5, C6, 0.34f, .pw0 = 0.5f, .pw1 = 0.1f),
                                      BELL(120, 260, G6, 3.0f, 1.8f, 0.30f), PING(120, 160, SQ25, G6, G6, 0.22f, .ratio2 = 1.26f),
                                      HISS(120, 60, PERC, 0, 7000.0f, 7000.0f, 0.20f) };
/* 판정: 이김(솔 도 미를 짚고 레를 지나 솔에서 화음으로 멈춘다) */
/* 판정: 이김. 금관 같은 화음 세 번(솔-도-미 위의 장3화음)이 오르고 높은 화음이 길게 울린다. 첫 타격에 심벌과 큰북.
 * 목소리("You win!")가 0.3초 뒤에 얹히므로 첫 두 타격은 짧게 끊는다 */
#define BRASS(at, dur, f, vol, ...) ADSR(at, dur, PULSE, f, f, vol, 4, 60, 0.75f, 80, .pw0 = 0.35f, .pw1 = 0.2f, .ratio2 = 1.26f, \
                                         .vib_hz = 6.0f, .vib_dep = 0.006f, __VA_ARGS__)
static const snd_note_t K_WIN[]   = { BRASS(0, 140, G5, 0.32f), BRASS(150, 140, C6, 0.32f), BRASS(300, 900, E6, 0.32f),
                                      BRASS(300, 900, C6, 0.20f), TONE(0, 280, TRI, G3, 0.42f), TONE(300, 900, TRI, C4, 0.42f),
                                      N(0, 1100, NOISE, PERC, 2, 1, 6000.0f, 6000.0f, 0.42f), PING(0, 220, SINE, 110.0f, 50.0f, 0.75f, .fixed = 1),
                                      HISS(300, 300, PERC, 2, 8000.0f, 8000.0f, 0.20f) };
/* 판정: 짐. 짧게 두 번 내려가는 아쉬운 소리(0.75초) */
static const snd_note_t K_LOSE[]  = { TONE(0, 200, SQ12, G4, 0.34f), TONE(0, 200, TRI, G3, 0.40f),
                                      N(230, 520, SQ12, LINE, 3, 0, E4, D4, 0.34f, .vib_hz = 5.0f, .vib_dep = 0.015f),
                                      N(230, 520, TRI, LINE, 3, 0, C3, C3 * 0.94f, 0.40f) };
/* 판정: 비겨서 통과, 관전. 중립의 짧은 마무리 */
static const snd_note_t K_PASS[]  = { TONE(0, 90, SQ25, E6, 0.30f), TONE(100, 260, SQ25, G6, 0.30f, .ratio2 = 0.7937f), TONE(0, 360, TRI, C5, 0.30f) };
/* 보너스 한 줄: 종(줄마다 부르는 쪽이 한 음씩 올린다) */
static const snd_note_t K_BONUS[] = { BELL(0, 380, A6, 2.0f, 1.6f, 0.38f), PING(0, 200, SINE, A6 * 2.0f, A6 * 2.0f, 0.12f),
                                      PING(0, 300, TRI, A5, A5, 0.20f) };
static const snd_note_t K_AWARD[] = { PING(0, 380, SQ25, C6, C6, 0.22f, .ratio2 = 1.26f), PING(0, 380, SQ25, G6, G6, 0.22f),
                                      HISS(0, 260, PERC, 1, 6000.0f, 6000.0f, 0.35f), PING(0, 380, TRI, C5, C5, 0.35f),
                                      BELL(60, 420, C7, 3.0f, 1.5f, 0.18f, .echo_n = 1, .echo_ms = 120) };
/* 북: 걸러 낸 잡음과 뚝 떨어지는 낮은 사인파 */
/* 1등 발표의 큰북: 북채 그림이 닿는 틱의 낮은 강세. 두구두구가 촘촘할 때 꼬리가 쌓여 뭉개지지 않게 짧게(90ms) */
static const snd_note_t K_DRUM[]  = { THUD(0, 80, PERC, 1, 1200.0f, 400.0f, 0.60f), PING(0, 90, SINE, 150.0f, 60.0f, 0.80f) };
/* 쾅: 낮은 울림, 심벌(높은 잡음이 길게), 몸통(낮은 잡음), 금속성 울림 */
static const snd_note_t K_CRASH[] = { PING(0, 600, SINE, 90.0f, 40.0f, 0.90f), N(0, 1200, NOISE, PERC, 2, 1, 5000.0f, 5000.0f, 0.60f),
                                      THUD(0, 300, PERC, 1, 800.0f, 200.0f, 0.50f), BELL(0, 900, 523.0f, 1.41f, 3.0f, 0.15f) };
static const snd_note_t K_CHAMP[] = { TONE(0, 120, SQ25, C6, 0.35f), TONE(140, 120, SQ25, C6, 0.35f), TONE(280, 120, SQ25, G6, 0.35f),
                                      TONE(420, 120, SQ25, E6, 0.35f),
                                      ADSR(560, 800, PULSE, C7, C7, 0.34f, 3, 100, 0.7f, 250, .pw0 = 0.25f, .pw1 = 0.1f,
                                           .vib_hz = 6.0f, .vib_dep = 0.008f),
                                      TONE(560, 760, SQ12, E6, 0.20f, .ratio2 = 1.2f),
                                      TONE(0, 560, TRI, C4, 0.40f), TONE(560, 760, TRI, C3, 0.40f),
                                      HISS(560, 200, PERC, 1, 6000.0f, 6000.0f, 0.30f) };
/* 규칙 카드: 종이가 탁 놓이고 두 음이 오른다. 넘길 때는 휙 */
static const snd_note_t K_CARD_IN[] = { HISS(0, 40, PERC, 0, 3000.0f, 3000.0f, 0.45f), THUD(0, 60, PERC, 0, 600.0f, 200.0f, 0.35f),
                                        PING(30, 70, SQ25, C6, C6, 0.30f), PING(100, 140, SQ25, G6, G6, 0.30f, .ratio2 = 0.7937f) };
static const snd_note_t K_CARD_OUT[] = { N(0, 150, NOISE, LINE, 30, 0, 1500.0f, 6000.0f, 0.45f), PING(20, 110, TRI, G5, C5, 0.22f) };
static const snd_note_t K_WIPE[]  = { N(0, 220, NOISE, LINE, 90, 0, 400.0f, 5000.0f, 0.40f, .pan = -0.4f),
                                      N(60, 200, NOISE, LINE, 80, 1, 3000.0f, 8000.0f, 0.18f, .pan = 0.4f) };
static const snd_note_t K_JOIN[]  = { BELL(0, 260, E5, 2.0f, 1.4f, 0.36f), BELL(110, 360, B5, 2.0f, 1.4f, 0.36f),
                                      PING(110, 120, TRI, B4, B4, 0.25f) };
static const snd_note_t K_READY[] = { PING(0, 80, SQ25, C6, C6, 0.30f, .ratio2 = 1.26f), HISS(0, 20, PERC, 0, 6000.0f, 6000.0f, 0.20f),
                                      PING(0, 100, TRI, C5, C5, 0.25f) };
/* 세기 드르륵의 한 알(부르는 쪽이 한 알마다 높인다)과 멈춤 */
/* 결과 두구두구: 스네어 한 타(걸러 낸 잡음 + 짧은 몸통). 부르는 쪽이 점점 촘촘하고 크게, 한 타마다 조금씩 높게 친다 */
static const snd_note_t K_ROLL[] = { HISS(0, 45, PERC, 0, 2500.0f, 1800.0f, 0.55f, V0), HISS(0, 40, PERC, 0, 3000.0f, 2000.0f, 0.55f, V1),
                                     PING(0, 40, TRI, 210.0f, 150.0f, 0.45f, .fixed = 1), THUD(0, 30, PERC, 0, 900.0f, 500.0f, 0.30f) };

/* 1등 발표의 두구두구 한 타: 스네어. "두"(V0)는 몸통이 낮고 둥글게, "구"(V1)는 높고 밝게. 부르는 쪽이 번갈아 내며
 * 점점 촘촘하고 크고 높게 친다 */
static const snd_note_t K_CHAMP_ROLL[] = { HISS(0, 50, PERC, 0, 2200.0f, 1600.0f, 0.45f, V0), PING(0, 50, TRI, 180.0f, 130.0f, 0.50f, V0),
                                           THUD(0, 40, PERC, 0, 700.0f, 400.0f, 0.30f, V0),
                                           HISS(0, 40, PERC, 0, 3600.0f, 2600.0f, 0.55f, V1), PING(0, 40, TRI, 250.0f, 190.0f, 0.40f, V1) };

/* 도장: 쿵 하고 찍히고 그 도장의 성격대로 */
/* 판정 도장은 연속 판정마다 부르는 쪽이 음계를 한 단계씩 올리고(쿵은 그대로), 세 모양을 번갈아 낸다. 매번 나는 것은 짧고,
 * 5, 10, 20번째 같은 고비(세기 1, 2)에만 반짝임과 종과 메아리가 붙는다 */
#define STAMP_THUD PING(0, 70, SINE, 150.0f, 70.0f, 0.55f, .fixed = 1), THUD(0, 45, PERC, 0, 900.0f, 300.0f, 0.30f, .fixed = 1)
static const snd_note_t K_STAMP_GOOD[] = { STAMP_THUD, PING(25, 90, SQ25, E6, E6, 0.28f, .ratio2 = 1.335f, V0),
                                           PING(25, 70, SQ12, E6, E6, 0.30f, .ratio2 = 1.26f, V1),
                                           PING(25, 100, TRI, E6, E6, 0.34f, .ratio2 = 1.5f, V2) };
static const snd_note_t K_STAMP_PERFECT[] = { STAMP_THUD,
                                              N(25, 150, PULSE, PERC, 2, 0, C6, C6, 0.28f, .pw0 = 0.5f, .pw1 = 0.12f,
                                                .arp_ms = 25, .arp = { 4, 7, 12 }, V0),
                                              N(25, 130, SQ25, PERC, 2, 0, C6, C6, 0.28f, .arp_ms = 22, .arp = { 7, 12, 16 }, V1),
                                              N(25, 140, PULSE, PERC, 2, 0, C6, C6, 0.26f, .pw0 = 0.2f, .pw1 = 0.5f, .ratio2 = 1.5f,
                                                .vib_hz = 9.0f, .vib_dep = 0.01f, V2),
                                              HISS(25, 50, PERC, 1, 8000.0f, 8000.0f, 0.14f),
                                              /* 고비: 긴 분산 화음, 반짝임, 종과 메아리 */
                                              N(140, 220, PULSE, LINE, 2, 0, C7, C7, 0.24f, .pw0 = 0.5f, .pw1 = 0.1f,
                                                .arp_ms = 25, .arp = { 4, 7, 12 }, .lvl = 1),
                                              HISS(140, 220, PERC, 2, 8000.0f, 8000.0f, 0.20f, .lvl = 1),
                                              BELL(300, 400, C7, 2.0f, 1.5f, 0.22f, .echo_n = 1, .echo_ms = 110, .lvl = 1),
                                              BELL(300, 500, E7, 3.0f, 1.2f, 0.14f, .echo_n = 2, .echo_ms = 120, .lvl = 2),
                                              TONE(140, 520, TRI, C5, 0.30f, .lvl = 2, .fixed = 1) };
static const snd_note_t K_STAMP_CLOSE[] = { STAMP_THUD, PING(25, 60, SQ50, F5, F5, 0.22f, .vib_hz = 14.0f, .vib_dep = 0.02f),
                                            PING(90, 100, SQ50, B5, B5, 0.22f, .vib_hz = 14.0f, .vib_dep = 0.02f, V0),
                                            PING(90, 90, SQ25, A5, B5, 0.24f, .vib_hz = 18.0f, .vib_dep = 0.03f, V1) };



/* 연장전: 높고 낮은 두 음이 떨며 번갈아 */
static const snd_note_t K_OVERTIME[] = { TONE(0, 90, SQ50, A5, 0.26f), TONE(110, 90, SQ50, E6, 0.26f), TONE(220, 90, SQ50, A5, 0.26f),
                                         ADSR(330, 380, PULSE, E6, E6, 0.28f, 2, 60, 0.7f, 120, .pw0 = 0.5f, .pw1 = 0.15f,
                                              .vib_hz = 9.0f, .vib_dep = 0.015f),
                                         N(0, 710, PULSE, LINE, 3, 0, A3, A3, 0.30f, .pw0 = 0.3f, .pw1 = 0.1f),
                                         HISS(330, 90, PERC, 1, 6000.0f, 6000.0f, 0.22f) };
static const snd_note_t K_GATE_GO[] = { TONE(0, 100, SQ25, D6, 0.34f), TONE(120, 80, SQ25, D6, 0.34f),
                                        ADSR(220, 620, PULSE, G6, G6, 0.34f, 3, 80, 0.75f, 200, .pw0 = 0.25f, .pw1 = 0.1f,
                                             .ratio2 = 1.26f, .vib_hz = 6.0f, .vib_dep = 0.008f),
                                        TONE(0, 220, TRI, D4, 0.40f), TONE(220, 620, TRI, G3, 0.42f),
                                        THUD(220, 300, PERC, 1, 800.0f, 200.0f, 0.40f), HISS(220, 500, PERC, 2, 6000.0f, 6000.0f, 0.25f) };
static const snd_note_t K_GATE_FAIL[] = { TONE(0, 180, SQ50, C5, 0.24f, .vib_hz = 5.0f, .vib_dep = 0.01f), TONE(200, 180, SQ50, A4, 0.24f),
                                          TONE(400, 180, SQ50, F4, 0.24f),
                                          N(600, 500, SQ50, LINE, 3, 0, E4, D4, 0.24f, .vib_hz = 5.0f, .vib_dep = 0.02f),
                                          TONE(0, 1100, TRI, F3, 0.36f) };
static const snd_note_t K_RANK_ROW[] = { PING(0, 60, TRI, C6, C6, 0.40f), HISS(0, 25, PERC, 0, 5000.0f, 5000.0f, 0.25f),
                                         PING(0, 50, SQ12, C7, C7, 0.12f) };
static const snd_note_t K_RECORD[] = { N(0, 240, SQ25, LINE, 2, 0, E6, E6, 0.30f, .arp_ms = 40, .arp = { 3, 7, 12 }),
                                       BELL(240, 500, E7, 2.0f, 1.6f, 0.30f, .echo_n = 2, .echo_ms = 120),
                                       HISS(240, 200, PERC, 2, 8000.0f, 8000.0f, 0.20f), TONE(0, 600, TRI, E5, 0.25f) };
static const snd_note_t K_DISCONNECT[] = { N(0, 420, PULSE, LINE, 2, 0, 800.0f, 100.0f, 0.30f, .pw0 = 0.5f, .pw1 = 0.08f),
                                           HISS(0, 300, LINE, 5, 3000.0f, 1000.0f, 0.18f, .vib_hz = 11.0f) };
static const snd_note_t K_RECONNECT[] = { BELL(0, 200, C6, 2.0f, 1.2f, 0.34f), BELL(120, 320, G6, 2.0f, 1.2f, 0.34f) };
static const snd_note_t K_MUTE_ON[]  = { PING(0, 50, SQ12, G6, G6, 0.32f), PING(60, 70, SQ12, C6, C6, 0.32f) };
static const snd_note_t K_MUTE_OFF[] = { PING(0, 50, SQ12, C6, C6, 0.32f), PING(60, 70, SQ12, G6, G6, 0.32f) };

/* ================= 게임별 ================= */
/* 돌 피하기: 돌이 바닥에 쿵(부스러기가 다른 두 변형)과 피한 삑. 아슬하면 휙 스치고 반짝 */
/* 돌 피하기: 돌이 바닥에 쾅. 50~80Hz에서 빠르게 내려가는 몸통, 작은 스피커에서도 들리는 150~200Hz 배음, 타격 잡음,
 * 낮은 울림과 잔돌 구르는 소리. 세 변형은 돌의 무게가 다른 듯 높이와 길이가 다르다(0.4~0.6초) */
static const snd_note_t K_ROCK_LAND[] = {
    PING(0, 420, SINE, 80.0f, 42.0f, 0.95f, V0), PING(0, 520, SINE, 70.0f, 36.0f, 0.95f, V1), PING(0, 360, SINE, 88.0f, 48.0f, 0.95f, V2),
    PING(0, 220, TRI, 190.0f, 95.0f, 0.42f), N(0, 180, SQ50, PERC, 0, 0, 150.0f, 75.0f, 0.16f),
    THUD(0, 70, PERC, 0, 2400.0f, 600.0f, 0.60f), THUD(10, 480, PERC, 4, 260.0f, 90.0f, 0.55f),
    HISS(140, 25, PERC, 0, 3500.0f, 3500.0f, 0.14f, V0), HISS(230, 25, PERC, 0, 3000.0f, 3000.0f, 0.10f, V0),
    HISS(170, 25, PERC, 0, 4000.0f, 4000.0f, 0.12f, V1), HISS(300, 25, PERC, 0, 3200.0f, 3200.0f, 0.09f, V1),
    HISS(120, 25, PERC, 0, 3800.0f, 3800.0f, 0.13f, V2), HISS(200, 25, PERC, 0, 2800.0f, 2800.0f, 0.10f, V2),
    PING(30, 80, SQ25, E6, G6, 0.14f) };
static const snd_note_t K_ROCK_GRAZE[] = { N(0, 70, NOISE, LINE, 10, 0, 2000.0f, 6000.0f, 0.40f, .pan = 0.3f),
    PING(0, 420, SINE, 78.0f, 42.0f, 0.90f), PING(0, 220, TRI, 185.0f, 92.0f, 0.40f), THUD(0, 70, PERC, 0, 2400.0f, 600.0f, 0.55f),
    THUD(10, 420, PERC, 4, 260.0f, 90.0f, 0.50f), PING(40, 100, SQ12, B6, E7, 0.24f, .arp_ms = 20, .arp = { 5 }),
    HISS(60, 50, PERC, 0, 8000.0f, 8000.0f, 0.18f) };
/* 파리채 피하기: 바닥을 탁! 치고 피한 사람에게 작은 삑. 바로 옆이면 휙과 반짝. 맞으면 찰싹에 어질 */
/* 파리채 피하기: 넓고 납작한 것이 바닥을 철썩. 날카로운 타격 잡음, 200~400Hz의 짧은 몸통, 그물망이 떠는 짧은 울림(쇳소리
 * 변조), 앞머리에 아주 짧은 휙. 돌의 쾅보다 높고 날카롭고 짧다(0.3초). 세 변형은 세기와 파리채 크기가 다른 듯 */
static const snd_note_t K_SWAT_SLAM[] = {
    N(0, 25, NOISE, LINE, 20, 1, 5000.0f, 2500.0f, 0.30f),
    HISS(0, 50, PERC, 0, 3200.0f, 2200.0f, 0.85f), PING(0, 120, SQ50, 380.0f, 210.0f, 0.30f, V0),
    PING(0, 100, SQ50, 340.0f, 190.0f, 0.32f, V1), PING(0, 140, SQ50, 420.0f, 230.0f, 0.28f, V2),
    PING(0, 140, SINE, 160.0f, 90.0f, 0.55f), BELL(10, 260, 620.0f, 1.47f, 2.2f, 0.16f, .vib_hz = 22.0f, .vib_dep = 0.02f),
    THUD(0, 90, PERC, 0, 1600.0f, 400.0f, 0.40f), PING(90, 60, SQ25, G6, G6, 0.16f) };
static const snd_note_t K_SWAT_NEAR[] = { N(0, 90, NOISE, LINE, 20, 0, 900.0f, 5000.0f, 0.45f, .pan = 0.4f),
    HISS(30, 50, PERC, 0, 3200.0f, 2200.0f, 0.75f), PING(30, 120, SQ50, 380.0f, 210.0f, 0.28f), PING(30, 140, SINE, 160.0f, 90.0f, 0.50f),
    BELL(40, 240, 620.0f, 1.47f, 2.0f, 0.14f), PING(110, 120, SQ12, B6, E7, 0.24f, .arp_ms = 25, .arp = { 4, 7 }) };
/* 파리채에 맞음: 철썩에 더해 낮은 퍽과 어질한 떨림(맞은 것이 분명히 다르게) */
static const snd_note_t K_SWAT_SMACK[] = { HISS(0, 60, PERC, 0, 2600.0f, 1800.0f, 0.85f), PING(0, 120, SQ50, 360.0f, 200.0f, 0.30f),
    THUD(0, 160, PERC, 0, 1800.0f, 300.0f, 0.55f), PING(0, 200, SQ25, 200.0f, 70.0f, 0.40f),
    N(70, 300, TRI, LINE, 5, 0, 650.0f, 330.0f, 0.32f, .vib_hz = 16.0f, .vib_dep = 0.06f) };
/* 음식 골라 먹기: 냠(두 변형, 연속이면 부르는 쪽이 음을 올린다)과 탑이 쌓이는 톡. 연속 보너스면 반짝 */
static const snd_note_t K_FOOD_YUM[] = { THUD(0, 25, PERC, 0, 1200.0f, 800.0f, 0.35f), PING(0, 45, SQ25, C6, E6, 0.34f),
                                         PING(55, 70, SQ25, G6, G6, 0.32f, V0), PING(55, 70, SQ25, A6, A6, 0.32f, V1),
                                         PING(110, 35, TRI, 900.0f, 850.0f, 0.45f), HISS(110, 20, PERC, 0, 4000.0f, 4000.0f, 0.15f),
                                         N(120, 120, SQ12, PERC, 1, 0, C7, C7, 0.18f, .lvl = 1, .arp_ms = 20, .arp = { 4, 7 }) };
static const snd_note_t K_FOOD_YUCK[] = { N(0, 260, SQ50, LINE, 5, 0, 300.0f, 140.0f, 0.24f, .vib_hz = 12.0f, .vib_dep = 0.07f),
                                          THUD(0, 200, LINE, 10, 600.0f, 300.0f, 0.35f),
                                          THUD(160, 260, PERC, 2, 500.0f, 100.0f, 0.45f), HISS(170, 40, PERC, 0, 3000.0f, 3000.0f, 0.15f),
                                          HISS(240, 40, PERC, 0, 2500.0f, 2500.0f, 0.12f) };
static const snd_note_t K_FOOD_SKIP[] = { N(0, 80, NOISE, LINE, 20, 0, 1200.0f, 4500.0f, 0.40f), PING(30, 60, TRI, 900.0f, 1400.0f, 0.30f) };
/* 플래핑 플라이: 종이 딩(연속 통과면 부르는 쪽이 음을 올린다). 부딪히면 쿵과 깃털 */
static const snd_note_t K_FLAP_PASS[] = { BELL(0, 240, C6, 2.0f, 1.3f, 0.38f), PING(0, 30, SQ25, C7, C7, 0.20f),
                                          PING(0, 160, TRI, C5, C5, 0.20f, .lvl = 1, .ratio2 = 1.5f) };
static const snd_note_t K_FLAP_CRASH[] = { THUD(0, 140, PERC, 1, 500.0f, 100.0f, 0.65f), PING(0, 160, SINE, 140.0f, 50.0f, 0.60f),
                                           HISS(60, 30, PERC, 0, 5000.0f, 5000.0f, 0.25f), HISS(100, 30, PERC, 0, 4000.0f, 4000.0f, 0.22f),
                                           HISS(140, 30, PERC, 0, 4500.0f, 4500.0f, 0.18f),
                                           N(40, 220, SQ25, LINE, 3, 0, 600.0f, 250.0f, 0.18f, .vib_hz = 12.0f, .vib_dep = 0.04f) };
/* 거미줄 탈출: 올라갈 때 줄을 튕기는 작은 음(높이에 따라 오른다), 걸리면 끈적하게 늘어지는 소리, 도착하면 분산 화음 */
static const snd_note_t K_WEB_CLIMB[] = { PING(0, 50, TRI, A5, A5, 0.40f), PING(0, 30, SQ12, A6, A6, 0.12f) };
static const snd_note_t K_WEB_STUCK[] = { N(0, 280, TRI, LINE, 5, 0, 520.0f, 200.0f, 0.42f, .vib_hz = 24.0f, .vib_dep = 0.08f),
                                          THUD(0, 200, LINE, 20, 300.0f, 200.0f, 0.35f),
                                          N(0, 240, SQ12, LINE, 5, 0, 900.0f, 300.0f, 0.12f) };
static const snd_note_t K_WEB_GOAL[] = { N(0, 280, PULSE, LINE, 2, 0, C6, C6, 0.32f, .pw0 = 0.5f, .pw1 = 0.12f, .arp_ms = 35, .arp = { 4, 7, 12 }),
                                         ADSR(280, 460, SQ25, C7, C7, 0.30f, 2, 80, 0.6f, 150, .ratio2 = 0.7937f),
                                         TONE(0, 740, TRI, C4, 0.38f), BELL(280, 500, G6, 2.0f, 1.4f, 0.20f, .echo_n = 1, .echo_ms = 120) };
/* 초파리 추격: 물림(덥석 두 번), 판정(빠져나감, 물렸음) */
static const snd_note_t K_RUN_BITTEN[] = { HISS(0, 30, PERC, 0, 2500.0f, 2500.0f, 0.60f), PING(0, 150, SQ50, 600.0f, 120.0f, 0.26f),
                                           HISS(120, 30, PERC, 0, 2500.0f, 2500.0f, 0.55f), PING(120, 160, SINE, 160.0f, 60.0f, 0.65f),
                                           THUD(120, 120, PERC, 0, 700.0f, 200.0f, 0.40f) };
/* 초파리 추격: 무는 콱(짧게 깨무는 소리와 낮은 툭, 뒤에 작은 아삭) */
static const snd_note_t K_RUN_CHOMP[] = { HISS(0, 22, PERC, 0, 3800.0f, 2600.0f, 0.70f), THUD(0, 70, PERC, 0, 900.0f, 250.0f, 0.55f),
                                          PING(5, 60, SQ25, 320.0f, 95.0f, 0.30f), HISS(45, 18, PERC, 0, 5200.0f, 4200.0f, 0.35f) };
static const snd_note_t K_CHASE_SAFE[] = { TONE(0, 50, SQ25, C6, 0.34f), TONE(60, 50, SQ25, D6, 0.34f), TONE(120, 50, SQ25, E6, 0.34f),
                                           TONE(180, 60, SQ25, G6, 0.34f), BELL(250, 520, E7, 2.0f, 1.5f, 0.30f),
                                           PING(250, 400, SQ25, C7, C7, 0.20f, .ratio2 = 0.7937f), TONE(0, 700, TRI, C4, 0.38f) };
static const snd_note_t K_CHASE_CAUGHT[] = { TONE(0, 120, SQ25, G5, 0.30f), TONE(130, 120, SQ25, E5, 0.30f), TONE(260, 120, SQ25, C5, 0.30f),
                                             N(390, 420, SQ25, LINE, 3, 0, FS4, F4, 0.30f, .vib_hz = 6.0f, .vib_dep = 0.02f),
                                             TONE(0, 810, TRI, C3, 0.38f) };

/* ================= 조작(0.15초 안, 작게) ================= */
static const snd_note_t K_STEP[]  = { THUD(0, 28, PERC, 0, 900.0f, 600.0f, 0.60f, V0), PING(0, 22, TRI, 230.0f, 180.0f, 0.30f, V0),
                                      THUD(0, 28, PERC, 0, 800.0f, 520.0f, 0.60f, V1), PING(0, 22, TRI, 205.0f, 160.0f, 0.30f, V1) };
static const snd_note_t K_WING[]  = { N(0, 75, NOISE, LINE, 10, 0, 600.0f, 2600.0f, 0.60f, V0), N(0, 65, NOISE, LINE, 8, 0, 800.0f, 3200.0f, 0.60f, V1),
                                      PING(0, 45, TRI, 300.0f, 520.0f, 0.25f),
                                      HISS(30, 25, PERC, 0, 5000.0f, 5000.0f, 0.15f) };
/* 보트: 노가 물에 들어가는 "첨"(짧은 저음 퍽 + 확 터지는 걸러 낸 잡음)과 물을 밀고 빠지는 "벙"(아래로 쓸려 사라지는
 * 잡음과 물방울 몇 개). 0.3초. 세 변형은 물방울의 자리와 높이가 다르다. 왼쪽 노와 오른쪽 노는 부르는 쪽이 높이를 달리한다 */
static const snd_note_t K_OAR[] = {
    PING(0, 70, SINE, 160.0f, 80.0f, 0.65f), THUD(0, 60, PERC, 0, 2600.0f, 1200.0f, 0.70f), HISS(0, 50, PERC, 0, 4500.0f, 3000.0f, 0.35f),
    THUD(50, 240, LINE, 20, 1800.0f, 300.0f, 0.55f),
    PING(110, 30, SINE, 900.0f, 1500.0f, 0.22f, V0), PING(190, 25, SINE, 1200.0f, 1900.0f, 0.18f, V0),
    PING(130, 30, SINE, 1000.0f, 1700.0f, 0.22f, V1), PING(230, 25, SINE, 1400.0f, 2100.0f, 0.16f, V1),
    PING(90, 30, SINE, 800.0f, 1300.0f, 0.22f, V2), PING(160, 25, SINE, 1100.0f, 1800.0f, 0.18f, V2), PING(250, 25, SINE, 1600.0f, 2300.0f, 0.12f, V2) };
/* 보트: 헛저음. 철퍽하고 둔하게(높은 쪽이 없는 잡음, 물방울 없음) */
static const snd_note_t K_OAR_MISS[] = { PING(0, 90, SINE, 120.0f, 70.0f, 0.60f), THUD(0, 160, PERC, 2, 700.0f, 250.0f, 0.70f),
                                         PING(0, 60, SQ50, 140.0f, 110.0f, 0.18f) };
static const snd_note_t K_SPLASH[] = { HISS(0, 130, PERC, 3, 3000.0f, 3000.0f, 0.55f), THUD(0, 110, PERC, 2, 1500.0f, 700.0f, 0.50f),
                                       PING(40, 25, SINE, 1200.0f, 1800.0f, 0.25f), PING(85, 25, SINE, 1500.0f, 2200.0f, 0.22f) };
static const snd_note_t K_FRUIT[] = { N(0, 60, NOISE, LINE, 15, 0, 1000.0f, 4000.0f, 0.40f), PING(30, 80, TRI, 600.0f, 1200.0f, 0.35f) };
static const snd_note_t K_JUMP[]  = { N(0, 100, PULSE, PERC, 2, 0, 300.0f, 760.0f, 0.36f, .pw0 = 0.5f, .pw1 = 0.15f),
                                      N(0, 60, NOISE, LINE, 10, 0, 800.0f, 3000.0f, 0.25f) };
static const snd_note_t K_SLIDE[] = { N(0, 140, NOISE, LINE, 8, 0, 1400.0f, 600.0f, 0.60f), PING(0, 60, TRI, 260.0f, 200.0f, 0.20f) };
static const snd_note_t K_LANE[]  = { N(0, 70, NOISE, LINE, 15, 0, 1500.0f, 3800.0f, 0.50f), PING(0, 40, TRI, 500.0f, 650.0f, 0.18f) };
static const snd_note_t K_WEB_STEP[] = { PING(0, 35, TRI, 700.0f, 660.0f, 0.42f, V0), PING(0, 35, TRI, 790.0f, 740.0f, 0.42f, V1),
                                         PING(0, 22, SQ12, 1400.0f, 1350.0f, 0.12f) };
static const snd_note_t K_BOSS_STEP[] = { THUD(0, 45, PERC, 0, 500.0f, 350.0f, 0.60f, V0), PING(0, 50, SINE, 120.0f, 80.0f, 0.45f, V0),
                                          THUD(0, 45, PERC, 0, 450.0f, 300.0f, 0.60f, V1), PING(0, 50, SINE, 110.0f, 72.0f, 0.45f, V1) };
static const snd_note_t K_BOSS_JUMP[] = { N(0, 90, NOISE, LINE, 10, 0, 400.0f, 1700.0f, 0.50f), PING(0, 80, TRI, 200.0f, 420.0f, 0.30f) };
static const snd_note_t K_BOSS_LAND[] = { PING(0, 90, SINE, 140.0f, 60.0f, 0.70f), THUD(0, 60, PERC, 0, 600.0f, 300.0f, 0.50f) };
static const snd_note_t K_WEAPON[] = { PING(0, 12, SQ12, 2000.0f, 2000.0f, 0.35f), HISS(0, 10, PERC, 0, 5000.0f, 5000.0f, 0.35f),
                                       PING(50, 15, SQ12, 1400.0f, 1400.0f, 0.35f), HISS(50, 12, PERC, 0, 4000.0f, 4000.0f, 0.35f),
                                       PING(50, 50, TRI, 700.0f, 700.0f, 0.20f) };
static const snd_note_t K_SNEAK_ON[]  = { PING(0, 90, TRI, 900.0f, 600.0f, 0.40f, .ratio2 = 1.19f) };
static const snd_note_t K_SNEAK_OFF[] = { PING(0, 90, TRI, 600.0f, 900.0f, 0.40f, .ratio2 = 1.19f) };
static const snd_note_t K_BAIT[] = { PING(0, 60, SINE, 400.0f, 250.0f, 0.50f), THUD(0, 30, PERC, 0, 800.0f, 800.0f, 0.30f),
                                     PING(70, 35, TRI, 700.0f, 700.0f, 0.30f) };

/* ================= 보스전 ================= */
/* 휙: 걸러 낸 잡음 셋이 오른쪽에서 왼쪽으로 지나간다(파리채가 오른쪽에서 왼쪽으로 크게 휘둘린다) */
static const snd_note_t K_SWING[] = { N(0, 110, NOISE, LINE, 40, 0, 400.0f, 2500.0f, 0.42f, .pan = 0.7f),
                                      N(40, 110, NOISE, LINE, 40, 0, 1000.0f, 3500.0f, 0.50f, .pan = 0.0f),
                                      N(80, 110, NOISE, LINE, 30, 0, 1800.0f, 4500.0f, 0.40f, .pan = -0.7f) };
static const snd_note_t K_SWAT[]  = { HISS(0, 60, PERC, 0, 2500.0f, 2500.0f, 0.80f), PING(0, 45, SQ50, 420.0f, 160.0f, 0.35f),
                                      THUD(0, 90, PERC, 0, 2000.0f, 600.0f, 0.40f), BELL(0, 200, 900.0f, 1.41f, 2.0f, 0.15f, .lvl = 1) };
static const snd_note_t K_SPRAY[] = { HISS(0, 380, LINE, 25, 4000.0f, 4000.0f, 0.50f), HISS(0, 380, LINE, 25, 7000.0f, 7000.0f, 0.18f, .vib_hz = 9.0f) };
static const snd_note_t K_TRAP[]  = { N(0, 160, SQ12, LINE, 5, 0, 300.0f, 900.0f, 0.35f), N(0, 120, NOISE, LINE, 5, 0, 1000.0f, 3000.0f, 0.25f) };
static const snd_note_t K_STUCK[] = { PING(0, 220, TRI, 420.0f, 140.0f, 0.55f, .vib_hz = 20.0f, .vib_dep = 0.05f),
                                      THUD(0, 180, PERC, 1, 700.0f, 200.0f, 0.50f) };
static const snd_note_t K_HURT[]  = { THUD(0, 180, PERC, 1, 1200.0f, 300.0f, 0.70f), PING(0, 220, SQ25, 140.0f, 60.0f, 0.45f),
                                      HISS(0, 30, PERC, 0, 4000.0f, 4000.0f, 0.30f) };
static const snd_note_t K_CHARGE[] = { TONE(0, 70, SQ50, C6, 0.30f), TONE(110, 70, SQ50, G5, 0.30f), TONE(220, 70, SQ50, C6, 0.30f),
                                       N(0, 290, PULSE, LINE, 3, 0, C4, C4, 0.25f, .pw0 = 0.4f, .pw1 = 0.1f) };
static const snd_note_t K_BLOCK[] = { PING(0, 90, SQ25, 1200.0f, 1200.0f, 0.28f), PING(0, 90, SQ25, 1690.0f, 1690.0f, 0.23f),
                                      HISS(0, 40, PERC, 0, 3000.0f, 3000.0f, 0.40f), BELL(0, 300, 1200.0f, 1.41f, 2.5f, 0.22f) };
/* 격파: 결정타 정지(0.4초) 뒤 화면이 하얘질 때 쾅, 이어서 팡파르 */
/* 초파리 격파(승패를 받은 때가 0). 화면(boss_view_die와 ui/fx_big.h의 격파 연출): 0~400 결정타 정지, 400 하얀 번쩍과 움찔,
 * 500~1000 뛰어올라 반 바퀴 뒤집힘(꼭대기 750), 1000 등으로 착지, 1450~1700 다리를 오므리며 바르르.
 * 소리: 정지 동안 숨죽인 낮은 울림, 번쩍에 짧은 타격, 뒤집히는 동안 "부우우웅~"(빠르게 떠는 굵은 버즈가 꼭대기까지 오르고
 * 힘이 빠져 휘청휘청 내려감), 착지에 이 게임에서 가장 큰 "쾅!"(아주 낮은 몸통, 타격 잡음, 1초쯤의 울림), 바르르 두 번,
 * 그 뒤 "K.O.!" 목소리(ui/snd_cue.c가 1800에)와 겹치지 않게 2350부터 승리 팡파르.
 * 모든 음은 출력 지연(SND_OUT_LAT_MS 60)만큼 앞당겨 둔다 */
static const snd_note_t K_KO[]    = {
    ADSR(0, 340, SINE, 55.0f, 52.0f, 0.30f, 80, 60, 0.8f, 120), THUD(0, 340, LINE, 120, 200.0f, 160.0f, 0.12f),
    HISS(340, 60, PERC, 0, 6000.0f, 4000.0f, 0.55f), PING(340, 120, SINE, 140.0f, 70.0f, 0.55f),
    N(440, 250, PULSE, LINE, 30, 0, 90.0f, 190.0f, 0.34f, .pw0 = 0.2f, .pw1 = 0.12f, .vib_hz = 26.0f, .vib_dep = 0.05f),
    N(690, 250, PULSE, LINE, 5, 0, 190.0f, 60.0f, 0.34f, .pw0 = 0.12f, .pw1 = 0.3f, .vib_hz = 7.0f, .vib_dep = 0.09f),
    N(440, 500, NOISE, LINE, 60, 0, 300.0f, 900.0f, 0.18f, .vib_hz = 26.0f),
    PING(940, 950, SINE, 62.0f, 26.0f, 0.95f, .fixed = 1), PING(940, 420, TRI, 150.0f, 55.0f, 0.45f, .fixed = 1),
    HISS(940, 90, PERC, 0, 3000.0f, 1200.0f, 0.75f), THUD(940, 950, PERC, 3, 420.0f, 70.0f, 0.70f),
    N(940, 1000, NOISE, PERC, 2, 1, 5000.0f, 5000.0f, 0.40f), BELL(940, 900, 98.0f, 1.41f, 2.5f, 0.20f),
    N(1390, 100, PULSE, LINE, 10, 0, 130.0f, 110.0f, 0.12f, .pw0 = 0.2f, .pw1 = 0.2f, .vib_hz = 30.0f, .vib_dep = 0.06f),
    N(1520, 90, PULSE, LINE, 10, 0, 120.0f, 100.0f, 0.08f, .pw0 = 0.2f, .pw1 = 0.2f, .vib_hz = 30.0f, .vib_dep = 0.06f),
    TONE(2340, 90, SQ25, G5, 0.34f), TONE(2440, 90, SQ25, C6, 0.34f), TONE(2540, 90, SQ25, E6, 0.34f), TONE(2640, 90, SQ25, G6, 0.34f),
    ADSR(2740, 700, PULSE, C7, C7, 0.32f, 3, 80, 0.7f, 200, .pw0 = 0.25f, .pw1 = 0.1f, .ratio2 = 0.7937f, .vib_hz = 6.0f, .vib_dep = 0.008f),
    TONE(2740, 700, TRI, C4, 0.40f), HISS(2740, 200, PERC, 1, 7000.0f, 7000.0f, 0.22f) };
static const snd_note_t K_DEFEAT[] = { TONE(0, 250, SQ12, G4, 0.35f), TONE(0, 250, TRI, G3, 0.40f), TONE(280, 250, SQ12, E4, 0.35f),
                                       TONE(280, 250, TRI, E4 / 2.0f, 0.40f),
                                       N(560, 700, SQ12, LINE, 3, 0, C4, B3, 0.35f, .vib_hz = 5.0f, .vib_dep = 0.015f),
                                       N(560, 700, TRI, LINE, 3, 0, C3, C3 * 0.94f, 0.40f) };
/* 등장 컷의 경고: 두 높이를 오가는 사이렌과 낮게 깔리는 울림 */
static const snd_note_t K_WARNING[] = { TONE(0, 150, SQ50, A5, 0.24f), TONE(170, 150, SQ50, E5, 0.24f),
                                        TONE(340, 150, SQ50, A5, 0.24f), TONE(510, 150, SQ50, E5, 0.24f),
                                        TONE(680, 150, SQ50, A5, 0.24f), TONE(850, 150, SQ50, E5, 0.24f),
                                        ADSR(0, 1000, PULSE, 110.0f, 110.0f, 0.34f, 40, 100, 0.8f, 200, .pw0 = 0.5f, .pw1 = 0.2f,
                                             .vib_hz = 5.0f, .vib_dep = 0.01f) };
static const snd_note_t K_FLY_PAIN[] = { PING(0, 90, SQ25, 1400.0f, 900.0f, 0.30f, .vib_hz = 25.0f, .vib_dep = 0.04f),
                                         HISS(0, 30, PERC, 0, 5000.0f, 5000.0f, 0.20f),
                                         PING(60, 120, SQ12, 1100.0f, 600.0f, 0.20f, .lvl = 1, .vib_hz = 30.0f, .vib_dep = 0.08f) };
static const snd_note_t K_FLY_EAT[] = { THUD(0, 30, PERC, 0, 1000.0f, 700.0f, 0.45f), PING(0, 40, TRI, 320.0f, 260.0f, 0.30f),
                                        THUD(110, 30, PERC, 0, 1100.0f, 700.0f, 0.45f), PING(110, 40, TRI, 340.0f, 270.0f, 0.30f),
                                        THUD(220, 30, PERC, 0, 950.0f, 650.0f, 0.40f), PING(220, 40, TRI, 300.0f, 240.0f, 0.28f) };
static const snd_note_t K_WAVE_WARN[] = { N(0, 380, PULSE, LINE, 60, 0, 150.0f, 320.0f, 0.36f, .pw0 = 0.2f, .pw1 = 0.4f,
                                             .vib_hz = 30.0f, .vib_dep = 0.05f),
                                          N(0, 380, NOISE, LINE, 80, 0, 300.0f, 1500.0f, 0.30f) };
static const snd_note_t K_PUSHED[] = { THUD(0, 220, PERC, 5, 1200.0f, 300.0f, 0.60f), PING(0, 200, SINE, 110.0f, 55.0f, 0.55f),
                                       N(0, 160, NOISE, LINE, 20, 0, 800.0f, 2500.0f, 0.25f) };
static const snd_note_t K_UNSTUCK[] = { PING(0, 55, SINE, 300.0f, 950.0f, 0.55f), HISS(30, 30, PERC, 0, 5000.0f, 5000.0f, 0.25f) };
static const snd_note_t K_HP_LOW[] = { PING(0, 100, SINE, 75.0f, 55.0f, 0.85f), PING(170, 110, SINE, 70.0f, 50.0f, 0.75f),
                                       PING(0, 60, TRI, 150.0f, 110.0f, 0.25f) };
static const snd_note_t K_DOWNED[] = { N(0, 520, SQ25, LINE, 3, 0, E5, E3, 0.30f, .vib_hz = 8.0f, .vib_dep = 0.02f),
                                       N(0, 520, TRI, LINE, 3, 0, E4, E3 / 2.0f, 0.38f),
                                       PING(480, 200, SINE, 120.0f, 45.0f, 0.70f), THUD(480, 160, PERC, 1, 600.0f, 150.0f, 0.45f) };
static const snd_note_t K_FINISH[] = { BELL(0, 420, E7, 1.41f, 4.0f, 0.32f), HISS(0, 30, PERC, 0, 8000.0f, 8000.0f, 0.35f),
                                       PING(0, 300, SINE, E6, E6, 0.15f) };

#define KIND(id, name, notes, grp, cat, nvar, jit) \
    [id] = { #id, name, notes, (int)(sizeof notes / sizeof notes[0]), SND_G_##grp, SND_CAT_##cat, nvar, jit }
static const struct {
    const char *id, *name;
    const snd_note_t *notes;
    int n, group, cat, nvar;
    float jit;                       /* 높이를 무작위로 흔드는 폭(0.03이면 ±3%) */
} KINDS[SND_N] = {
    KIND(SND_MENU, "메뉴 옮김", K_MENU, COMMON, UI, 2, 0.0f),
    KIND(SND_SELECT, "고름, 준비", K_SELECT, COMMON, UI, 1, 0.0f),
    KIND(SND_COUNT, "카운트다운", K_COUNT, COMMON, EVT, 1, 0.0f),
    KIND(SND_GO, "시작", K_GO, COMMON, RES, 1, 0.0f),
    KIND(SND_CLOCK, "마지막 10초 째깍", K_CLOCK, COMMON, EVT, 2, 0.0f),
    KIND(SND_CLOCK_HI, "마지막 3초 째깍", K_CLOCK_HI, COMMON, EVT, 1, 0.0f),
    KIND(SND_TIMEUP, "시간 끝", K_TIMEUP, COMMON, RES, 1, 0.0f),
    KIND(SND_GAIN, "점수", K_GAIN, COMMON, EVT, 2, 0.01f),
    KIND(SND_LOSS, "실수", K_LOSS, COMMON, EVT, 2, 0.05f),
    KIND(SND_OUT, "탈락", K_OUT, COMMON, RES, 1, 0.0f),
    KIND(SND_REVIVE, "되살아남", K_REVIVE, COMMON, RES, 1, 0.0f),
    KIND(SND_COMBO3, "3콤보", K_C3, COMMON, EVT, 1, 0.0f),
    KIND(SND_COMBO5, "5콤보", K_C5, COMMON, EVT, 1, 0.0f),
    KIND(SND_COMBO10, "10콤보", K_C10, COMMON, RES, 1, 0.0f),
    KIND(SND_COMBO20, "20콤보", K_C20, COMMON, RES, 1, 0.0f),
    KIND(SND_COMBO30, "30콤보", K_C30, COMMON, RES, 1, 0.0f),
    KIND(SND_FEVER, "피버", K_FEVER, COMMON, RES, 1, 0.0f),
    KIND(SND_FLY_GAIN, "초파리 칸의 점수", K_FLY_GAIN, COMMON, EVT, 2, 0.04f),
    KIND(SND_FLIP, "역전", K_FLIP, COMMON, EVT, 1, 0.0f),
    KIND(SND_WIN, "판정: 이김", K_WIN, COMMON, RES, 1, 0.0f),
    KIND(SND_LOSE, "판정: 짐", K_LOSE, COMMON, RES, 1, 0.0f),
    KIND(SND_PASS, "판정: 비겨서 통과", K_PASS, COMMON, RES, 1, 0.0f),
    KIND(SND_BONUS, "보너스 한 줄", K_BONUS, COMMON, EVT, 1, 0.0f),
    KIND(SND_AWARD, "숨은 보너스", K_AWARD, COMMON, RES, 1, 0.0f),
    KIND(SND_DRUM, "1등 발표의 북", K_DRUM, COMMON, EVT, 1, 0.04f),
    KIND(SND_CRASH, "1등 발표의 쾅", K_CRASH, COMMON, RES, 1, 0.0f),
    KIND(SND_CHAMP, "우승 팡파르", K_CHAMP, COMMON, RES, 1, 0.0f),
    KIND(SND_CARD_IN, "규칙 카드 뜸", K_CARD_IN, COMMON, UI, 1, 0.02f),
    KIND(SND_CARD_OUT, "규칙 카드 넘어감", K_CARD_OUT, COMMON, UI, 1, 0.05f),
    KIND(SND_WIPE, "화면 쓸림", K_WIPE, COMMON, UI, 1, 0.06f),
    KIND(SND_JOIN, "로비: 들어옴", K_JOIN, COMMON, UI, 1, 0.0f),
    KIND(SND_READY, "다른 사람 준비", K_READY, COMMON, UI, 1, 0.0f),
    KIND(SND_ROLL, "결과 두구두구", K_ROLL, COMMON, EVT, 2, 0.03f),
    KIND(SND_CHAMP_ROLL, "1등 발표 두구두구", K_CHAMP_ROLL, COMMON, EVT, 2, 0.02f),
    KIND(SND_STAMP_GOOD, "도장: 좋아", K_STAMP_GOOD, COMMON, EVT, 3, 0.01f),
    KIND(SND_STAMP_PERFECT, "도장: PERFECT", K_STAMP_PERFECT, COMMON, EVT, 3, 0.01f),
    KIND(SND_STAMP_CLOSE, "도장: 아슬, 접전", K_STAMP_CLOSE, COMMON, EVT, 2, 0.02f),
    KIND(SND_OVERTIME, "연장전", K_OVERTIME, COMMON, ALERT, 1, 0.0f),
    KIND(SND_GATE_GO, "보스전 진출", K_GATE_GO, COMMON, RES, 1, 0.0f),
    KIND(SND_GATE_FAIL, "보스전 실패", K_GATE_FAIL, COMMON, RES, 1, 0.0f),
    KIND(SND_RANK_ROW, "랭킹 한 줄", K_RANK_ROW, COMMON, UI, 1, 0.0f),
    KIND(SND_RECORD, "새 기록", K_RECORD, COMMON, RES, 1, 0.0f),
    KIND(SND_DISCONNECT, "접속 끊김", K_DISCONNECT, COMMON, ALERT, 1, 0.0f),
    KIND(SND_RECONNECT, "다시 붙음", K_RECONNECT, COMMON, EVT, 1, 0.0f),
    KIND(SND_MUTE_ON, "음소거 켬", K_MUTE_ON, COMMON, UI, 1, 0.0f),
    KIND(SND_MUTE_OFF, "음소거 끔", K_MUTE_OFF, COMMON, UI, 1, 0.0f),

    KIND(SND_ROCK_LAND, "돌 피하기: 돌이 쾅", K_ROCK_LAND, GAME, RES, 3, 0.06f),
    KIND(SND_ROCK_GRAZE, "돌 피하기: 아슬하게 스침", K_ROCK_GRAZE, GAME, RES, 1, 0.05f),
    KIND(SND_SWAT_SLAM, "파리채 피하기: 철썩 피함", K_SWAT_SLAM, GAME, RES, 3, 0.05f),
    KIND(SND_SWAT_NEAR, "파리채 피하기: 바로 옆에서 휙", K_SWAT_NEAR, GAME, RES, 1, 0.05f),
    KIND(SND_SWAT_SMACK, "파리채 피하기: 맞음", K_SWAT_SMACK, GAME, RES, 1, 0.05f),
    KIND(SND_FOOD_YUM, "음식 골라 먹기: 냠", K_FOOD_YUM, GAME, EVT, 2, 0.01f),
    KIND(SND_FOOD_YUCK, "음식 골라 먹기: 웩", K_FOOD_YUCK, GAME, EVT, 1, 0.05f),
    KIND(SND_FOOD_SKIP, "음식 골라 먹기: 피함", K_FOOD_SKIP, GAME, EVT, 1, 0.06f),
    KIND(SND_FLAP_PASS, "플래핑 플라이: 통과 딩", K_FLAP_PASS, GAME, EVT, 1, 0.0f),
    KIND(SND_FLAP_CRASH, "플래핑 플라이: 부딪힘", K_FLAP_CRASH, GAME, EVT, 1, 0.06f),
    KIND(SND_WEB_CLIMB, "거미줄 탈출: 올라감", K_WEB_CLIMB, GAME, EVT, 1, 0.0f),
    KIND(SND_WEB_STUCK, "거미줄 탈출: 걸림", K_WEB_STUCK, GAME, EVT, 1, 0.05f),
    KIND(SND_WEB_GOAL, "거미줄 탈출: 도착", K_WEB_GOAL, GAME, RES, 1, 0.0f),
    KIND(SND_RUN_BITTEN, "초파리 추격: 물림", K_RUN_BITTEN, GAME, RES, 1, 0.04f),
    KIND(SND_RUN_CHOMP, "초파리 추격: 무는 콱", K_RUN_CHOMP, GAME, EVT, 1, 0.05f),
    KIND(SND_CHASE_SAFE, "추격 판정: 빠져나감", K_CHASE_SAFE, GAME, RES, 1, 0.0f),
    KIND(SND_CHASE_CAUGHT, "추격 판정: 물렸음", K_CHASE_CAUGHT, GAME, RES, 1, 0.0f),

    KIND(SND_STEP, "발소리", K_STEP, CTRL, ACT, 2, 0.08f),
    KIND(SND_WING, "날갯짓", K_WING, CTRL, ACT, 2, 0.08f),
    KIND(SND_OAR, "노 젓기 첨벙", K_OAR, CTRL, EVT, 3, 0.04f),
    KIND(SND_OAR_MISS, "노 헛저음 철퍽", K_OAR_MISS, CTRL, EVT, 2, 0.06f),
    KIND(SND_SPLASH, "물 튀김", K_SPLASH, CTRL, ACT, 1, 0.06f),
    KIND(SND_FRUIT, "열매 던짐", K_FRUIT, CTRL, ACT, 1, 0.05f),
    KIND(SND_JUMP, "점프", K_JUMP, CTRL, ACT, 1, 0.04f),
    KIND(SND_SLIDE, "슬라이드", K_SLIDE, CTRL, ACT, 1, 0.06f),
    KIND(SND_LANE, "차선 바꾸기", K_LANE, CTRL, ACT, 1, 0.06f),
    KIND(SND_WEB_STEP, "거미줄 한 걸음", K_WEB_STEP, CTRL, ACT, 2, 0.05f),
    KIND(SND_BOSS_STEP, "보스전 발소리", K_BOSS_STEP, CTRL, ACT, 2, 0.08f),
    KIND(SND_BOSS_JUMP, "보스전 뛰어오름", K_BOSS_JUMP, CTRL, ACT, 1, 0.05f),
    KIND(SND_BOSS_LAND, "보스전 내려섬", K_BOSS_LAND, CTRL, ACT, 1, 0.06f),
    KIND(SND_WEAPON, "무기 바꾸기", K_WEAPON, CTRL, ACT, 1, 0.03f),
    KIND(SND_SNEAK_ON, "살금살금 켬", K_SNEAK_ON, CTRL, ACT, 1, 0.0f),
    KIND(SND_SNEAK_OFF, "살금살금 끔", K_SNEAK_OFF, CTRL, ACT, 1, 0.0f),
    KIND(SND_BAIT, "먹이 놓기", K_BAIT, CTRL, ACT, 1, 0.05f),

    KIND(SND_SWING, "파리채 휘두름", K_SWING, BOSS, EVT, 1, 0.06f),
    KIND(SND_SWAT, "파리채 맞힘", K_SWAT, BOSS, EVT, 1, 0.05f),
    KIND(SND_SPRAY, "스프레이", K_SPRAY, BOSS, EVT, 1, 0.05f),
    KIND(SND_TRAP, "끈끈이 던짐", K_TRAP, BOSS, EVT, 1, 0.05f),
    KIND(SND_STUCK, "끈끈이에 붙음", K_STUCK, BOSS, EVT, 1, 0.04f),
    KIND(SND_HURT, "내가 맞음", K_HURT, BOSS, ALERT, 1, 0.05f),
    KIND(SND_CHARGE, "돌진 예고", K_CHARGE, BOSS, ALERT, 1, 0.0f),
    KIND(SND_BLOCK, "돌진 막음", K_BLOCK, BOSS, EVT, 1, 0.03f),
    KIND(SND_KO, "초파리 격파", K_KO, BOSS, RES, 1, 0.0f),
    KIND(SND_DEFEAT, "보스전 패배", K_DEFEAT, BOSS, RES, 1, 0.0f),
    KIND(SND_WARNING, "등장 경고", K_WARNING, BOSS, ALERT, 1, 0.0f),
    KIND(SND_FLY_PAIN, "초파리가 맞아 끽", K_FLY_PAIN, BOSS, EVT, 1, 0.03f),
    KIND(SND_FLY_EAT, "초파리가 먹이를 먹음", K_FLY_EAT, BOSS, EVT, 1, 0.05f),
    KIND(SND_WAVE_WARN, "날갯짓 예고", K_WAVE_WARN, BOSS, ALERT, 1, 0.0f),
    KIND(SND_PUSHED, "바람에 밀려남", K_PUSHED, BOSS, EVT, 1, 0.05f),
    KIND(SND_UNSTUCK, "끈끈이에서 벗어남", K_UNSTUCK, BOSS, EVT, 1, 0.05f),
    KIND(SND_HP_LOW, "체력 하나 남음", K_HP_LOW, BOSS, ALERT, 1, 0.0f),
    KIND(SND_DOWNED, "쓰러짐", K_DOWNED, BOSS, RES, 1, 0.0f),
    KIND(SND_FINISH, "결정타", K_FINISH, BOSS, RES, 1, 0.0f),
};

/* 갈래의 음량: 조작음은 작게, 결과와 경고는 또렷하게 */
static const float CAT_GAIN[SND_CAT_N] = { [SND_CAT_ACT] = 0.5f, [SND_CAT_UI] = 0.7f, [SND_CAT_EVT] = 0.85f,
                                           [SND_CAT_RES] = 1.0f, [SND_CAT_ALERT] = 1.0f };

int snd_kind_notes(int kind, const snd_note_t **notes)
{
    if (kind < 0 || kind >= SND_N || !KINDS[kind].notes) return 0;
    if (notes) *notes = KINDS[kind].notes;
    return KINDS[kind].n;
}

const char *snd_kind_name(int kind)
{
    return kind >= 0 && kind < SND_N && KINDS[kind].name ? KINDS[kind].name : "?";
}

const char *snd_kind_id(int kind)
{
    return kind >= 0 && kind < SND_N && KINDS[kind].id ? KINDS[kind].id : "?";
}

int snd_kind_group(int kind) { return kind >= 0 && kind < SND_N ? KINDS[kind].group : SND_G_COMMON; }
int snd_kind_cat(int kind) { return kind >= 0 && kind < SND_N ? KINDS[kind].cat : SND_CAT_EVT; }
int snd_kind_vars(int kind) { return kind >= 0 && kind < SND_N && KINDS[kind].nvar > 0 ? KINDS[kind].nvar : 1; }
float snd_cat_gain(int cat) { return cat >= 0 && cat < SND_CAT_N ? CAT_GAIN[cat] : 1.0f; }

int snd_kind_ms(int kind)
{
    const snd_note_t *ns;
    int n = snd_kind_notes(kind, &ns), end = 0;
    for (int i = 0; i < n; i++) {
        int e = ns[i].at_ms + ns[i].dur_ms + ns[i].echo_n * ns[i].echo_ms;
        if (e > end) end = e;
    }
    return end;
}

/* ---- 좌우와 자르기 ---- */
void snd_pan_gains(float pan, float *l, float *r)
{
    if (!(pan >= -1.0f)) pan = -1.0f;                /* NaN도 왼쪽 끝으로 */
    if (pan > 1.0f) pan = 1.0f;
    double a = (pan + 1.0) * 0.25 * 3.141592653589793;   /* 0~pi/2 */
    *l = (float)cos(a);
    *r = (float)sin(a);
    if (*l < 1e-6f) *l = 0.0f;
    if (*r < 1e-6f) *r = 0.0f;
}

float snd_pan_toward(float dx, float dy, float look)
{
    float d = sqrtf(dx * dx + dy * dy);
    if (d < 1e-4f) return 0.0f;
    /* 오른쪽 방향은 (-sin, cos): y가 아래로 느는 좌표에서 시선을 90도 오른쪽으로 돌린 것 */
    float right = (-dx * sinf(look) + dy * cosf(look)) / d;
    return right < -1.0f ? -1.0f : (right > 1.0f ? 1.0f : right);
}

int16_t snd_clip(float v)
{
    if (!(v > -1.0f)) return -32767;                 /* NaN도 */
    if (v >= 1.0f) return 32767;
    return (int16_t)lrintf(v * 32767.0f);
}

/* ---- 음 ---- */
static double noise_coef(double f)                   /* 한 겹 거르개의 계수 */
{
    double a = 1.0 - exp(-TWO_PI * f / SND_RATE);
    return a < 1e-4 ? 1e-4 : (a > 1.0 ? 1.0 : a);
}

static float rnd_unit(uint32_t *s)                   /* 0~1. xorshift32 */
{
    uint32_t x = *s ? *s : 0x2545f491u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return (float)(x >> 8) / 16777216.0f;
}

void snd_mix_init(snd_mix_t *m)
{
    memset(m, 0, sizeof *m);
    m->master = SND_MASTER;
    m->duck = 1.0f;
    m->bz_pitch = m->bz_p = 1.0f;
    m->seed = 0x6d2b79f5u;
}

/* 음 하나를 빈 목소리에 넣는다. 다 찼으면 가장 덜 중요하고 가장 먼저 끝날 음을 밀어낸다 */
static void note_in(snd_mix_t *m, const snd_note_t *n, float pan, float gain, uint32_t sid, int prio)
{
    int k = -1;
    long best = 1L << 40;
    for (int i = 0; i < SND_VOICES; i++) {
        if (!m->v[i].on) { k = i; break; }
        long left = (long)m->v[i].wait + m->v[i].len - m->v[i].i + (long)m->v[i].prio * (SND_RATE * 10L);
        if (left < best) { best = left; k = i; }
    }
    snd_voice_t *v = &m->v[k];
    memset(v, 0, sizeof *v);
    v->n = *n;
    v->on = 1;
    v->sid = sid;
    v->prio = (uint8_t)prio;
    v->wait = (int)((long)n->at_ms * SND_RATE / 1000);
    v->len = (int)((long)n->dur_ms * SND_RATE / 1000);
    if (v->len < 1) v->len = 1;
    float l, r;
    snd_pan_gains(pan + n->pan, &l, &r);
    if (gain < 0.0f) gain = 0.0f;
    if (gain > 1.0f) gain = 1.0f;
    v->gl = l * gain * n->vol;
    v->gr = r * gain * n->vol;
    v->f = n->f0 > 1.0f ? n->f0 : 1.0f;
    double f1 = n->f1 > 1.0f ? n->f1 : 1.0;
    v->fmul = pow(f1 / v->f, 1.0 / v->len);
    v->arpm[0] = 1.0f;
    v->arpn = 1;
    if (n->arp_ms) {
        for (int j = 0; j < 3 && n->arp[j]; j++) v->arpm[v->arpn++] = powf(2.0f, (float)n->arp[j] / 12.0f);
        v->arps = n->arp_ms * SND_RATE / 1000;
        if (v->arps < 1) v->arps = 1;
    }
    v->rnd = 0x9e3779b9u ^ (uint32_t)(k * 2654435761u) ^ (uint32_t)(m->started * 40503u);
    m->started++;
}

/* 음 하나와 그 메아리 */
static void note_echo(snd_mix_t *m, const snd_note_t *n, float pan, float gain, uint32_t sid, int prio)
{
    note_in(m, n, pan, gain, sid, prio);
    snd_note_t e = *n;
    e.echo_n = 0;
    float g = gain;
    for (int k = 1; k <= n->echo_n; k++) {
        e.at_ms = (uint16_t)(n->at_ms + k * n->echo_ms);
        g *= 0.45f;
        note_in(m, &e, pan + ((k & 1) ? -0.35f : 0.35f), g, sid, prio);
    }
}

void snd_mix_note(snd_mix_t *m, const snd_note_t *n, float pan, float gain)
{
    note_echo(m, n, pan, gain, ++m->sid, SND_CAT_EVT);
}

int snd_mix_sounds(const snd_mix_t *m)
{
    uint32_t seen[SND_VOICES];
    int n = 0;
    for (int i = 0; i < SND_VOICES; i++) {
        if (!m->v[i].on) continue;
        int dup = 0;
        for (int j = 0; j < n && !dup; j++) dup = seen[j] == m->v[i].sid;
        if (!dup) seen[n++] = m->v[i].sid;
    }
    return n;
}

int snd_mix_play(snd_mix_t *m, int kind, float pan, float gain, int step, int lvl)
{
    return snd_mix_play_at(m, kind, pan, gain, step, lvl, 0);
}

int snd_mix_play_at(snd_mix_t *m, int kind, float pan, float gain, int step, int lvl, int delay_ms)
{
    if (kind < 0 || kind >= SND_N || !KINDS[kind].notes) return 0;
    int prio = KINDS[kind].cat;
    if (m->cnt[kind] && m->clock - m->last[kind] < (uint64_t)SND_RATE * 40 / 1000) return 0;    /* 방금 같은 것을 냈다 */
    if (snd_mix_sounds(m) >= SND_MAX_SOUNDS) {
        /* 가장 덜 중요하고(같으면 가장 오래된) 소리를 찾는다. 이것이 더 중요하면 그것을 끊고, 아니면 이것을 버린다 */
        uint32_t victim = 0;
        int vp = 1 << 20;
        for (int i = 0; i < SND_VOICES; i++) {
            const snd_voice_t *v = &m->v[i];
            if (v->on && (v->prio < vp || (v->prio == vp && v->sid < victim))) { vp = v->prio; victim = v->sid; }
        }
        if (vp >= prio) return 0;
        for (int i = 0; i < SND_VOICES; i++) if (m->v[i].on && m->v[i].sid == victim) m->v[i].on = 0;
    }
    int nvar = snd_kind_vars(kind), var = m->cnt[kind] % nvar;
    m->cnt[kind]++;
    m->last[kind] = m->clock;
    if (step < -24) step = -24;
    if (step > 24) step = 24;
    float mul = powf(2.0f, (float)step / 12.0f), jit = KINDS[kind].jit;
    float g = gain * CAT_GAIN[KINDS[kind].cat];
    if (jit > 0.0f) {
        mul *= 1.0f + jit * (2.0f * rnd_unit(&m->seed) - 1.0f);
        g *= 1.0f - 0.08f * rnd_unit(&m->seed);
    }
    uint32_t sid = ++m->sid;
    for (int i = 0; i < KINDS[kind].n; i++) {
        snd_note_t n = KINDS[kind].notes[i];
        if (n.var && !((n.var >> var) & 1)) continue;
        if (n.lvl > lvl) continue;
        if (delay_ms > 0) n.at_ms = (uint16_t)(n.at_ms + (delay_ms > 3000 ? 3000 : delay_ms));
        float mn = n.fixed ? 1.0f : mul;
        n.f0 *= mn;
        n.f1 *= mn;
        note_echo(m, &n, pan, g, sid, prio);
    }
    return 1;
}

void snd_mix_start(snd_mix_t *m, int kind, float pan, float gain)
{
    snd_mix_play(m, kind, pan, gain, 0, 0);
}

int snd_mix_batch(snd_mix_t *m, snd_req_t *q, int n)
{
    /* 같은 종류는 가장 큰 것 하나만 남긴다 */
    int k = 0;
    for (int i = 0; i < n; i++) {
        int j = 0;
        while (j < k && q[j].kind != q[i].kind) j++;
        if (j < k) { if (q[i].gain > q[j].gain) q[j] = q[i]; continue; }
        q[k++] = q[i];
    }
    /* 중요한 차례로(같으면 먼저 온 차례) */
    for (int i = 1; i < k; i++) {
        snd_req_t x = q[i];
        int j = i;
        while (j > 0 && snd_kind_cat(q[j - 1].kind) < snd_kind_cat(x.kind)) { q[j] = q[j - 1]; j--; }
        q[j] = x;
    }
    int started = 0;
    for (int i = 0; i < k && i < SND_BATCH_MAX; i++) {
        float g = (float)q[i].gain / 255.0f * (i < SND_BATCH_FULL ? 1.0f : 0.6f);
        started += snd_mix_play_at(m, q[i].kind, (float)q[i].pan / 100.0f, g, q[i].step, q[i].lvl, q[i].pad[0] * 10);
    }
    return started;
}

/* ---- 강물 ----
 * 녹음 없이 이어서 만든다(되풀이하는 조각이 없어 이음매가 없다). 왼쪽과 오른쪽에 서로 다른 잡음을 400Hz 아래를 덜어 내고
 * 1.2~2.8kHz 사이를 천천히 오가는 두 겹 거르개로 걸러(분홍빛 쉬익), 크기를 0.6~1.0배로 천천히 흔들어 지지직처럼 들리지
 * 않게 한다. 0.12~0.7초마다 300~900Hz에서 위로 미끄러지는 짧은 꼴깍을 아무 데서나(좌우) 작게 낸다. 표본마다 곱셈 몇 번 */
void snd_mix_river(snd_mix_t *m, int on)
{
    m->rv_target = on ? 1.0f : 0.0f;
    if (!m->rv_seedl) { m->rv_seedl = 0x1234567u; m->rv_seedr = 0x89abcdefu; m->rv_seed = 0x5bd1e995u; m->rv_amp = m->rv_amp_to = 0.8f;
                        m->rv_cut = m->rv_cut_to = 2000.0f; m->rv_bwait = SND_RATE / 4; }
}

static float rv_white(uint32_t *s)
{
    uint32_t x = *s;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    *s = x;
    return (float)((int32_t)x) / 2147483648.0f;
}

static void river_sample(snd_mix_t *m, float *L, float *R)
{
    const float k = 1.0f / (0.3f * SND_RATE);                  /* 0.3초에 걸쳐 켜지고 꺼진다 */
    if (m->rv_gain < m->rv_target) m->rv_gain = fminf(m->rv_target, m->rv_gain + k);
    else if (m->rv_gain > m->rv_target) m->rv_gain = fmaxf(m->rv_target, m->rv_gain - k);
    if (m->rv_gain <= 0.0f) return;
    if (--m->rv_ctl <= 0) {                                    /* 0.2~0.6초마다 흔들림의 목표를 새로 */
        m->rv_ctl = SND_RATE / 5 + (int)(rnd_unit(&m->rv_seed) * SND_RATE * 0.4f);
        m->rv_amp_to = 0.6f + 0.4f * rnd_unit(&m->rv_seed);
        m->rv_cut_to = 1200.0f + 1600.0f * rnd_unit(&m->rv_seed);
    }
    m->rv_amp += (m->rv_amp_to - m->rv_amp) * 0.00005f;
    m->rv_cut += (m->rv_cut_to - m->rv_cut) * 0.00005f;
    float hp = 0.055f, lp = 1.0f - expf(-6.2831853f * m->rv_cut / SND_RATE);   /* 400Hz, 거르는 주파수 */
    float wl = rv_white(&m->rv_seedl), wr = rv_white(&m->rv_seedr);
    m->rv_hl += hp * (wl - m->rv_hl);
    m->rv_hr += hp * (wr - m->rv_hr);
    m->rv_l1 += lp * ((wl - m->rv_hl) - m->rv_l1);
    m->rv_r1 += lp * ((wr - m->rv_hr) - m->rv_r1);
    m->rv_l2 += lp * (m->rv_l1 - m->rv_l2);
    m->rv_r2 += lp * (m->rv_r1 - m->rv_r2);
    float g = m->rv_gain * m->rv_amp * SND_RIVER_LEVEL * 2.2f;
    float l = m->rv_l2 * g, r = m->rv_r2 * g;
    if (m->rv_blen > 0) {                                      /* 꼴깍: 위로 미끄러지는 사인파, 반쪽 사인 모양의 크기 */
        float e = sinf(3.1415927f * (float)m->rv_bi / (float)m->rv_blen);
        float s = sinf((float)(6.283185307179586 * m->rv_bph)) * e * m->rv_bamp * m->rv_gain * SND_RIVER_LEVEL;
        m->rv_bph += m->rv_bf / SND_RATE;
        m->rv_bph -= floor(m->rv_bph);
        m->rv_bf *= m->rv_bfm;
        l += s * m->rv_bl;
        r += s * m->rv_br;
        if (++m->rv_bi >= m->rv_blen) m->rv_blen = 0;
    } else if (--m->rv_bwait <= 0) {
        m->rv_bwait = (int)((0.12f + 0.58f * rnd_unit(&m->rv_seed)) * SND_RATE);
        m->rv_blen = (int)((0.04f + 0.08f * rnd_unit(&m->rv_seed)) * SND_RATE);
        m->rv_bi = 0;
        m->rv_bph = 0.0;
        m->rv_bf = 300.0 + 600.0 * rnd_unit(&m->rv_seed);
        m->rv_bfm = pow(1.4, 1.0 / m->rv_blen);
        m->rv_bamp = 0.25f + 0.35f * rnd_unit(&m->rv_seed);
        snd_pan_gains(2.0f * rnd_unit(&m->rv_seed) - 1.0f, &m->rv_bl, &m->rv_br);
    }
    *L += l;
    *R += r;
}

void snd_mix_buzz(snd_mix_t *m, float pan, float gain, float pitch)
{
    m->bz_pan = pan;
    m->bz_gain = gain < 0.0f ? 0.0f : (gain > 1.0f ? 1.0f : gain);
    m->bz_pitch = pitch > 0.25f && pitch < 4.0f ? pitch : 1.0f;
}

int snd_mix_busy(const snd_mix_t *m)
{
    int n = 0;
    for (int i = 0; i < SND_VOICES; i++) n += m->v[i].on;
    return n;
}

/* 네 구간의 i표본째 크기(사라지기 전) */
static float adsr_hold(const snd_voice_t *v, int i, int a, int d)
{
    if (i < a) return (float)i / (float)a;
    if (i < a + d) return 1.0f - (1.0f - v->n.sus) * (float)(i - a) / (float)d;
    return v->n.sus;
}

static float envelope(const snd_voice_t *v)
{
    int a = v->n.atk_ms * SND_RATE / 1000;
    if (v->n.env == SND_E_ADSR) {
        int d = v->n.dec_ms * SND_RATE / 1000, r = v->n.rel_ms * SND_RATE / 1000;
        if (r > v->len) r = v->len;
        int rs = v->len - r;
        if (v->i < rs || r <= 0) return adsr_hold(v, v->i, a, d);
        return adsr_hold(v, rs, a, d) * (float)(v->len - v->i) / (float)r;
    }
    if (v->i < a) return (float)v->i / (float)a;
    if (v->n.env == SND_E_FLAT) return 1.0f;
    float u = (float)(v->i - a) / (float)(v->len - a > 0 ? v->len - a : 1);
    if (v->n.env == SND_E_PERC) return (1.0f - u) * expf(-4.0f * u);
    return u < 0.75f ? 1.0f - u / 3.0f : (1.0f - u) * 3.0f;     /* 그대로 있다가 끝의 4분의 1에 줄어든다 */
}

static float pulse(double ph, float d) { return ph < d ? 1.0f : -d / (1.0f - d); }   /* 평균이 0이 되게 아래를 줄인다 */

static float osc(int wave, double ph, float duty)
{
    switch (wave) {
    case SND_W_SQ50: return ph < 0.5 ? 1.0f : -1.0f;
    case SND_W_SQ25: return pulse(ph, 0.25f);
    case SND_W_SQ12: return pulse(ph, 0.125f);
    case SND_W_PULSE: return pulse(ph, duty);
    case SND_W_TRI:  return (float)(1.0 - 4.0 * fabs(ph - 0.5));
    default:         return (float)sin(TWO_PI * ph);
    }
}

static float voice_sample(snd_voice_t *v)
{
    float s, e = envelope(v);
    if (v->n.wave == SND_W_NOISE) {                  /* 잡음: xorshift32를 한 겹 거른다 */
        v->rnd ^= v->rnd << 13;
        v->rnd ^= v->rnd >> 17;
        v->rnd ^= v->rnd << 5;
        float x = (float)((int32_t)v->rnd) / 2147483648.0f;
        float a = (float)noise_coef(v->f);
        v->lp += a * (x - v->lp);
        if (v->n.hp) {
            s = (x - v->lp) * 0.8f;
        } else {                                     /* 낮게 거를수록 작아지는 만큼 키운다(실효값 0.4 안팎) */
            float g = 0.4f / (0.577f * sqrtf(a / (2.0f - a)));
            s = v->lp * (g > 5.0f ? 5.0f : g);
        }
        if (v->n.vib_hz > 0.0f) {                    /* 잡음의 떨림은 크기를 흔든다(지지직) */
            v->phv += v->n.vib_hz / SND_RATE;
            v->phv -= floor(v->phv);
            s *= 0.6f + 0.4f * (float)sin(TWO_PI * v->phv);
        }
    } else {
        double f = v->f;
        if (v->arpn > 1) f *= v->arpm[(v->i / v->arps) % v->arpn];
        if (v->n.vib_dep > 0.0f) {
            v->phv += v->n.vib_hz / SND_RATE;
            v->phv -= floor(v->phv);
            f *= 1.0 + v->n.vib_dep * sin(TWO_PI * v->phv);
        }
        float duty = v->n.pw0 + (v->n.pw1 - v->n.pw0) * (float)v->i / (float)v->len;
        if (duty < 0.03f) duty = 0.03f;
        if (duty > 0.5f) duty = 0.5f;
        if (v->n.wave == SND_W_FM) {
            v->phm += f * v->n.fm_ratio / SND_RATE;
            v->phm -= floor(v->phm);
            s = (float)sin(TWO_PI * v->ph + v->n.fm_idx * e * sin(TWO_PI * v->phm));
        } else {
            s = osc(v->n.wave, v->ph, duty);
        }
        if (v->n.ratio2 > 0.0f) {
            float s2 = osc(v->n.wave == SND_W_FM ? SND_W_SINE : v->n.wave, v->ph2, duty);
            s = 0.55f * (s + s2);
            v->ph2 += f * v->n.ratio2 / SND_RATE;
            v->ph2 -= floor(v->ph2);
        }
        v->ph += f / SND_RATE;
        v->ph -= floor(v->ph);
    }
    v->f *= v->fmul;
    return s * e;
}

/* 날갯소리: 175Hz(초파리의 날갯짓 빠르기 근처)의 좁은 펄스와 두 배 높이의 삼각파를 섞어 부드럽게 거르고, 크기가 살짝 떨린다.
 * 크기와 좌우는 30ms쯤에 걸쳐 따라가서 튀지 않는다 */
static void buzz_sample(snd_mix_t *m, float *L, float *R)
{
    const float k = 1.0f - expf(-1.0f / (0.03f * SND_RATE));
    float l, r;
    snd_pan_gains(m->bz_pan, &l, &r);
    float tl = l * m->bz_gain * 0.35f, tr = r * m->bz_gain * 0.35f;
    m->bz_cl += (tl - m->bz_cl) * k;
    m->bz_cr += (tr - m->bz_cr) * k;
    m->bz_p += (m->bz_pitch - m->bz_p) * k * 0.3f;
    if (m->bz_cl < 1e-5f && m->bz_cr < 1e-5f && tl == 0.0f && tr == 0.0f) return;
    double f = 175.0 * m->bz_p;
    m->bz_ph1 += f / SND_RATE;
    m->bz_ph2 += f * 2.006 / SND_RATE;
    m->bz_ph3 += 6.5 / SND_RATE;
    m->bz_ph1 -= floor(m->bz_ph1);
    m->bz_ph2 -= floor(m->bz_ph2);
    m->bz_ph3 -= floor(m->bz_ph3);
    float a = m->bz_ph1 < 0.25 ? 1.0f : -1.0f / 3.0f;
    float b = (float)(1.0 - 4.0 * fabs(m->bz_ph2 - 0.5));
    float x = 0.6f * a + 0.4f * b;
    m->bz_lp += 0.18f * (x - m->bz_lp);              /* 1.4kHz쯤에서 거른다 */
    float s = m->bz_lp * (0.85f + 0.15f * (float)sin(TWO_PI * m->bz_ph3));
    *L += s * m->bz_cl;
    *R += s * m->bz_cr;
}

/* ---- 목소리 조각 ---- */
static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

int snd_vclip_parse(const uint8_t *b, size_t n, snd_vclip_t *out)
{
    memset(out, 0, sizeof *out);
    if (!b || n < 12 || memcmp(b, "SSPV", 4) != 0) return -1;
    uint32_t rate = rd32(b + 4), cnt = rd32(b + 8);
    if (rate < 8000 || rate > 48000 || cnt < 2 || cnt > SND_VCLIP_MAX || n != 12 + (size_t)cnt * 2) return -1;
    out->pcm = malloc((size_t)cnt * sizeof(int16_t));
    if (!out->pcm) return -1;
    for (uint32_t i = 0; i < cnt; i++) out->pcm[i] = (int16_t)(b[12 + i * 2] | b[13 + i * 2] << 8);
    out->n = (int)cnt;
    out->rate = (int)rate;
    return 0;
}

int snd_vclip_load(const char *path, snd_vclip_t *out)
{
    memset(out, 0, sizeof *out);
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    size_t cap = 12 + (size_t)SND_VCLIP_MAX * 2 + 1;
    uint8_t *b = malloc(cap);
    size_t n = b ? fread(b, 1, cap, f) : 0;
    fclose(f);
    int r = b ? snd_vclip_parse(b, n, out) : -1;
    free(b);
    return r;
}

void snd_vclip_free(snd_vclip_t *c)
{
    free(c->pcm);
    memset(c, 0, sizeof *c);
}

void snd_mix_say(snd_mix_t *m, const snd_vclip_t *c, float pan, float gain, float pitch, int delay_ms)
{
    if (!c || !c->pcm || c->n < 2) return;
    if (m->vo_pcm && m->vo_wait == 0) {              /* 나던 말은 5ms에 걸쳐 사라진다(뚝 끊기는 소리가 나지 않게) */
        m->vo_old = m->vo_pcm;
        m->vo_old_n = m->vo_n;
        m->vo_old_pos = m->vo_pos;
        m->vo_old_step = m->vo_step;
        m->vo_old_gl = m->vo_gl;
        m->vo_old_gr = m->vo_gr;
        m->vo_fade = SND_RATE / 200;
    }
    if (!(pitch >= 0.5f && pitch <= 2.0f)) pitch = 1.0f;
    if (gain < 0.0f) gain = 0.0f;
    if (gain > 1.0f) gain = 1.0f;
    float l, r;
    snd_pan_gains(pan, &l, &r);
    m->vo_pcm = c->pcm;
    m->vo_n = c->n;
    m->vo_pos = 0.0;
    m->vo_step = (double)c->rate / SND_RATE * pitch;
    m->vo_wait = delay_ms > 0 ? (int)((long)delay_ms * SND_RATE / 1000) : 0;
    m->vo_gl = l * gain * SND_VOICE_LEVEL;
    m->vo_gr = r * gain * SND_VOICE_LEVEL;
}

int snd_mix_saying(const snd_mix_t *m) { return m->vo_pcm != NULL; }

/* 조각의 pos 자리 표본(사이는 곧게 잇는다). 끝을 지났으면 *done */
static float vo_at(const int16_t *pcm, int n, double pos, int *done)
{
    int i = (int)pos;
    if (i + 1 >= n) { *done = 1; return 0.0f; }
    double fr = pos - i;
    return (float)((pcm[i] * (1.0 - fr) + pcm[i + 1] * fr) / 32768.0);
}

static void speech_sample(snd_mix_t *m, float *L, float *R)
{
    if (m->vo_fade > 0 && m->vo_old) {
        int done = 0;
        float g = (float)m->vo_fade / (SND_RATE / 200), s = vo_at(m->vo_old, m->vo_old_n, m->vo_old_pos, &done) * g;
        *L += s * m->vo_old_gl;
        *R += s * m->vo_old_gr;
        m->vo_old_pos += m->vo_old_step;
        if (--m->vo_fade == 0 || done) { m->vo_fade = 0; m->vo_old = NULL; }
    }
    if (!m->vo_pcm) return;
    if (m->vo_wait > 0) { m->vo_wait--; return; }
    int done = 0;
    float s = vo_at(m->vo_pcm, m->vo_n, m->vo_pos, &done);
    if (done) { m->vo_pcm = NULL; return; }
    *L += s * m->vo_gl;
    *R += s * m->vo_gr;
    m->vo_pos += m->vo_step;
}

/* 여러 소리가 겹쳐 커지면 0.7부터 부드럽게 눌러 1을 넘지 않게 한다(잘려서 찌그러지지 않게) */
static float soft_limit(float x)
{
    float a = fabsf(x);
    if (!(a > 0.7f)) return x;
    float y = 0.7f + 0.3f * tanhf((a - 0.7f) / 0.3f);
    return x < 0.0f ? -y : y;
}

void snd_mix_render(snd_mix_t *m, int16_t *out, int frames)
{
    for (int f = 0; f < frames; f++) {
        float L = 0.0f, R = 0.0f;
        for (int i = 0; i < SND_VOICES; i++) {
            snd_voice_t *v = &m->v[i];
            if (!v->on) continue;
            if (v->wait > 0) { v->wait--; continue; }
            float s = voice_sample(v);
            L += s * v->gl;
            R += s * v->gr;
            if (++v->i >= v->len) v->on = 0;
        }
        buzz_sample(m, &L, &R);
        river_sample(m, &L, &R);
        /* 말하는 동안 효과음을 0.7배로(20ms에 걸쳐 내려가고 올라온다). 말은 그 위에 얹는다 */
        float target = m->vo_pcm && m->vo_wait == 0 ? 0.7f : 1.0f;
        m->duck += (target - m->duck) * (1.0f / (0.02f * SND_RATE));
        float vl = 0.0f, vr = 0.0f;
        speech_sample(m, &vl, &vr);
        out[f * 2] = snd_clip(soft_limit(L * m->master * m->duck + vl));
        out[f * 2 + 1] = snd_clip(soft_limit(R * m->master * m->duck + vr));
        m->clock++;
    }
}
