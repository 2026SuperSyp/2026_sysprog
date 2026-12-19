/* 배경 음악: 곡 표와 연주기(ui/bgm.h).
 *
 * 곡 표: 갈래마다 글자열 하나. 칸(한 박을 spb개로 나눈 것)마다 낱말 하나를 띄어 쓴다.
 *   C5, F#4, Bb3   그 음을 친다(옥타브 4의 라 = A4 = 440Hz)
 *   -              앞의 음을 잇는다
 *   .              쉰다(앞의 음을 뗀다)
 *   X*n            X를 치고 n칸 동안 낸다(.*n은 n칸 쉼, -*n은 n칸 이음)
 *   |              마디의 끝. 마디마다 칸 수가 박자와 맞는지 읽을 때 따진다
 *   %              앞 마디를 그대로 한 번 더
 *   반주 갈래: 밑음 뒤에 화음의 꼴을 붙인다. M 장3화음, m 단3화음, 7 딸림7, j 장7, n 단7, d 감3화음, s 서스4, 5 파워(밑음,
 *              5도, 옥타브), a 증3화음, 6 여섯째 더함, 9 아홉째 더함. 예: A3m, G37, Bb3M. 곡마다 분산화음(칸마다 화음의 음을
 *              하나씩 올라가며)이나 끊어 치기(화음의 음을 한꺼번에)로 친다
 *   타악 갈래: k 킥, s 스네어, g 약한 스네어, h 닫힌 하이햇, x 약한 하이햇, o 열린 하이햇, c 심벌을 붙여 쓰면 함께 친다
 *              (예: kc). . 은 없음
 * 곡은 A, B 두 구간이고 구간의 끝 마디에 필인이 있다. 가락은 모두 이 게임을 위해 지은 것이다. 알려진 곡의 가락이나 진행을
 * 따르지 않았다.
 *
 * 연주기: 표본마다 칸의 자리(pos)를 빠르기만큼 옮기고, 새 칸에 들어서면 그 칸의 음을 친다.
 *   가락     펄스파 두 개를 조금(0.3%) 어긋나게 겹치고 펄스 폭을 천천히(0.7Hz) 바꾼다. 0.18초 뒤부터 떨림(5.6Hz).
 *            짧은 메아리(점8분 뒤, 되먹임 0.32)가 가락과 대선율을 따라간다
 *   반주     분산화음(한 칸마다 화음의 다음 음, 짧게 퉁기기)이나 끊어 치기(화음 4음까지 함께)
 *   베이스   삼각파에 걸러낸 펄스를 섞어 노트북 스피커에서도 들리게
 *   대선율   삼각파나 펄스로 가락 아래의 둘째 줄
 *   타악     내려가는 사인(킥), 띠를 거른 잡음과 짧은 음(스네어), 높은 쪽만 남긴 잡음(하이햇, 심벌). 받쳐 주는 크기로 작게
 * 펄스는 모서리를 매끄럽게 다듬어(PolyBLEP) 높은 음에서 거칠게 접히는 소리가 나지 않게 하고, 직류 몫을 빼서 0을 중심으로
 * 흔들리게 한다. 음마다 짧게 올라오고 줄어들어 머물다가 뗄 때 0으로 내려가며, 다음 음은 지금 음량에서 이어 올라가므로
 * 뚝 끊기는 튐이 없다.
 * 상태는 bgm_t 하나에 다 있다. 소리 스레드가 하나를 쓰고(bgm_add), 검사는 따로 만들어 본다. 게임 쪽에서 오는 것은 원자 값
 * 하나(요청)뿐이다.
 *
 * 받은 곡: 로비, 음식 골라 먹기, 거미줄 탈출, 추격, 3D 싸움은 OpenGameArt에서 받은 곡(ui/assets/bgm/, 출처와 라이선스는 그
 * 폴더의 SOURCE.txt)을 튼다. 시작할 때 한 번 읽어 4비트 ADPCM 그대로 메모리에 두고, 틀 때는 표본마다 하나씩 풀어 44100으로
 * 곧게 이어 늘린다(디스크를 읽지 않는다). 파일이 없으면 그 장면은 아래 합성 곡으로 돌아간다. */
#include "ui/bgm.h"
#include "ui/snd.h"

#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define TWO_PI   6.283185307179586
#define MAXSTEPS 256                 /* 한 곡의 칸 수 상한(16마디 x 16칸) */

enum { C_ARP, C_STAB };              /* 반주: 분산화음, 끊어 치기 */

typedef struct {
    const char *name, *where, *mood;
    const char *stage;               /* 이 곡을 쓰는 미니게임의 이름(stage_info_t의 title). 없으면 NULL */
    int bpm, beats, spb, bars, key;
    float lead_duty, cnt_duty;       /* 가락과 대선율의 펄스 폭(0.125, 0.25, 0.5). 0이면 삼각파 */
    int comp;                        /* C_ARP, C_STAB */
    float comp_duty;
    float lead_gate, comp_gate, bass_gate;           /* 음 길이 가운데 내는 몫 */
    const char *lane[BGM_LANES];     /* 가락, 반주, 베이스, 타악, 대선율(NULL이면 쉼) */
} song_t;

/* ---- 곡 표를 짧게 적는 도구(마디 하나를 만든다) ---- */
#define BAR "| "
#define REST16         ".*16 "
#define REST6          ".*6 "
#define P8(n)          n " . " n " . " n " . " n " . " n " . " n " . " n " . " n " . "                 /* 8분 음을 여덟 번 */
#define ALT(a, b)      a " . " b " . " a " . " b " . " a " . " b " . " a " . " b " . "                 /* 두 음을 8분으로 번갈아 */
#define GAL1(n)        n " . " n " " n " "
#define GAL(n)         GAL1(n) GAL1(n) GAL1(n) GAL1(n)                                            /* 말발굽(한 박에 셋) */
#define STAB(c)        ". . " c " . . . " c " . . . " c " . " c " . " c " . "                       /* 엇박에 끊어 치기 */
#define OFF(c)         ". . " c " . . . " c " . . . " c " . . . " c " . "                           /* 뒷박마다 끊어 치기 */
#define OFF2(a, b)     ". . " a " . . . " a " . . . " b " . . . " b " . "                           /* 두 화음을 반 마디씩 */
#define BOUNCE(r, o, x, y) r " . " o " . " r " . " o " . " r " . " o " . " x " . " y " . "          /* 옥타브로 튀다가 다음 화음으로 걸어감 */
#define DRV(r, o, x)   r " . " r " . " o " . " r " . " r " . " o " . " r " . " x " . "              /* 몰아치는 8분과 이음 음 */
#define Q4(a, b, c, d) a " . . . " b " . . . " c " . . . " d " . . . "                              /* 4분 음 끊어서 걷기 */
#define OP(c)          ". . " c " . " c " . "                                                      /* 3박의 쿵짝짝(6칸) */
#define ST(a, b)       a " - - " b " - . "                                                         /* 6/8의 노 젓기(6칸) */
#define BS4(a, b, c, d) a " - . " b " - . " c " - . " d " - . "                                     /* 셔플 베이스(12칸) */
#define SH1(c)         ". . " c " . . " c " . . " c " . . " c " "                                  /* 셔플의 뒷박(12칸) */
#define A8(r, f, o)    r " . " f " . " o " . " f " . "                                             /* 8칸 마디의 튀는 베이스 */

static const song_t SONGS[BGM_N] = {
    [BGM_TITLE] = {
        "놀이터 행진", "입장 화면, 로비", "통통 튀는 옥타브 베이스와 뒷박 반주 위로 노래하는 가락", NULL,
        132, 4, 4, 16, 5, 0.25f, 0.0f, C_STAB, 0.5f, 0.85f, 0.4f, 0.6f, {
        "C5 . F5 . A5 - G5 . F5 . C5 . D5 - . . " BAR "F5 - - . E5 . D5 . A4 - - . D5 . E5 . " BAR
        "F5 . D5 . Bb4 . D5 . F5 - A5 - G5 - F5 . " BAR "E5 - - - G5 - - . C5 . D5 . E5 . G5 . " BAR
        "A5 . C6 . A5 . F5 . G5 - A5 . F5 - . . " BAR "D5 . F5 . A5 - G5 . F5 . E5 . D5 . E5 . " BAR
        "Bb4 . D5 . F5 . A5 . G5 - - . E5 - C5 . " BAR "F5 - - - - - . . C5 D5 E5 F5 G5 A5 Bb5 A5 " BAR
        "Bb5 - - - A5 - Bb5 - D6 - - - C6 - Bb5 - " BAR "A5 - - - G5 - A5 - C6 - - - - - . . " BAR
        "C6 - - - B5 - A5 - E5 - - - A5 - C6 - " BAR "D6 - - - C6 - A5 - F5 - - - - - . . " BAR
        "Bb5 - - - A5 - G5 - D5 - G5 - Bb5 - D6 - " BAR "C6 - - - Bb5 - A5 - G5 - - - - - . . " BAR
        "F5 . G5 . A5 . Bb5 . C6 . D6 . E6 . F6 . " BAR "G6 - - - E6 - - - C6 . Bb5 . G5 . E5 . ",
        OFF("F4M") BAR OFF("D4m") BAR OFF("Bb3M") BAR OFF("C4M") BAR OFF("F4M") BAR OFF("D4m") BAR OFF2("G3n", "C47") BAR OFF("F4M") BAR
        OFF("Bb3M") BAR OFF("C4M") BAR OFF("A3m") BAR OFF("D4m") BAR OFF("G3m") BAR OFF("C4M") BAR OFF2("Bb3M", "C4M") BAR OFF("C47"),
        BOUNCE("F2", "F3", "C3", "E2") BAR BOUNCE("D2", "D3", "A2", "C3") BAR BOUNCE("Bb1", "Bb2", "D3", "B2") BAR
        BOUNCE("C2", "C3", "G2", "E2") BAR BOUNCE("F2", "F3", "A2", "C#3") BAR BOUNCE("D2", "D3", "F2", "F#2") BAR
        "G2 . G3 . D3 . G2 . C3 . C2 . E2 . G2 . " BAR "F2 . F3 . F2 . F3 . C3 . A2 . G2 . A2 . " BAR
        BOUNCE("Bb1", "Bb2", "D2", "B1") BAR BOUNCE("C2", "C3", "G2", "G#2") BAR BOUNCE("A1", "A2", "E2", "C#2") BAR
        BOUNCE("D2", "D3", "A2", "F#2") BAR BOUNCE("G2", "G3", "D3", "B2") BAR BOUNCE("C2", "C3", "E2", "A2") BAR
        "Bb2 . Bb3 . Bb2 . Bb3 . C3 . C4 . C3 . C4 . " BAR "C3 . C4 . Bb2 . Bb3 . G2 . G3 . E2 . E3 . ",
        "kc . x . s . x k . k x . s . x g " BAR "k . x . s . x k . k x . s . x g " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "k . x . s . x k s s g s s s s s " BAR
        "kc . x . s . x k . k x . s . x g " BAR "k . x . s . x k . k x . s . x g " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "k . x . s . x k s s g s s s s s ",
        "A4*8 F4*8 " BAR "F4*8 D4*8 " BAR "D4*8 F4*8 " BAR "E4*8 G4*8 " BAR "A4*8 C5*8 " BAR "F4*8 A4*8 " BAR "Bb4*8 G4*8 " BAR "A4*16 " BAR
        "D5*8 F5*8 " BAR "E5*8 G5*8 " BAR "E5*8 C5*8 " BAR "F5*8 A4*8 " BAR "D5*8 G4*8 " BAR "E5*8 G5*8 " BAR "D5*8 E5*8 " BAR "E5*8 Bb4*8 " } },
    [BGM_ROCK] = {
        "돌 굴러간다", "돌 피하기", "몰아치는 8분 베이스와 16분 분산화음 위로 내달리는 단조 록", "돌 피하기",
        168, 4, 4, 16, 4 + 12, 0.25f, 0.0f, C_ARP, 0.125f, 0.8f, 0.7f, 0.55f, {
        "E5 . G5 . B5 . E6 . D6 - B5 . G5 - A5 . " BAR "G5 - - - E5 - - . C5 . E5 . G5 . C6 . " BAR
        "B5 - A5 . F#5 - A5 . D6 - - . C6 . B5 . " BAR "A5 - F#5 . D5 . F#5 . B5 - - - - - . . " BAR
        "E6 . D6 . B5 . G5 . A5 . B5 . D6 . E6 . " BAR "G6 - - - E6 - - . C6 - D6 . E6 - G6 . " BAR
        "A6 - - . G6 . E6 . C6 . E6 . A5 . C6 . " BAR "B5 - - - D#6 - - - F#6 . E6 . D#6 . B5 . " BAR
        "G5 - - - - - E5 - G5 - C6 - - - B5 - " BAR "A5 - - - - - F#5 - A5 - D6 - - - C6 - " BAR
        "B5 - - - - - D6 - F#6 - - - E6 - D6 - " BAR "E6 - - - - - - - B5 . A5 . G5 . F#5 . " BAR
        "E5 - - - A5 - - - C6 - - - E6 - - - " BAR "D6 - - - C6 - B5 - A5 - - - F#5 - - - " BAR
        "G5 - - - A5 - B5 - C6 - D6 - E6 - F#6 - " BAR "G6 - - - F#6 - - - D#6 . B5 . F#5 . D#5 . ",
        "E4m*16 " BAR "C4M*16 " BAR "D4M*16 " BAR "B3m*16 " BAR "E4m*16 " BAR "C4M*16 " BAR "A3m*16 " BAR "B37*16 " BAR
        "C4M*16 " BAR "D4M*16 " BAR "B3m*16 " BAR "E4m*16 " BAR "A3m*16 " BAR "D4M*16 " BAR "C4M*8 B37*8 " BAR "B37*16 ",
        DRV("E2", "E3", "D2") BAR DRV("C2", "C3", "C#2") BAR DRV("D2", "D3", "C#2") BAR DRV("B1", "B2", "D#2") BAR
        DRV("E2", "E3", "B1") BAR DRV("C2", "C3", "G#1") BAR DRV("A1", "A2", "A#1") BAR "B1 . B2 . A2 . B2 . F#2 . A2 . D#2 . B1 . " BAR
        DRV("C2", "C3", "C#2") BAR DRV("D2", "D3", "A#1") BAR DRV("B1", "B2", "D#2") BAR DRV("E2", "E3", "G#2") BAR
        DRV("A1", "A2", "C#2") BAR DRV("D2", "D3", "B1") BAR "C2 . C3 . C2 . C3 . B1 . B2 . B1 . B2 . " BAR
        "B1 . B2 . D#2 . F#2 . A2 . F#2 . D#2 . B1 . ",
        "kc x h x s x h k k x h x s x h x " BAR "k x h x s x h k k x h x s x h x " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "k x h x s . s s k . s s s s s s " BAR
        "kc x h x s x h k k x h x s x h x " BAR "k x h x s x h k k x h x s x h x " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "k x h x s . s s k . s s s s s s ",
        "B4*16 " BAR "G4*16 " BAR "A4*16 " BAR "F#4*16 " BAR "B4*16 " BAR "G4*16 " BAR "A4*16 " BAR "D#4*16 " BAR
        "E5*16 " BAR "F#5*16 " BAR "D5*16 " BAR "G5*8 B4*8 " BAR "C5*16 " BAR "A4*16 " BAR "E5*8 D#5*8 " BAR "D#5*16 " } },
    [BGM_SWAT] = {
        "발끝 걸음", "파리채 피하기", "뜯는 반주와 걷는 베이스 위로 살금살금 끊어 치는 단조", "파리채 피하기",
        152, 4, 4, 16, 2 + 12, 0.125f, 0.0f, C_STAB, 0.25f, 0.7f, 0.3f, 0.45f, {
        "D5 . . F5 . . E5 . D5 . . A4 . . . . " BAR "D5 . . F5 . . G5 . G#5 . A5 . . . . . " BAR
        "Bb5 . . A5 . . F5 . D5 . . F5 . . Bb5 . " BAR "A5 . . G5 . . E5 . C#5 . . E5 . . G5 . " BAR
        "F5 . . A5 . . D6 . C6 . . A5 . . F5 . " BAR "G5 . . Bb5 . . D6 . Bb5 . . G5 . . D5 . " BAR
        "F5 . E5 . D5 . F5 . E5 . C#5 . A4 . C#5 . " BAR "D5 . . . . . . . D6 C6 A5 F5 E5 D5 C#5 A4 " BAR
        "Bb5 . A5 . Bb5 . . . D6 . C#6 . D6 . . . " BAR "A5 . G#5 . A5 . . . F5 . E5 . F5 . . . " BAR
        "G5 . F#5 . G5 . Bb5 . D6 . . . G6 . . . " BAR "E6 . . . C#6 . . . A5 . G5 . E5 . C#5 . " BAR
        "D6 . C6 . Bb5 . . . F5 . . . Bb5 . . . " BAR "D6 . C6 . Bb5 . A5 . G5 . . . . . . . " BAR
        "G#5 . . . B5 . . . C#6 . . . E6 . . . " BAR "A6 . G6 . E6 . C#6 . A5 . G5 . E5 . C#5 . ",
        OFF("D4m") BAR OFF("D4m") BAR OFF("Bb3M") BAR OFF("A37") BAR OFF("D4m") BAR OFF("G3m") BAR OFF2("Bb3M", "A37") BAR OFF("D4m") BAR
        OFF("G3m") BAR OFF("D4m") BAR OFF("G3m") BAR OFF("A37") BAR OFF("Bb3M") BAR OFF("G3m") BAR OFF2("E37", "A37") BAR OFF("A37"),
        Q4("D3", "C3", "Bb2", "A2") BAR Q4("D3", "E3", "F3", "A2") BAR Q4("Bb2", "D3", "F3", "D3") BAR Q4("A2", "C#3", "E3", "C#3") BAR
        Q4("D3", "C3", "Bb2", "A2") BAR Q4("G2", "A2", "Bb2", "B2") BAR "Bb2 . . . F2 . . . A2 . . . E2 . . . " BAR
        "D3 . . . A2 . . . D2 . D2 . F2 . A2 . " BAR
        Q4("G2", "Bb2", "D3", "Bb2") BAR Q4("D3", "C3", "A2", "F#2") BAR Q4("G2", "D3", "G2", "G#2") BAR Q4("A2", "E2", "G2", "A2") BAR
        Q4("Bb2", "F2", "Bb2", "A2") BAR Q4("G2", "D3", "Bb2", "F2") BAR "E2 . . . B2 . . . A2 . . . E2 . . . " BAR
        "A2 . . . C#3 . . . E3 . . . A2 . . . ",
        "kc . x . . . x g k . x . s . x . " BAR "k . x . . . x g k . x . s . x . " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "k . x . s . x . k . s g s . s s " BAR
        "kc . x . . . x g k . x . s . x . " BAR "k . x . . . x g k . x . s . x . " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "k . x . s . x . k . s g s . s s ",
        REST16 BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "D5*16 " BAR "F5*16 " BAR "D5*16 " BAR "C#5*16 " BAR "F5*16 " BAR "D5*16 " BAR "D5*8 C#5*8 " BAR "C#5*16 " } },
    [BGM_FOOD] = {
        "냠냠 왈츠", "음식 골라 먹기", "빠른 쿵짝짝 위로 밝고 귀엽게 도는 3박자", "음식 골라 먹기",
        176, 3, 2, 16, 7, 0.5f, 0.0f, C_STAB, 0.25f, 0.85f, 0.5f, 0.7f, {
        "D5 - G5 A5 B5 - " BAR "A5 - G5 - D5 - " BAR "E5 - G5 A5 C6 - " BAR "B5 - - - . . " BAR
        "A5 - F#5 G5 A5 - " BAR "D6 - C6 - A5 - " BAR "B5 - G5 A5 B5 D6 " BAR "G6 - - - . . " BAR
        "E6 - D6 - B5 - " BAR "G5 - A5 B5 E6 - " BAR "E6 - D6 - C6 - " BAR "G5 - - - . . " BAR
        "C#6 - B5 - A5 G5 " BAR "F#5 - A5 - C6 - " BAR "B5 - D6 - B5 G5 " BAR "G5 - - - D5 . ",
        OP("G3M") BAR OP("G3M") BAR OP("C4M") BAR OP("G3M") BAR OP("D4M") BAR OP("D4M") BAR OP("G3M") BAR OP("G3M") BAR
        OP("E4m") BAR OP("E4m") BAR OP("C4M") BAR OP("C4M") BAR OP("A37") BAR OP("D47") BAR OP("G3M") BAR OP("G3M"),
        "G2 - . . D3 . " BAR "G2 - . . D3 . " BAR "C3 - . . G2 . " BAR "G2 - A2 - B2 - " BAR
        "D3 - . . A2 . " BAR "D3 - . . A2 . " BAR "G2 - . . D3 . " BAR "G2 - F#2 - E2 - " BAR
        "E2 - . . B2 . " BAR "E2 - . . B2 . " BAR "C3 - . . G2 . " BAR "C3 - B2 - A2 - " BAR
        "A2 - . . E2 . " BAR "D3 - . . A2 . " BAR "G2 - . . D3 . " BAR "G2 - D3 - B2 - ",
        "kc . x . s x " BAR "k . x . s x " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "k . s s s s " BAR
        "kc . x . s x " BAR "k . x . s x " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "k . s s s s ",
        REST6 BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "B4 - - - G4 - " BAR "B4 - - - E5 - " BAR "G4 - - - E4 - " BAR "E4 - - - - - " BAR
        "E5 - - - C#5 - " BAR "D5 - - - C5 - " BAR "D5 - - - B4 - " BAR "B4 - - - - - " } },
    [BGM_FLAP] = {
        "높은 하늘", "플래핑 플라이", "반짝이는 분산화음 위로 높게 미끄러지는 가락", "플래핑 플라이",
        162, 4, 4, 16, 9, 0.5f, 0.0f, C_ARP, 0.125f, 0.9f, 0.7f, 0.6f, {
        "E6 - - - C#6 - - - A5 - - - B5 - C#6 - " BAR "G#6 - - - E6 - - - C#6 - - - - - . . " BAR
        "F#6 - - - A6 - - - F#6 - E6 - D6 - - - " BAR "E6 - - - B5 - - - G#5 - - - B5 - . . " BAR
        "C#6 - - - E6 - - - A6 - - - G#6 - F#6 - " BAR "F#6 - - - C#6 - - - A5 - - - C#6 - . . " BAR
        "D6 - - - F#6 - - - B6 - - - A6 - G#6 - " BAR "E6 - - - - - - - G#5 - - - B5 - D6 - " BAR
        "F#6 - E6 - D6 - E6 - F#6 - A6 - - - . . " BAR "G#6 - F#6 - E6 - F#6 - G#6 - B6 - - - . . " BAR
        "E6 - - - C#6 - - - G#5 - - - C#6 - E6 - " BAR "F#6 - - - - - - - E6 - C#6 - A5 - - - " BAR
        "A5 - D6 - F#6 - A6 - G#6 - F#6 - E6 - D6 - " BAR "E6 - - - B5 - - - G#5 - B5 - E6 - G#6 - " BAR
        "A6 - - - F#6 - - - D6 - - - B5 - - - " BAR "E6 - - - - - - - B5 . C#6 . D6 . E6 . ",
        "A4M*16 " BAR "C#4m*16 " BAR "D4M*16 " BAR "E4M*16 " BAR "A4M*16 " BAR "F#4m*16 " BAR "B3m*16 " BAR "E47*16 " BAR
        "D4M*16 " BAR "E4M*16 " BAR "C#4m*16 " BAR "F#4m*16 " BAR "D4M*16 " BAR "E4M*16 " BAR "D4M*16 " BAR "E47*16 ",
        ALT("A2", "A3") BAR ALT("C#2", "C#3") BAR ALT("D2", "D3") BAR ALT("E2", "E3") BAR ALT("A2", "A3") BAR ALT("F#2", "F#3") BAR
        ALT("B1", "B2") BAR "E2 . E3 . E2 . E3 . B2 . G#2 . E2 . G#2 . " BAR
        ALT("D2", "D3") BAR ALT("E2", "E3") BAR ALT("C#2", "C#3") BAR ALT("F#2", "F#3") BAR ALT("D2", "D3") BAR ALT("E2", "E3") BAR
        ALT("D2", "D3") BAR "E2 . E3 . D3 . B2 . G#2 . E2 . G#2 . B2 . ",
        "kc . x . s . x x k . x k s . x . " BAR "k . x . s . x x k . x k s . x . " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "k . x . s . x x s s s s s s s s " BAR
        "kc . x . s . x x k . x k s . x . " BAR "k . x . s . x x k . x k s . x . " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "k . x . s . x x s s s s s s s s ",
        REST16 BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "A4*16 " BAR "B4*16 " BAR "G#4*16 " BAR "A4*16 " BAR "F#4*16 " BAR "G#4*16 " BAR "F#4*16 " BAR "G#4*16 " } },
    [BGM_WEB] = {
        "끝없는 오르막", "거미줄 탈출", "마디마다 한 계단씩 오르다가 꼭대기에서 크게 노래하는 곡", "거미줄 탈출",
        156, 4, 4, 16, 11 + 12, 0.25f, 0.0f, C_ARP, 0.25f, 0.85f, 0.7f, 0.5f, {
        "B4 . D5 . F#5 - - - D5 . F#5 . B5 - - - " BAR "C#5 . F#5 . A#5 - - - F#5 . A#5 . C#6 - - - " BAR
        "D5 . F#5 . A5 - - - F#5 . A5 . D6 - - - " BAR "E5 . G5 . B5 - - - G5 . B5 . E6 - - - " BAR
        "F#5 . A#5 . C#6 - - - A#5 . C#6 . F#6 - - - " BAR "G5 . B5 . D6 - - - B5 . D6 . G6 - - - " BAR
        "A5 . C#6 . E6 - - - C#6 . E6 . A6 - - - " BAR "A#5 . C#6 . F#6 - - - E6 - D6 - C#6 - A#5 - " BAR
        "D6 - - - B5 - - - G5 - B5 - D6 - G6 - " BAR "E6 - - - C#6 - - - A5 - C#6 - E6 - A6 - " BAR
        "F#6 - - - - - E6 - D6 - C#6 - A#5 - - - " BAR "B5 - - - - - - - D6 . C#6 . B5 . A5 . " BAR
        "B5 . D6 . G6 - - - F#6 . E6 . D6 - - - " BAR "C#6 . E6 . A6 - - - G6 . F#6 . E6 - - - " BAR
        "A#5 . C#6 . F#6 . A#6 . C#7 - - - - - - - " BAR "C#7 . B6 . A#6 . F#6 . E6 . C#6 . A#5 . F#5 . ",
        "B3m*16 " BAR "F#3M*16 " BAR "D4M*16 " BAR "E4m*16 " BAR "F#4M*16 " BAR "G4M*16 " BAR "A4M*16 " BAR "F#4M*16 " BAR
        "G4M*16 " BAR "A4M*16 " BAR "F#4M*16 " BAR "B3m*16 " BAR "G4M*16 " BAR "A4M*16 " BAR "F#4M*16 " BAR "F#47*16 ",
        P8("B2") BAR P8("C#3") BAR P8("D3") BAR P8("E3") BAR P8("F#3") BAR P8("G3") BAR P8("A3") BAR P8("A#3") BAR
        ALT("G2", "G3") BAR ALT("A2", "A3") BAR ALT("F#2", "F#3") BAR ALT("B1", "B2") BAR ALT("G2", "G3") BAR ALT("A2", "A3") BAR
        ALT("F#2", "F#3") BAR "F#2 . F#3 . E3 . C#3 . A#2 . F#2 . C#2 . F#2 . ",
        "kc . x . s . x . k . x k s . x x " BAR "k . x . s . x . k . x k s . x x " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "k . s . s . s s s s s s s s s s " BAR
        "kc . x . s . x . k . x k s . x x " BAR "k . x . s . x . k . x k s . x x " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "k . s . s . s s s s s s s s s s ",
        REST16 BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "B4*16 " BAR "C#5*16 " BAR "A#4*16 " BAR "D5*16 " BAR "B4*16 " BAR "C#5*16 " BAR "C#5*16 " BAR "A#4*16 " } },
    [BGM_BOAT] = {
        "노 젓는 노래", "보트 탈출", "물결 같은 분산화음과 노를 당기는 6/8 박자", "보트 탈출",
        116, 2, 3, 16, 10, 0.25f, 0.0f, C_ARP, 0.5f, 0.9f, 0.8f, 0.8f, {
        "F5 - Bb5 D6 - C6 " BAR "Bb5 - - - - . " BAR "G5 - Bb5 Eb6 - D6 " BAR "D6 - - C6 - . " BAR
        "C6 - F6 A6 - G6 " BAR "F6 - Eb6 C6 - . " BAR "D6 - F6 Bb6 - A6 " BAR "Bb6 - - - - . " BAR
        "G6 - F6 D6 - Bb5 " BAR "D6 - - G5 - . " BAR "Eb6 - D6 Bb5 - G5 " BAR "Bb5 - - - - . " BAR
        "C6 - Eb6 G6 - F6 " BAR "F6 - Eb6 C6 - A5 " BAR "Bb5 - D6 F6 - D6 " BAR "Bb5 - - - . . ",
        "Bb3M*6 " BAR "Bb3M*6 " BAR "Eb4M*6 " BAR "Bb3M*6 " BAR "F3M*6 " BAR "F37*6 " BAR "Bb3M*6 " BAR "Bb3M*6 " BAR
        "G3m*6 " BAR "G3m*6 " BAR "Eb4M*6 " BAR "Eb4M*6 " BAR "C4m*6 " BAR "F37*6 " BAR "Bb3M*6 " BAR "Bb3M*6 ",
        ST("Bb2", "F2") BAR ST("Bb2", "F2") BAR ST("Eb2", "Bb2") BAR ST("Bb2", "F2") BAR ST("F2", "C3") BAR ST("F2", "C3") BAR
        ST("Bb2", "F2") BAR "Bb2 - A2 G2 - F2 " BAR
        ST("G2", "D3") BAR ST("G2", "D3") BAR ST("Eb2", "Bb2") BAR ST("Eb2", "Bb2") BAR ST("C3", "G2") BAR ST("F2", "C3") BAR
        ST("Bb2", "F2") BAR "Bb2 - C3 D3 - F2 ",
        "kc . x s . x " BAR "k . x s . x " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "k . s s g s " BAR
        "kc . x s . x " BAR "k . x s . x " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "k . s s s s ",
        REST6 BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "Bb4*6 " BAR "Bb4*6 " BAR "G4*6 " BAR "G4*6 " BAR "Eb5*6 " BAR "C5*6 " BAR "D5*6 " BAR "D5*6 " } },
    [BGM_RUN] = {
        "쫓고 쫓기는", "초파리 추격, 보스전 1페이즈", "빠른 16분 분산화음과 옥타브 베이스로 쫓기는 단조", "초파리 추격",
        176, 4, 4, 16, 0 + 12, 0.25f, 0.0f, C_ARP, 0.125f, 0.75f, 0.7f, 0.55f, {
        "G5 . G5 . Eb5 . G5 . C6 - - - Bb5 . G5 . " BAR "Ab5 . G5 . F5 . Eb5 . D5 . Eb5 . F5 . . . " BAR
        "C6 . C6 . Ab5 . C6 . Eb6 - - - C6 . Ab5 . " BAR "Bb5 . Ab5 . G5 . F5 . D5 . F5 . Bb5 . . . " BAR
        "G5 . G5 . Eb5 . G5 . C6 - - - D6 . Eb6 . " BAR "D6 . C6 . Bb5 . G5 . Eb5 - - - G5 . . . " BAR
        "F5 . Ab5 . C6 . F6 . Eb6 . C6 . Ab5 . F5 . " BAR "G5 . B5 . D6 . F6 . G6 - - - - - . . " BAR
        "C6 - - - Eb6 - - - Ab6 - - - G6 - Eb6 - " BAR "D6 - - - F6 - - - Bb6 - - - Ab6 - F6 - " BAR
        "G6 - - - - - F6 - Eb6 - D6 - Bb5 - - - " BAR "C6 - - - - - - - G5 . Ab5 . Bb5 . B5 . " BAR
        "C6 . Eb6 . Ab6 . Eb6 . C6 . Eb6 . Ab6 . Bb6 . " BAR "D6 . F6 . Bb6 . F6 . D6 . F6 . Bb6 . C7 . " BAR
        "B6 - - - G6 - - - D6 - - - B5 - - - " BAR "G5 . G5 . G5 . G5 . F6 . D6 . B5 . G5 . ",
        "C4m*16 " BAR "C4m*16 " BAR "Ab3M*16 " BAR "Bb3M*16 " BAR "C4m*16 " BAR "C4m*16 " BAR "F3m*16 " BAR "G3M*16 " BAR
        "Ab3M*16 " BAR "Bb3M*16 " BAR "Eb4M*16 " BAR "C4m*16 " BAR "Ab3M*16 " BAR "Bb3M*16 " BAR "G3M*16 " BAR "G37*16 ",
        ALT("C2", "C3") BAR "% " BAR ALT("Ab1", "Ab2") BAR ALT("Bb1", "Bb2") BAR ALT("C2", "C3") BAR "% " BAR ALT("F2", "F3") BAR
        ALT("G1", "G2") BAR ALT("Ab1", "Ab2") BAR ALT("Bb1", "Bb2") BAR ALT("Eb2", "Eb3") BAR ALT("C2", "C3") BAR ALT("Ab1", "Ab2") BAR
        ALT("Bb1", "Bb2") BAR ALT("G1", "G2") BAR "G1 . G2 . F2 . D2 . B1 . D2 . G1 . B1 . ",
        "kc x h k s x h x k x h k s x h x " BAR "k x h k s x h x k x h k s x h x " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "k x h k s x s s k s s s s s s s " BAR
        "kc x h k s x h x k x h k s x h x " BAR "k x h k s x h x k x h k s x h x " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "k x h k s x s s k s s s s s s s ",
        REST16 BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "Eb5*16 " BAR "F5*16 " BAR "G5*16 " BAR "Eb5*16 " BAR "Eb5*16 " BAR "F5*16 " BAR "D5*16 " BAR "F5*16 " } },
    [BGM_FIGHT] = {
        "거대한 날개", "보스전 2페이즈 3D 싸움", "말발굽 베이스와 끊어 치는 화음 위로 몰아치는 무거운 단조", NULL,
        172, 4, 4, 16, 6 + 12, 0.5f, 0.0f, C_STAB, 0.25f, 0.9f, 0.5f, 0.6f, {
        "F#5 - - - - - C#6 - - - - - A5 - B5 - " BAR "C#6 - - - - - E6 - - - D6 - C#6 - B5 - " BAR
        "A5 - - - - - F#5 - - - - - A5 - D6 - " BAR "E6 - - - - - - - G#5 - B5 - E6 - D6 - " BAR
        "F#6 - - - - - E6 - - - - - C#6 - A5 - " BAR "B5 - - - C#6 - - - A5 - - - F#5 - - - " BAR
        "D6 - - - - - B5 - - - - - F#5 - B5 - " BAR "E#5 - - - G#5 - - - C#6 - - - E#6 - - - " BAR
        "F#5 - - - A5 - - - D6 - - - C#6 - A5 - " BAR "G#5 - - - B5 - - - E6 - - - D6 - B5 - " BAR
        "C#6 - - - - - B5 - G#5 - - - E5 - - - " BAR "F#5 - - - - - - - A5 . G#5 . F#5 . E5 . " BAR
        "D6 - - - - - C#6 - B5 - - - F#5 - - - " BAR "E#5 - - - G#5 - - - B5 - - - C#6 - - - " BAR
        "D6 . C#6 . A5 . F#5 . D6 . E6 . F#6 . A6 . " BAR "G#6 - - - E#6 - - - C#6 . G#5 . E#5 . C#5 . ",
        STAB("F#3m") BAR "% " BAR STAB("D3M") BAR STAB("E3M") BAR STAB("F#3m") BAR "% " BAR STAB("B3m") BAR STAB("C#37") BAR
        STAB("D3M") BAR STAB("E3M") BAR STAB("C#3m") BAR STAB("F#3m") BAR STAB("B3m") BAR STAB("C#37") BAR STAB("D3M") BAR STAB("C#37"),
        GAL("F#2") BAR "% " BAR GAL("D2") BAR GAL("E2") BAR GAL("F#2") BAR "% " BAR GAL("B1") BAR GAL("C#2") BAR
        GAL("D2") BAR GAL("E2") BAR GAL("C#2") BAR GAL("F#2") BAR GAL("B1") BAR GAL("C#2") BAR GAL("D2") BAR
        "C#2 . C#2 C#2 C#2 . C#3 C#3 G#2 . G#2 G#2 E#2 . E#2 E#2 ",
        "kc . k . s . . k k . k . s . s s " BAR "k . k . s . . k k . k . s . s s " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "k k s . k k s . s s s s s s s s " BAR
        "kc . k . s . . k k . k . s . s s " BAR "k . k . s . . k k . k . s . s s " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "k k s . k k s . s s s s s s s s ",
        REST16 BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "A4*16 " BAR "B4*16 " BAR "G#4*16 " BAR "A4*16 " BAR "F#4*16 " BAR "G#4*16 " BAR "A4*16 " BAR "G#4*16 " } },
    [BGM_JUDGE] = {
        "두근두근 판정", "판정(점수를 세는 동안, 관전)", "째깍이는 하이햇과 8분 베이스로 조이는 기다림", NULL,
        132, 4, 4, 4, 9 + 12, 0.125f, 0.0f, C_ARP, 0.25f, 0.6f, 0.6f, 0.5f, {
        "E5 . . . E5 . . . F5 . . . E5 . . . " BAR "E5 . . . E5 . . . G5 . . . F5 . . . " BAR
        "E5 . . . E5 . . . A5 . . . G#5 . . . " BAR "B5 - - - - - - - G#5 - - - E5 - - - ",
        "A3m*16 " BAR "F3M*16 " BAR "D4m*16 " BAR "E37*16 ",
        P8("A2") BAR P8("F2") BAR P8("D2") BAR P8("E2"),
        "x . h . x . h . x . h . x . h . " BAR "% " BAR "% " BAR "x . h . x . h . s s s s s s s s ",
        NULL } },
    [BGM_WIN] = {
        "해냈다", "판정(이김, 비겨서 통과)", "밝게 뛰어오르는 장조", NULL,
        150, 4, 4, 4, 0, 0.25f, 0.0f, C_ARP, 0.125f, 0.85f, 0.7f, 0.6f, {
        "C5 . E5 . G5 . C6 - - - G5 . C6 . E6 . " BAR "F6 - - - C6 - A5 - F5 . A5 . C6 - - - " BAR
        "B5 - - - D6 - - - G6 - F6 - D6 - B5 - " BAR "C6 - - - G5 - E5 - C6 - - - . . . . ",
        "C4M*16 " BAR "F4M*16 " BAR "G47*16 " BAR "C4M*16 ",
        ALT("C3", "G2") BAR ALT("F2", "C3") BAR ALT("G2", "D3") BAR ALT("C3", "G2"),
        "kc x h x s x h x k x h x s x h h " BAR "k x h x s x h x k x h x s x h h " BAR "% " BAR "k x h x s x h x k . s s s s s s ",
        "E5*8 G5*8 " BAR "F5*8 A5*8 " BAR "D5*8 F5*8 " BAR "E5*8 G5*8 " } },
    [BGM_LOSE] = {
        "다음엔 꼭", "판정(짐)", "한숨 쉬듯 내려오지만 처지지 않는 단조", NULL,
        126, 4, 4, 4, 7 + 12, 0.5f, 0.0f, C_ARP, 0.25f, 0.9f, 0.7f, 0.6f, {
        "D5 - - - C5 - Bb4 - A4 - - - G4 - - - " BAR "Eb5 - - - D5 - C5 - Bb4 - - - A4 - - - " BAR
        "F#4 - A4 - C5 - Eb5 - D5 - - - C5 - A4 - " BAR "G4 - - - - - - - Bb4 . A4 . G4 . F#4 . ",
        "G3m*16 " BAR "C4m*16 " BAR "D47*16 " BAR "G3m*16 ",
        ALT("G2", "D3") BAR ALT("C3", "G2") BAR ALT("D3", "A2") BAR "G2 . D3 . G2 . D3 . G2 . A2 . Bb2 . F#2 . ",
        "k . x . s . x . k . x . s . x . " BAR "% " BAR "% " BAR "k . x . s . x . k . s . s s s s ",
        "Bb4*16 " BAR "G4*16 " BAR "F#4*16 " BAR "D4*16 " } },
    [BGM_AWARD] = {
        "숨은 보너스 쇼", "숨은 보너스 시상", "막이 오르는 스윙", NULL,
        138, 4, 3, 4, 3, 0.25f, 0.0f, C_STAB, 0.5f, 0.85f, 0.4f, 0.8f, {
        "Eb5 - G5 Bb5 - . G5 - Bb5 Eb6 - . " BAR "C6 - . Ab5 - C6 Eb6 - . C6 - . " BAR
        "D6 - . Bb5 - D6 F6 - . D6 - Bb5 " BAR "Eb6 - - - - . Bb5 - . G5 - . ",
        SH1("Eb4M") BAR SH1("Ab3M") BAR SH1("Bb37") BAR SH1("Eb4M"),
        BS4("Eb2", "G2", "Bb2", "G2") BAR BS4("Ab2", "C3", "Eb3", "C3") BAR BS4("Bb2", "D3", "F3", "D3") BAR "Eb3 - . Bb2 - . Eb2 - - - - . ",
        "kc . o s . h k . o s . h " BAR "k . o s . h k . o s . h " BAR "% " BAR "k . o s . h k . s s s s ",
        NULL } },
    [BGM_GATE_GO] = {
        "진출!", "갈림길(보스전 진출)", "힘차게 솟아오르는 장조", NULL,
        160, 4, 4, 4, 2, 0.5f, 0.0f, C_ARP, 0.125f, 0.9f, 0.7f, 0.6f, {
        "A4 . D5 . F#5 . A5 - - - - - . . . . " BAR "B5 . A5 . G5 . B5 - - - - - . . . . " BAR
        "C#6 . B5 . A5 . C#6 . E6 - - - - - . . " BAR "F#6 - - - - - - - D6 - - - - - . . ",
        "D4M*16 " BAR "G4M*16 " BAR "A4M*16 " BAR "D4M*16 ",
        P8("D3") BAR P8("G2") BAR P8("A2") BAR P8("D3"),
        "kc . h . s . h . k . h . s . s s " BAR "k . h . s . h . k . h . s . s s " BAR "% " BAR "k . s . s . s . s s s s s s s s ",
        "F#4*16 " BAR "D4*16 " BAR "E4*16 " BAR "F#4*16 " } },
    [BGM_GATE_FAIL] = {
        "아쉬운 갈림길", "갈림길(아무도 못 감)", "내려앉지만 걸음은 이어지는 3박자 단조", NULL,
        124, 3, 2, 4, 5 + 12, 0.125f, 0.0f, C_ARP, 0.25f, 0.9f, 0.8f, 0.9f, {
        "C5 - - - Ab4 - " BAR "Bb4 - - - F4 - " BAR "G4 - - - E4 - " BAR "F4 - - - - - ",
        "F3m*6 " BAR "Bb3m*6 " BAR "C47*6 " BAR "F3m*6 ",
        "F2 - . . C3 . " BAR "Bb2 - . . F2 . " BAR "C3 - . . G2 . " BAR "F2 - . . C3 . ",
        "k . x . s . " BAR "% " BAR "% " BAR "k . s . s s ",
        "Ab4*6 " BAR "Db5*6 " BAR "Bb4*6 " BAR "Ab4*6 " } },
    [BGM_WARN] = {
        "경보", "보스전 등장 컷(WARNING)", "반음을 오가는 경보와 말발굽", NULL,
        184, 4, 4, 2, 4 + 12, 0.5f, 0.0f, C_STAB, 0.25f, 0.9f, 0.95f, 0.6f, {
        "B5 - - - C6 - - - B5 - - - C6 - - - " BAR "B5 - - - C6 - - - D6 - - - C6 - - - ",
        "E35*16 " BAR "E35*8 F35*8 ",
        GAL("E2") BAR GAL("E2"),
        "kc . . k k . . k k . . k s . s . " BAR "k . . k k . . k s s s s s s s s ",
        NULL } },
    [BGM_BOSS_WIN] = {
        "초파리를 잡았다", "3D 싸움 이김", "크게 울리는 승리의 장조", NULL,
        152, 4, 4, 4, 7, 0.5f, 0.0f, C_ARP, 0.125f, 0.9f, 0.7f, 0.6f, {
        "D5 - G5 - B5 - D6 - - - B5 - D6 - G6 - " BAR "E6 - - - - - C6 - E6 - G6 - - - E6 - " BAR
        "F#6 - - - D6 - A5 - D6 - F#6 - A6 - - - " BAR "G6 - - - - - - - D6 - B5 - G5 - - - ",
        "G4M*16 " BAR "C4M*16 " BAR "D4M*16 " BAR "G4M*16 ",
        ALT("G2", "D3") BAR ALT("C3", "G2") BAR ALT("D3", "A2") BAR ALT("G2", "D3"),
        "kc . h . s . h . k k h . s . h . " BAR "k . h . s . h . k k h . s . h . " BAR "% " BAR "k . s . k . s . k s s s s s s s ",
        "B4*16 " BAR "C5*16 " BAR "A4*16 " BAR "B4*16 " } },
    [BGM_BOSS_LOSE] = {
        "날아가 버렸다", "3D 싸움 짐", "어둡지만 다시 일어서는 걸음의 단조", NULL,
        120, 4, 4, 4, 2 + 12, 0.5f, 0.0f, C_ARP, 0.25f, 0.9f, 0.7f, 0.7f, {
        "A4 - - - F4 - - - D4 - F4 - A4 - - - " BAR "Bb4 - - - G4 - - - D4 - G4 - Bb4 - - - " BAR
        "C#5 - - - A4 - - - E4 - G4 - A4 - G4 - " BAR "F4 - - - E4 - - - D4 - - - - - . . ",
        "D4m*16 " BAR "G3m*16 " BAR "A37*16 " BAR "D4m*16 ",
        ALT("D2", "A2") BAR ALT("G2", "D3") BAR ALT("A2", "E2") BAR ALT("D2", "A2"),
        "k . x . s . x . k . x . s . x . " BAR "% " BAR "% " BAR "k . x . s . x . k . s . s . s . ",
        NULL } },
    [BGM_DRUMROLL] = {
        "두구두구 밑소리", "1등 발표(북이 치는 동안)", "타악 없이 낮게 깔려 마디마다 오르는 지속음", NULL,
        132, 4, 4, 4, 0, 0.5f, 0.0f, C_STAB, 0.5f, 1.0f, 1.0f, 1.0f, {
        "G4*16 " BAR "Ab4*16 " BAR "A4*16 " BAR "B4*16 ",
        "C4M*16 " BAR "Ab3M*16 " BAR "F3M*16 " BAR "G3M*16 ",
        "C3*16 " BAR "% " BAR "% " BAR "% ",
        REST16 BAR "% " BAR "% " BAR "% ",
        NULL } },
    [BGM_RANK] = {
        "오늘의 순위", "최종 랭킹(1등 발표의 쾅 뒤부터)", "가볍게 걸어 나가며 마무리하는 장조", NULL,
        136, 4, 2, 8, 4, 0.25f, 0.0f, C_ARP, 0.25f, 0.9f, 0.7f, 0.7f, {
        "G#5 - - - B5 - E5 - " BAR "F#5 - - - D#5 - B4 - " BAR "E5 - - - G#5 - C#6 - " BAR "B5 - - - A5 - - - " BAR
        "G#5 - B5 - E6 - - - " BAR "D#6 - - - B5 - G#5 - " BAR "A5 - C#6 - B5 - A5 - " BAR "F#5 - - - - - . . ",
        "E4M*8 " BAR "B3M*8 " BAR "C#4m*8 " BAR "A3M*8 " BAR "E4M*8 " BAR "G#3m*8 " BAR "A3M*8 " BAR "B37*8 ",
        A8("E2", "B2", "E3") BAR A8("D#2", "B2", "D#3") BAR A8("C#2", "G#2", "C#3") BAR A8("A1", "E2", "A2") BAR
        A8("E2", "B2", "E3") BAR A8("G#1", "D#2", "G#2") BAR A8("A1", "E2", "A2") BAR A8("B1", "F#2", "B2"),
        "kc x s x k k s x " BAR "k x s x k k s x " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "k x s x s s s s ",
        "B4*8 " BAR "B4*8 " BAR "G#4*8 " BAR "A4*8 " BAR "B4*8 " BAR "B4*8 " BAR "C#5*8 " BAR "A4*8 " } },
};

/* ---- 표 읽기 ---- */
enum { Q_NONE, Q_MAJ, Q_MIN, Q_DOM7, Q_MAJ7, Q_MIN7, Q_DIM, Q_SUS4, Q_POW, Q_AUG, Q_ADD6, Q_ADD9, Q_N };
static const struct { char c; int n; int iv[4]; } QUAL[Q_N] = {
    [Q_MAJ] = { 'M', 3, { 0, 4, 7 } },      [Q_MIN] = { 'm', 3, { 0, 3, 7 } },      [Q_DOM7] = { '7', 4, { 0, 4, 7, 10 } },
    [Q_MAJ7] = { 'j', 4, { 0, 4, 7, 11 } }, [Q_MIN7] = { 'n', 4, { 0, 3, 7, 10 } }, [Q_DIM] = { 'd', 3, { 0, 3, 6 } },
    [Q_SUS4] = { 's', 3, { 0, 5, 7 } },     [Q_POW] = { '5', 3, { 0, 7, 12 } },     [Q_AUG] = { 'a', 3, { 0, 4, 8 } },
    [Q_ADD6] = { '6', 4, { 0, 4, 7, 9 } },  [Q_ADD9] = { '9', 4, { 0, 4, 7, 14 } },
};
static struct { int n; uint8_t s[BGM_LANES][MAXSTEPS]; uint8_t q[MAXSTEPS]; } TAB[BGM_N];
static pthread_once_t load_once = PTHREAD_ONCE_INIT;
static char load_why[200];
static int load_rc;

float bgm_freq(int midi)
{
    return 440.0f * powf(2.0f, (float)(midi - 69) / 12.0f);
}

/* 음 이름 하나(C5, F#4, Bb3)를 MIDI 번호로. 아니면 -1. *end에 읽은 끝 */
static int parse_pitch(const char *p, const char **end)
{
    static const int base[7] = { 9, 11, 0, 2, 4, 5, 7 };          /* A B C D E F G */
    if (*p < 'A' || *p > 'G') return -1;
    int n = base[*p - 'A'];
    p++;
    if (*p == '#') { n++; p++; }
    else if (*p == 'b') { n--; p++; }
    if (*p < '0' || *p > '8') return -1;
    int midi = 12 * (*p - '0' + 1) + n;
    *end = p + 1;
    return midi;
}

static int parse_lane(const song_t *sg, int lane, uint8_t *out, uint8_t *qual, char *why, int cap)
{
    int bar_len = sg->beats * sg->spb, n = 0, bar_at = 0, prev_bar = -1, bar_no = 1;
    const char *p = sg->lane[lane];
    if (!p) {                                        /* 대선율이 없는 곡: 내내 쉼 */
        if (lane != BGM_L_COUNTER) { snprintf(why, (size_t)cap, "갈래 %d가 비었음", lane); return -1; }
        n = bar_len * sg->bars;
        memset(out, 1, (size_t)n);
        return n;
    }
    while (*p) {
        while (*p == ' ') p++;
        if (!*p) break;
        const char *q = p;
        while (*q && *q != ' ') q++;
        char tok[16];
        int tl = (int)(q - p) < 15 ? (int)(q - p) : 15;
        memcpy(tok, p, (size_t)tl);
        tok[tl] = '\0';
        p = q;
        if (strcmp(tok, "|") == 0) {
            if (n - bar_at != bar_len) {
                snprintf(why, (size_t)cap, "갈래 %d의 %d마디가 %d칸(박자로는 %d칸)", lane, bar_no, n - bar_at, bar_len);
                return -1;
            }
            prev_bar = bar_at;
            bar_at = n;
            bar_no++;
            continue;
        }
        if (strcmp(tok, "%") == 0) {
            if (prev_bar < 0 || n + bar_len > MAXSTEPS) { snprintf(why, (size_t)cap, "갈래 %d의 %d마디: 되풀이할 앞 마디가 없음", lane, bar_no); return -1; }
            memmove(out + n, out + prev_bar, (size_t)bar_len);
            if (qual) memmove(qual + n, qual + prev_bar, (size_t)bar_len);
            n += bar_len;
            continue;
        }
        int count = 1;
        char *star = strchr(tok, '*');
        if (star) {
            count = atoi(star + 1);
            *star = '\0';
            if (count < 1 || count > 64) { snprintf(why, (size_t)cap, "갈래 %d의 %d마디: 길이 \"%s\"", lane, bar_no, star + 1); return -1; }
        }
        int first, rest, qv = Q_NONE;
        if (strcmp(tok, "-") == 0) { first = 0; rest = 0; }
        else if (strcmp(tok, ".") == 0) { first = lane == BGM_L_DRUM ? 0 : 1; rest = first; }
        else if (lane == BGM_L_DRUM) {
            first = 0;
            for (const char *c = tok; *c; c++) {
                int bit = *c == 'k' ? BGM_D_KICK : *c == 's' ? BGM_D_SNARE : *c == 'h' ? BGM_D_HAT : *c == 'o' ? BGM_D_OPEN
                        : *c == 'x' ? BGM_D_SOFT : *c == 'g' ? BGM_D_GHOST : *c == 'c' ? BGM_D_CRASH : -1;
                if (bit < 0) { snprintf(why, (size_t)cap, "타악 갈래의 %d마디: 모르는 \"%s\"", bar_no, tok); return -1; }
                first |= bit;
            }
            rest = 0;
        } else {
            const char *e;
            first = parse_pitch(tok, &e);
            if (lane == BGM_L_COMP && first >= 0) {
                for (int k = 1; k < Q_N; k++) if (*e == QUAL[k].c) { qv = k; e++; break; }
                if (qv == Q_NONE) first = -1;        /* 반주는 화음의 꼴이 있어야 한다 */
            }
            if (first < 24 || first > 108 || *e) { snprintf(why, (size_t)cap, "갈래 %d의 %d마디: 모르는 음 \"%s\"", lane, bar_no, tok); return -1; }
            rest = 0;
        }
        for (int i = 0; i < count; i++) {
            if (n >= MAXSTEPS) { snprintf(why, (size_t)cap, "갈래 %d가 %d칸을 넘음", lane, MAXSTEPS); return -1; }
            if (qual) qual[n] = (uint8_t)(i == 0 ? qv : Q_NONE);
            out[n++] = (uint8_t)(i == 0 ? first : rest);
        }
    }
    if (n - bar_at != bar_len) {
        snprintf(why, (size_t)cap, "갈래 %d의 %d마디(끝)가 %d칸(박자로는 %d칸)", lane, bar_no, n - bar_at, bar_len);
        return -1;
    }
    if (n != bar_len * sg->bars) {
        snprintf(why, (size_t)cap, "갈래 %d가 %d마디(곡은 %d마디)", lane, n / bar_len, sg->bars);
        return -1;
    }
    return n;
}

static void load_all(void)
{
    load_rc = 0;
    for (int t = 1; t < BGM_N; t++) {
        const song_t *sg = &SONGS[t];
        char why[160] = "";
        int n = -1;
        for (int l = 0; l < BGM_LANES; l++) {
            int k = parse_lane(sg, l, TAB[t].s[l], l == BGM_L_COMP ? TAB[t].q : NULL, why, sizeof why);
            if (k < 0 || (n >= 0 && k != n)) { n = -1; break; }
            n = k;
        }
        TAB[t].n = n > 0 ? n : 0;
        if (n <= 0 && load_rc == 0) {
            snprintf(load_why, sizeof load_why, "%s: %s", sg->name ? sg->name : "?", why[0] ? why : "갈래의 길이가 다름");
            load_rc = -1;
        }
    }
}

int bgm_load(char *why, int cap)
{
    pthread_once(&load_once, load_all);
    if (why && cap > 0) snprintf(why, (size_t)cap, "%s", load_why);
    return load_rc;
}

int bgm_lane(int track, int lane, const uint8_t **steps)
{
    bgm_load(NULL, 0);
    if (track <= BGM_NONE || track >= BGM_N || lane < 0 || lane >= BGM_LANES) return 0;
    if (steps) *steps = TAB[track].s[lane];
    return TAB[track].n;
}

bgm_info_t bgm_info(int track)
{
    bgm_info_t i = { "없음", "", "", 0, 0, 0, 0, 0 };
    if (track <= BGM_NONE || track >= BGM_N) return i;
    const song_t *s = &SONGS[track];
    return (bgm_info_t){ s->name, s->where, s->mood, s->bpm, s->beats, s->spb, s->bars, s->key };
}

const char *bgm_key_name(int key)
{
    static const char *maj[12] = { "다장조", "올림다장조", "라장조", "내림마장조", "마장조", "바장조", "올림바장조", "사장조",
                                    "내림가장조", "가장조", "내림나장조", "나장조" };
    static const char *min[12] = { "다단조", "올림다단조", "라단조", "내림마단조", "마단조", "바단조", "올림바단조", "사단조",
                                    "올림사단조", "가단조", "내림나단조", "나단조" };
    if (key < 0 || key >= 24) return "?";
    return key < 12 ? maj[key] : min[key - 12];
}

/* ---- 받은 곡 ---- */
#define FILE_XF   0.3                /* 되풀이 이음매에서 겹쳐 잇는 길이(초) */
#define FILE_GAIN 0.13f              /* 받은 곡의 음량(파일은 실효 크기 0.12로 맞춰 두었다). 합성 곡과 비슷한 크기 */

static const struct { int track; const char *file, *title; } FILE_MAP[] = {
    { BGM_TITLE, "lobby", "Summer Sunday - celestialghost8 (CC0)" },
    { BGM_FOOD,  "food",  "Jump and Run (8-bit) - bart (CC-BY 3.0)" },
    { BGM_WEB,   "web",   "Backup Plan - Zane Little Music (CC0)" },
    { BGM_RUN,   "chase", "Space Dimensions (8bit/Retro Version) - Matthew Pablo (CC-BY 3.0)" },
    { BGM_FIGHT, "fight", "Space Boss Battle Theme - Matthew Pablo (CC-BY 3.0)" },
};
typedef struct {
    uint8_t *data;                   /* ADPCM 바이트(머리 다음부터) */
    uint32_t rate, n, loop, xf;      /* 표본율, 표본 수, 되풀이 시작, 겹쳐 잇는 표본 수 */
    int pred0, idx0, predl, idxl;    /* 처음과 되풀이 시작의 풀기 상태 */
    int16_t *tail;                   /* 끝의 xf표본: 끝과 되풀이 시작 바로 앞을 겹쳐 이은 것 */
    const char *title;
} file_t;
static file_t FILES[BGM_N];
static atomic_int FILES_READY, FILES_USE = 1;
static const int ADPCM_STEP[89] = { 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80,
    88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060,
    1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630,
    9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767 };
static const int ADPCM_IDX[16] = { -1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8 };

/* 표본 i 하나를 푼다(pred, idx를 옮긴다) */
static int adpcm_next(const uint8_t *d, uint32_t i, int *pred, int *idx)
{
    int code = (d[i >> 1] >> ((i & 1) * 4)) & 15, step = ADPCM_STEP[*idx], dq = step >> 3;
    if (code & 4) dq += step;
    if (code & 2) dq += step >> 1;
    if (code & 1) dq += step >> 2;
    int p = *pred + ((code & 8) ? -dq : dq);
    *pred = p > 32767 ? 32767 : p < -32768 ? -32768 : p;
    int k = *idx + ADPCM_IDX[code];
    *idx = k < 0 ? 0 : k > 88 ? 88 : k;
    return *pred;
}

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

/* 파일 하나를 읽어 f를 채운다. 0이면 됐다 */
static int file_read(const char *path, file_t *f)
{
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;
    uint8_t h[20];
    if (fread(h, 1, sizeof h, fp) != sizeof h || memcmp(h, "SSPM", 4) != 0) { fclose(fp); return -1; }
    uint32_t rate = le32(h + 4), n = le32(h + 8), loop = le32(h + 12), xf = (uint32_t)(FILE_XF * rate);
    if (rate < 8000 || rate > 48000 || n < rate * 4 || n > rate * 600u || loop < xf || loop + xf * 2 > n) { fclose(fp); return -1; }
    size_t bytes = (n + 1) / 2;
    uint8_t *d = malloc(bytes);
    int16_t *pcm = malloc((size_t)n * sizeof(int16_t));
    int16_t *tail = malloc((size_t)xf * sizeof(int16_t));
    if (!d || !pcm || !tail || fread(d, 1, bytes, fp) != bytes) { fclose(fp); free(d); free(pcm); free(tail); return -1; }
    fclose(fp);
    /* 한 번 끝까지 풀어 되풀이 시작의 상태를 알아 두고, 끝의 xf표본을 되풀이 시작 바로 앞과 겹쳐 잇는다 */
    int pred = (int16_t)(h[16] | h[17] << 8), idx = h[18] > 88 ? 88 : h[18];
    f->pred0 = pred;
    f->idx0 = idx;
    for (uint32_t i = 0; i < n; i++) {
        if (i == loop) { f->predl = pred; f->idxl = idx; }
        pcm[i] = (int16_t)adpcm_next(d, i, &pred, &idx);
    }
    for (uint32_t i = 0; i < xf; i++) {
        double t = (i + 0.5) / xf;
        double v = pcm[n - xf + i] * (1.0 - t) + pcm[loop - xf + i] * t;   /* 고른 구간은 서로 닮아서 곧은 넘김이 크기를 지킨다 */
        tail[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : lrint(v));
    }
    free(pcm);
    f->data = d;
    f->tail = tail;
    f->rate = rate;
    f->n = n;
    f->loop = loop;
    f->xf = xf;
    return 0;
}

int bgm_files_load(void)
{
    static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&mu);
    int got = 0;
    if (atomic_load(&FILES_READY)) {
        for (int t = 0; t < BGM_N; t++) got += FILES[t].data != NULL;
        pthread_mutex_unlock(&mu);
        return got;
    }
    char exe[1024], base[1100] = "", path[1200];
    ssize_t k = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (k > 0) {
        exe[k] = '\0';
        char *slash = strrchr(exe, '/');
        if (slash) { *slash = '\0'; snprintf(base, sizeof base, "%s/../../", exe); }
    }
    for (size_t i = 0; i < sizeof FILE_MAP / sizeof FILE_MAP[0]; i++) {
        file_t *f = &FILES[FILE_MAP[i].track];
        snprintf(path, sizeof path, "ui/assets/bgm/%s.bgm", FILE_MAP[i].file);
        int r = file_read(path, f);
        if (r != 0 && base[0]) {
            snprintf(path, sizeof path, "%sui/assets/bgm/%s.bgm", base, FILE_MAP[i].file);
            r = file_read(path, f);
        }
        if (r == 0) { f->title = FILE_MAP[i].title; got++; }
    }
    atomic_store_explicit(&FILES_READY, 1, memory_order_release);   /* 소리 스레드는 이 뒤로만 FILES를 본다 */
    pthread_mutex_unlock(&mu);
    return got;
}

void bgm_files_use(int on)
{
    atomic_store(&FILES_USE, on ? 1 : 0);
}

int bgm_has_file(int track)
{
    return track > BGM_NONE && track < BGM_N && atomic_load_explicit(&FILES_READY, memory_order_acquire) &&
           atomic_load(&FILES_USE) && FILES[track].data != NULL;
}

const char *bgm_file_title(int track)
{
    return bgm_has_file(track) ? FILES[track].title : NULL;
}

int bgm_file_loop(int track, uint32_t *rate, uint32_t *n, uint32_t *loop)
{
    if (!bgm_has_file(track)) return 0;
    if (rate) *rate = FILES[track].rate;
    if (n) *n = FILES[track].n;
    if (loop) *loop = FILES[track].loop;
    return 1;
}

/* 받은 곡의 다음 표본(-1~1). 끝의 겹쳐 이은 곳은 미리 만든 것을, 끝에 닿으면 되풀이 시작으로 */
static float file_next(bgm_t *b, const file_t *f)
{
    if (b->fpos >= f->n) { b->fpos = f->loop; b->fpred = f->predl; b->fidx = f->idxl; }
    int v;
    if (b->fpos >= f->n - f->xf) v = f->tail[b->fpos - (f->n - f->xf)];
    else v = adpcm_next(f->data, b->fpos, &b->fpred, &b->fidx);
    b->fpos++;
    return (float)v / 32768.0f;
}

/* ---- 연주기 ---- */
#define REL_S   (1.0f / (0.040f * SND_RATE))       /* 떼기: 40ms에 1에서 0으로 */
#define FADE_OUT (1.0f / (0.12f * SND_RATE))
#define FADE_IN  (1.0f / (0.15f * SND_RATE))
#define MIX_K    (1.0f / (0.06f * SND_RATE))        /* 갈래 음량을 옮기는 빠르기(약 60ms) */
#define GAIN_K   (1.0f / (0.08f * SND_RATE))
#define TEMPO_K  (1.0f / (0.5f * SND_RATE))
#define ECHO_FB  0.32f

/* 갈래마다의 음량: 가락, 반주, 베이스, 타악, 대선율, 옥타브 위로 따라가는 가락. 가락이 주인공이고 타악은 받친다 */
static const float LANE_VOL[BGM_MIX_N] = { 0.34f, 0.15f, 0.34f, 0.24f, 0.13f, 0.15f, 0.0f };

typedef struct { float atk, dec, sus; } env_t;       /* 올라오기, 머무는 음량으로 줄기(표본마다의 몫), 머무는 음량 */
static const env_t ENV_LEAD = { 0.012f, 0.00012f, 0.72f }, ENV_ARP = { 0.02f, 0.0004f, 0.30f }, ENV_STAB = { 0.015f, 0.0003f, 0.50f },
                   ENV_BASS = { 0.02f, 0.0002f, 0.70f }, ENV_CNT = { 0.004f, 0.0001f, 0.85f }, ENV_OCT = { 0.012f, 0.0003f, 0.50f };

static void targets(bgm_t *b)
{
    float *m = b->mix_to;
    switch (b->var) {
    case BGM_V_SOFT:  m[0] = 0.85f; m[1] = 0.5f; m[2] = 0.9f; m[3] = 0.0f; m[4] = 0.6f; b->tempo_to = 0.95f; break;
    case BGM_V_PULSE: m[0] = 0.0f; m[1] = 1.0f; m[2] = 1.0f; m[3] = 0.0f; m[4] = 0.5f; b->tempo_to = 1.0f; break;
    default:          m[0] = 1.0f; m[1] = 1.0f; m[2] = 1.0f; m[3] = 1.0f; m[4] = 1.0f; b->tempo_to = 1.0f; break;
    }
    int extra = b->var == BGM_V_FULL && b->level >= 1;
    m[BGM_MIX_OCT] = extra ? 1.0f : 0.0f;
    m[BGM_MIX_HATS] = extra ? 1.0f : 0.0f;
    if (b->var == BGM_V_FULL && b->level >= 2) b->tempo_to *= BGM_FAST;
    /* 받은 곡: 조가 맞지 않는 합성 겹은 얹지 않고 음량만. 규칙 카드와 카운트다운은 낮게, 고조(세기 1, 2)는 조금 크게 */
    b->fvol_to = b->var == BGM_V_SOFT ? 0.6f : b->var == BGM_V_PULSE ? 0.45f : b->level >= 2 ? 1.15f : b->level == 1 ? 1.1f : 1.0f;
}

void bgm_init(bgm_t *b)
{
    bgm_load(NULL, 0);
    memset(b, 0, sizeof *b);
    b->tempo = b->tempo_to = 1.0f;
    b->gain = b->gain_to = 1.0f;
    b->step = -1;
    b->rnd = 0x2545f491u;
}

static double step_samples(const song_t *s)
{
    return (double)SND_RATE * 60.0 / ((double)s->bpm * s->spb);
}

/* 새 곡의 처음: 소리를 모두 멈추고 메아리를 비운다. 메아리는 점8분(한 박을 셋으로 나누는 곡은 두 칸) 뒤 */
static void silence(bgm_t *b)
{
    b->lead = b->cnt = b->bass = b->oct = (bgm_voice_t){ 0 };
    memset(b->comp, 0, sizeof b->comp);
    memset(b->d, 0, sizeof b->d);
    memset(b->echo, 0, sizeof b->echo);
    b->chord_n = 0;
    b->arp = 0;
    b->echo_i = 0;
    b->pos = 0.0;
    b->step = -1;
    b->file = bgm_has_file(b->track);                /* 받은 곡은 처음부터 */
    if (b->file) {
        b->fpos = 0;
        b->fpred = FILES[b->track].pred0;
        b->fidx = FILES[b->track].idx0;
        b->fph = 0.0;
        b->fprev = b->fcur = 0.0f;
        b->fvol = b->fvol_to;
    }
    if (b->track > BGM_NONE && b->track < BGM_N) {
        const song_t *sg = &SONGS[b->track];
        double d = step_samples(sg) / (b->tempo_to > 0.1f ? b->tempo_to : 1.0f) * (sg->spb == 3 ? 2.0 : 3.0);
        b->echo_len = d < 2000.0 ? 2000 : d > BGM_ECHO - 1 ? BGM_ECHO - 1 : (int)d;
    }
}

void bgm_set(bgm_t *b, int track, int var, int level, float gain)
{
    if (track < BGM_NONE || track >= BGM_N) track = BGM_NONE;
    if (track != BGM_NONE && TAB[track].n == 0) track = BGM_NONE;    /* 표가 틀린 곡은 내지 않는다 */
    if (var < 0 || var >= BGM_V_N) var = BGM_V_FULL;
    level = level < 0 ? 0 : level > 2 ? 2 : level;
    b->want = track;
    b->gain_to = gain < 0.0f ? 0.0f : gain > 1.0f ? 1.0f : gain;
    b->var = var;
    b->level = level;
    targets(b);
    if (b->track == BGM_NONE && b->fade <= 0.0f && track != BGM_NONE) {     /* 아무것도 안 내던 중: 바로 시작해 키운다 */
        b->track = track;
        b->tempo = b->tempo_to;
        silence(b);
        memcpy(b->mix, b->mix_to, sizeof b->mix);
        b->gain = b->gain_to;
    }
}

static float noise(bgm_t *b)
{
    b->rnd ^= b->rnd << 13;
    b->rnd ^= b->rnd >> 17;
    b->rnd ^= b->rnd << 5;
    return (float)(int32_t)b->rnd / 2147483648.0f;
}

/* 칸 at에서 시작한 음이 몇 칸 이어지는가(다음 칸들이 "잇기"인 동안) */
static int note_len(const uint8_t *lane, int n, int at)
{
    int k = 1;
    while (at + k < n && lane[at + k] == 0) k++;
    return k;
}

static void note_on(bgm_voice_t *v, int midi, int gate)
{
    v->f = bgm_freq(midi);
    v->age = 0;
    v->gate = gate > 1 ? gate : 1;
    v->on = 1;
}

static void drum_hit(bgm_drum_t *d, float amp)
{
    d->env = 1.0f;
    d->amp = amp;
    d->age = 0;
    d->ph = 0.0;
}

static void chord_set(bgm_t *b, int root, int q)
{
    int n = QUAL[q].n;
    for (int i = 0; i < n; i++) b->chord[i] = root + QUAL[q].iv[i];
    b->chord_n = n;
    if (QUAL[q].iv[n - 1] < 12) b->chord[b->chord_n++] = root + 12;    /* 분산화음은 옥타브 위까지 오른다 */
    b->arp = 0;
}

/* 새 칸에 들어섰다: 그 칸의 음을 친다 */
static void trigger(bgm_t *b, int st)
{
    const song_t *sg = &SONGS[b->track];
    int n = TAB[b->track].n;
    double sl = step_samples(sg) / b->tempo;
    const uint8_t *L = TAB[b->track].s[BGM_L_LEAD], *C = TAB[b->track].s[BGM_L_COMP], *B = TAB[b->track].s[BGM_L_BASS],
                  *K = TAB[b->track].s[BGM_L_COUNTER];
    struct { const uint8_t *lane; bgm_voice_t *v; float gate; } mono[3] = {
        { L, &b->lead, sg->lead_gate }, { B, &b->bass, sg->bass_gate }, { K, &b->cnt, 0.95f } };
    for (int i = 0; i < 3; i++) {
        int c = mono[i].lane[st];
        if (c >= 12) note_on(mono[i].v, c, (int)(note_len(mono[i].lane, n, st) * sl * mono[i].gate));
        else if (c == 1) mono[i].v->gate = 0;
    }
    /* 반주: 화음이 바뀌면 끊어 치기는 함께, 분산화음은 첫 음부터. 화음이 이어지는 동안 분산화음은 칸마다 다음 음 */
    int c = C[st];
    if (c >= 12) {
        chord_set(b, c, TAB[b->track].q[st]);
        if (sg->comp == C_STAB) {
            int len = note_len(C, n, st), k = QUAL[TAB[b->track].q[st]].n;
            for (int i = 0; i < 4; i++) {
                if (i < k) note_on(&b->comp[i], b->chord[i], (int)(len * sl * sg->comp_gate));
                else b->comp[i].gate = 0;
            }
        }
    } else if (c == 1) {
        for (int i = 0; i < 4; i++) b->comp[i].gate = 0;
        b->chord_n = 0;
    }
    if (sg->comp == C_ARP && b->chord_n > 0 && c != 1) {
        note_on(&b->comp[0], b->chord[b->arp % b->chord_n], (int)(sl * sg->comp_gate));
        b->arp++;
    }
    /* 따라가는 가락: 한 칸 늦게 한 옥타브 위로, 짧게 */
    int prev = (st + n - 1) % n, pc = L[prev];
    if (pc >= 12 && pc + 12 <= 120) {
        int len = note_len(L, n, prev);
        note_on(&b->oct, pc + 12, (int)((len < 4 ? len : 4) * sl * 0.7));
    } else if (pc == 1) b->oct.gate = 0;
    int dr = TAB[b->track].s[BGM_L_DRUM][st];
    if (dr & BGM_D_KICK) drum_hit(&b->d[0], 1.0f);
    if (dr & (BGM_D_SNARE | BGM_D_GHOST)) drum_hit(&b->d[1], (dr & BGM_D_SNARE) ? 1.0f : 0.3f);
    if (dr & (BGM_D_HAT | BGM_D_SOFT)) drum_hit(&b->d[2], (dr & BGM_D_HAT) ? 0.8f : 0.4f);
    if (dr & BGM_D_OPEN) drum_hit(&b->d[3], 0.7f);
    if (dr & BGM_D_CRASH) drum_hit(&b->d[4], 0.6f);
    if (!(dr & (BGM_D_HAT | BGM_D_SOFT | BGM_D_OPEN)) && b->mix_to[BGM_MIX_HATS] > 0.0f && b->track != BGM_DRUMROLL)
        drum_hit(&b->d[2], 0.75f * b->mix[BGM_MIX_HATS]);   /* 16분 하이햇(세기 1 이상) */
}

/* 모서리를 다듬은 펄스(PolyBLEP). 직류 몫을 빼서 0을 중심으로 */
static float blep(double t, double dt)
{
    if (t < dt) { t /= dt; return (float)(t + t - t * t - 1.0); }
    if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float)(t * t + t + t + 1.0); }
    return 0.0f;
}

static float pulse(double ph, double dt, float duty)
{
    float v = ph < duty ? 1.0f : -1.0f;
    v += blep(ph, dt);
    double t2 = ph - duty;
    if (t2 < 0.0) t2 += 1.0;
    v -= blep(t2, dt);
    return v - (2.0f * duty - 1.0f);
}

static float tri(double ph)
{
    return 4.0f * (float)fabs(ph - 0.5) - 1.0f;
}

/* 음량 변화를 한 표본 옮긴다. 0이면 다 끝났다 */
static float env_step(bgm_voice_t *v, const env_t *e)
{
    if (v->gate > 0 && v->age < v->gate) {
        if (v->age < (int)(0.006f * SND_RATE)) v->env += (1.0f - v->env) * e->atk;
        else v->env += (e->sus - v->env) * e->dec;
    } else {
        v->gate = 0;
        v->env -= REL_S;
        if (v->env <= 0.0f) { v->env = 0.0f; v->on = 0; }
    }
    v->age++;
    return v->env;
}

static double vib(bgm_voice_t *v, double depth)
{
    if (v->age <= (int)(0.18f * SND_RATE)) return 1.0;
    v->lfo += 5.6 / SND_RATE;
    if (v->lfo >= 1.0) v->lfo -= 1.0;
    return 1.0 + depth * sin(TWO_PI * v->lfo);
}

static void adv(double *ph, double f)
{
    *ph += f / SND_RATE;
    if (*ph >= 1.0) *ph -= floor(*ph);
}

/* 가락: 조금 어긋난 펄스 둘, 펄스 폭이 천천히 바뀐다 */
static float lead_sample(bgm_t *b, const song_t *sg)
{
    bgm_voice_t *v = &b->lead;
    if (!v->on) return 0.0f;
    float e = env_step(v, &ENV_LEAD);
    double f = v->f * vib(v, 0.005);
    adv(&v->ph, f);
    adv(&v->ph2, f * 1.003);
    float s;
    if (sg->lead_duty <= 0.0f) s = tri(v->ph) * 0.8f + tri(v->ph2) * 0.5f;
    else {
        float duty = sg->lead_duty * (1.0f + 0.4f * (float)sin(TWO_PI * b->lfo));
        if (duty > 0.5f) duty = 1.0f - duty;
        s = pulse(v->ph, f / SND_RATE, duty) * 0.65f + pulse(v->ph2, f * 1.003 / SND_RATE, duty) * 0.4f;
    }
    return s * e;
}

static float simple_sample(bgm_voice_t *v, const env_t *e, float duty, double depth)
{
    if (!v->on) return 0.0f;
    float g = env_step(v, e);
    double f = v->f * (depth > 0.0 ? vib(v, depth) : 1.0);
    adv(&v->ph, f);
    return (duty <= 0.0f ? tri(v->ph) : pulse(v->ph, f / SND_RATE, duty)) * g;
}

/* 베이스: 삼각파에 낮게 거른 펄스를 섞는다(작은 스피커에서도 음 높이가 들리게) */
static float bass_sample(bgm_voice_t *v)
{
    if (!v->on) return 0.0f;
    float g = env_step(v, &ENV_BASS);
    adv(&v->ph, v->f);
    float p = pulse(v->ph, v->f / SND_RATE, 0.25f);
    v->lp += (p - v->lp) * 0.09f;
    return (tri(v->ph) * 0.8f + v->lp * 0.9f) * g;
}

/* 타악 다섯: 킥(내려가는 사인), 스네어(띠를 거른 잡음과 짧은 삼각파), 하이햇 둘과 심벌(높은 쪽만 남긴 잡음) */
static float drums(bgm_t *b)
{
    static const float dk[5] = { 0.99955f, 0.99950f, 0.99830f, 0.99975f, 0.99993f };   /* 약 50, 45, 13, 90, 320ms */
    float s = 0.0f;
    bgm_drum_t *d = &b->d[0];
    if (d->env > 0.0005f) {
        float f = 50.0f + 120.0f * expf(-(float)d->age / (0.025f * SND_RATE));
        d->ph += f / SND_RATE;
        float click = d->age < (int)(0.002f * SND_RATE) ? noise(b) * 0.3f : 0.0f;
        s += ((float)sin(TWO_PI * d->ph) + click) * d->env * d->amp;
        d->env *= dk[0];
        d->age++;
    }
    d = &b->d[1];
    if (d->env > 0.0005f) {
        float nz = noise(b);
        d->lp += (nz - d->lp) * 0.45f;
        d->lp2 += (d->lp - d->lp2) * 0.06f;
        d->ph += 190.0 / SND_RATE;
        if (d->ph >= 1.0) d->ph -= 1.0;
        float tone = d->age < (int)(0.04f * SND_RATE) ? tri(d->ph) * 0.45f : 0.0f;
        s += ((d->lp - d->lp2) * 1.1f + tone) * d->env * d->amp * 0.8f;
        d->env *= dk[1];
        d->age++;
    }
    for (int k = 2; k < 5; k++) {
        d = &b->d[k];
        if (d->env <= 0.0005f) continue;
        float nz = noise(b);
        d->lp += (nz - d->lp) * 0.35f;
        s += (nz - d->lp) * d->env * d->amp * (k == 4 ? 0.4f : 0.5f);
        d->env *= dk[k];
        d->age++;
    }
    return s;
}

void bgm_render(bgm_t *b, float *out, int frames)
{
    for (int f = 0; f < frames; f++) {
        /* 곡 바꾸기: 다 줄인 뒤에 바꾸고 다시 키운다 */
        if (b->want != b->track) {
            b->fade -= FADE_OUT;
            if (b->fade <= 0.0f) {
                b->fade = 0.0f;
                b->track = b->want;
                b->tempo = b->tempo_to;
                silence(b);
                memcpy(b->mix, b->mix_to, sizeof b->mix);
                b->gain = b->gain_to;
            }
        } else if (b->fade < 1.0f && b->track != BGM_NONE) {
            b->fade += FADE_IN;
            if (b->fade > 1.0f) b->fade = 1.0f;
        }
        if (b->track == BGM_NONE) continue;
        const song_t *sg = &SONGS[b->track];
        int n = TAB[b->track].n;
        for (int i = 0; i < BGM_MIX_N; i++) {        /* 갈래 음량, 전체 음량은 곧게 옮긴다(튀지 않게) */
            float d = b->mix_to[i] - b->mix[i];
            b->mix[i] += d > MIX_K ? MIX_K : d < -MIX_K ? -MIX_K : d;
        }
        float dg = b->gain_to - b->gain;
        b->gain += dg > GAIN_K ? GAIN_K : dg < -GAIN_K ? -GAIN_K : dg;
        b->tempo += (b->tempo_to - b->tempo) * TEMPO_K;
        if (b->file) {                               /* 받은 곡: 풀어서 44100으로 곧게 이어 늘린다 */
            const file_t *fl = &FILES[b->track];
            float dv = b->fvol_to - b->fvol;
            b->fvol += dv > MIX_K ? MIX_K : dv < -MIX_K ? -MIX_K : dv;
            b->fph += (double)fl->rate / SND_RATE;
            while (b->fph >= 1.0) { b->fph -= 1.0; b->fprev = b->fcur; b->fcur = file_next(b, fl); }
            float s = (b->fprev + (b->fcur - b->fprev) * (float)b->fph) * FILE_GAIN * b->fvol * b->gain * b->fade;
            out[f * 2] += s;
            out[f * 2 + 1] += s;
            b->pos += b->tempo / step_samples(sg);   /* 칸 자리도 센다(검사가 본다. 합성 곡으로 돌아가도 어긋나지 않게) */
            if (b->pos >= n) b->pos -= n;
            b->step = (int)b->pos;
            b->frames++;
            continue;
        }
        int st = (int)b->pos;
        if (st != b->step) { b->step = st; trigger(b, st); }
        b->pos += b->tempo / step_samples(sg);
        if (b->pos >= n) b->pos -= n;
        b->lfo += 0.7 / SND_RATE;
        if (b->lfo >= 1.0) b->lfo -= 1.0;

        float lead = lead_sample(b, sg) * LANE_VOL[0] * b->mix[0];
        float cnt = simple_sample(&b->cnt, &ENV_CNT, sg->cnt_duty, 0.003) * LANE_VOL[4] * b->mix[4];
        float comp = 0.0f;
        const env_t *ce = sg->comp == C_ARP ? &ENV_ARP : &ENV_STAB;
        for (int i = 0; i < (sg->comp == C_ARP ? 1 : 4); i++) comp += simple_sample(&b->comp[i], ce, sg->comp_duty, 0.0);
        comp *= LANE_VOL[1] * b->mix[1] * (sg->comp == C_ARP ? 1.0f : 0.55f);
        float bass = bass_sample(&b->bass) * LANE_VOL[2] * b->mix[2];
        float oct = simple_sample(&b->oct, &ENV_OCT, 0.125f, 0.0) * LANE_VOL[BGM_MIX_OCT] * b->mix[BGM_MIX_OCT];
        float dr = drums(b) * LANE_VOL[3] * b->mix[3];
        /* 짧은 메아리: 가락과 대선율을 점8분 뒤에 조금 작게, 왼쪽에 더 */
        int at = (b->echo_i - b->echo_len) & (BGM_ECHO - 1);
        float y = b->echo[at];
        b->echo[b->echo_i] = (lead * 0.6f + cnt * 0.4f) + y * ECHO_FB;
        b->echo_i = (b->echo_i + 1) & (BGM_ECHO - 1);
        float L = lead + bass + dr + comp * 1.25f + cnt * 0.75f + oct * 0.85f + y * 0.34f;
        float R = lead + bass + dr + comp * 0.75f + cnt * 1.25f + oct * 1.15f + y * 0.20f;
        float g = BGM_MASTER * b->gain * b->fade;
        out[f * 2] += L * g;
        out[f * 2 + 1] += R * g;
        b->frames++;
    }
}

/* ---- 게임 쪽과 소리 스레드 사이 ---- */
static atomic_int REQ;               /* 곡 | 바꿔 연주하기 << 5 | 세기 << 7 | 음량(0~255) << 9 */
static atomic_int ENABLED = 1;
static atomic_ullong ADDED;          /* bgm_add가 만든 표본 쌍(검사) */

void bgm_setup(int on)
{
    const char *e = getenv("SSP_MUSIC");
    if (e && (strcmp(e, "0") == 0 || strcmp(e, "off") == 0)) on = 0;
    if (on) bgm_files_load();                        /* 받은 곡은 여기서 한 번 읽는다(트는 동안 디스크를 읽지 않는다) */
    atomic_store(&ENABLED, on ? 1 : 0);
}

int bgm_enabled(void)
{
    return atomic_load(&ENABLED);
}

void bgm_play(int track, int var, int level, float gain)
{
    if (track < BGM_NONE || track >= BGM_N) track = BGM_NONE;
    if (var < 0 || var >= BGM_V_N) var = BGM_V_FULL;
    level = level < 0 ? 0 : level > 2 ? 2 : level;
    if (!(gain >= 0.0f)) gain = 0.0f;
    if (gain > 1.0f) gain = 1.0f;
    int g = (int)lrintf(gain * 255.0f);
    atomic_store_explicit(&REQ, track | var << 5 | level << 7 | g << 9, memory_order_relaxed);
}

uint64_t bgm_frames(void)
{
    return atomic_load(&ADDED);
}

void bgm_add(int16_t *pcm, int frames, int muted)
{
    static bgm_t P;                  /* 소리 스레드만 쓴다 */
    static int ready, last_req = -1;
    if (!ready) { bgm_init(&P); ready = 1; }
    int req = atomic_load_explicit(&REQ, memory_order_relaxed);
    if (!atomic_load_explicit(&ENABLED, memory_order_relaxed) || muted) {
        P.fade = 0.0f;               /* 다시 켜면 0에서 키운다 */
        return;
    }
    if (req != last_req) {
        bgm_set(&P, req & 31, (req >> 5) & 3, (req >> 7) & 3, (float)((req >> 9) & 255) / 255.0f);
        last_req = req;
    }
    if (P.track == BGM_NONE && P.want == BGM_NONE) return;
    float buf[512 * 2];
    while (frames > 0) {
        int k = frames > 512 ? 512 : frames;
        memset(buf, 0, sizeof(float) * (size_t)k * 2);
        bgm_render(&P, buf, k);
        for (int i = 0; i < k * 2; i++) {
            int v = pcm[i] + (int)lrintf(buf[i] * 32767.0f);
            pcm[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
        pcm += k * 2;
        frames -= k;
        atomic_fetch_add_explicit(&ADDED, (unsigned long long)k, memory_order_relaxed);
    }
}

/* ---- 화면 -> 곡 ---- */
int bgm_stage_track(const char *title)
{
    if (!title || !*title) return BGM_NONE;
    for (int t = 1; t < BGM_N; t++)
        if (SONGS[t].stage && strcmp(SONGS[t].stage, title) == 0) return t;
    return BGM_NONE;
}

bgm_cmd_t bgm_pick(const bgm_scene_t *s)
{
    static int last_stage = BGM_ROCK;                /* 연장전과 모르는 스테이지(새로 더한 게임)는 앞의 미니게임 곡으로 */
    bgm_cmd_t c = { BGM_TITLE, BGM_V_FULL, 0, 1.0f };
    int stage = BGM_RUN, over = 0;
    if (!s->chase) {
        int t = bgm_stage_track(s->title);
        over = s->title && strcmp(s->title, "연장전") == 0;
        if (t != BGM_NONE) last_stage = t;
        stage = t != BGM_NONE ? t : last_stage;
    }
    switch (s->screen) {
    case BGM_S_TITLE:
    case BGM_S_LOBBY: c.track = BGM_TITLE; break;
    case BGM_S_CARD: c.track = stage; c.var = BGM_V_SOFT; break;
    case BGM_S_READY: c.track = stage; c.var = BGM_V_PULSE; break;
    case BGM_S_PLAY:
        c.track = stage;
        c.level = over || s->last10 ? 2 : s->fever ? 1 : 0;
        break;
    case BGM_S_VERDICT:
        /* 점수를 세는 동안(보너스 줄의 딩)은 낮게, 공개(이김, 짐 효과음) 직후 1.2초도 낮게 */
        if (s->result == 1 || s->result == 2) {
            c.track = s->result == 1 ? BGM_WIN : BGM_LOSE;
            c.gain = s->since < 1.2 ? 0.45f : 1.0f;
        } else {
            c.track = BGM_JUDGE;
            c.gain = s->result == 3 ? 0.8f : 0.55f;
        }
        break;
    case BGM_S_AWARD: c.track = BGM_AWARD; c.gain = 0.75f; break;            /* 받는 사람마다의 "짠"을 받친다 */
    case BGM_S_GATE_GO: c.track = BGM_GATE_GO; break;
    case BGM_S_GATE_FAIL: c.track = BGM_GATE_FAIL; break;
    case BGM_S_WARN: c.track = BGM_WARN; break;
    case BGM_S_BOSS_HELP: c.track = BGM_FIGHT; c.var = BGM_V_PULSE; break;
    case BGM_S_FIGHT:
        if (s->outcome == 1) { c.track = BGM_BOSS_WIN; c.gain = s->since < 2.0 ? 0.3f : 1.0f; }      /* 격파의 쾅과 팡파르 */
        else if (s->outcome == 2) { c.track = BGM_BOSS_LOSE; c.gain = s->since < 1.5 ? 0.5f : 1.0f; }
        else { c.track = BGM_FIGHT; c.level = s->fly_hp < 0.15f ? 2 : s->fly_hp < 0.4f ? 1 : 0; }
        break;
    case BGM_S_CHAMP:
        /* 북이 치는 동안은 타악 없는 낮은 지속음, 쾅과 우승 팡파르 동안은 랭킹 곡을 낮게, 그 뒤 되돌린다 */
        if (s->since < 0.0) { c.track = BGM_DRUMROLL; c.gain = 0.8f; }
        else { c.track = BGM_RANK; c.gain = s->since < 1.5 ? 0.35f : 1.0f; }
        break;
    case BGM_S_RANK: c.track = BGM_RANK; break;
    default: break;
    }
    return c;
}
