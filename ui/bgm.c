/* 배경 음악: 곡 표와 연주기(ui/bgm.h).
 *
 * 곡 표: 갈래마다 글자열 하나. 칸(한 박을 spb개로 나눈 것)마다 낱말 하나를 띄어 쓴다.
 *   C5, F#4, Bb3   그 음을 친다(옥타브 4의 라 = A4 = 440Hz)
 *   -              앞의 음을 잇는다
 *   .              쉰다(앞의 음을 뗀다)
 *   X*n            X를 치고 n칸 동안 낸다(.*n은 n칸 쉼, -*n은 n칸 이음)
 *   |              마디의 끝. 마디마다 칸 수가 박자와 맞는지 읽을 때 따진다
 *   %              앞 마디를 그대로 한 번 더
 *   타악 갈래: k 킥, s 스네어, h 닫힌 하이햇, o 열린 하이햇을 붙여 쓰면 함께 친다(예: kh). . 은 없음
 * 가락은 모두 이 게임을 위해 지은 것이다. 알려진 곡의 가락이나 진행을 따르지 않았다.
 *
 * 연주기: 표본마다 칸의 자리(pos)를 빠르기만큼 옮기고, 새 칸에 들어서면 그 칸의 음을 친다. 음마다 짧게 올라오고(3ms 남짓)
 * 조금 줄어들어 머물다가, 뗄 때 30ms에 걸쳐 0으로 내려간다. 다음 음은 지금 음량에서 이어 올라가므로 뚝 끊기는 튐이 없다.
 * 가락에는 0.15초 뒤부터 가벼운 떨림(5.5Hz, 0.4%)을 준다. 타악은 잡음과 내려가는 사인으로 만든다.
 * 상태는 bgm_t 하나에 다 있다. 소리 스레드가 하나를 쓰고(bgm_add), 검사는 따로 만들어 본다. 게임 쪽에서 오는 것은 원자 값
 * 하나(요청)뿐이다. */
#include "ui/bgm.h"
#include "ui/snd.h"

#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TWO_PI   6.283185307179586
#define MAXSTEPS 256                 /* 한 곡의 칸 수 상한(16마디 x 16칸) */

enum { W_SQ12, W_SQ25, W_SQ50, W_TRI };

typedef struct {
    const char *name, *where, *mood;
    const char *stage;               /* 이 곡을 쓰는 미니게임의 이름(stage_info_t의 title). 없으면 NULL */
    int bpm, beats, spb, bars, key;
    int lead_w, harm_w;
    float lead_gate, harm_gate, bass_gate;           /* 음 길이 가운데 내는 몫 */
    int vib;                                         /* 가락을 떨게 하는가 */
    const char *lane[BGM_LANES];
} song_t;

/* ---- 곡 표를 짧게 적는 도구(마디 하나를 만든다) ---- */
#define P8(n)          n " . " n " . " n " . " n " . " n " . " n " . " n " . " n " . "                 /* 8분 음을 여덟 번 */
#define ALT(a, b)      a " . " b " . " a " . " b " . " a " . " b " . " a " . " b " . "                 /* 두 음을 8분으로 번갈아 */
#define GAL1(n)        n " . " n " " n " "
#define GAL(n)         GAL1(n) GAL1(n) GAL1(n) GAL1(n)                                            /* 말발굽(한 박에 셋) */
#define STAB(n)        ". . " n " . . . " n " . . . " n " . " n " . " n " . "                       /* 엇박에 끊어 치기 */
#define ARP(a, b, c, d) a " " b " " c " " d " " a " " b " " c " " d " " a " " b " " c " " d " " a " " b " " c " " d " "
#define SH(a, b)       ". . " a " . . " b " . . " a " . . " b " "                                  /* 셔플의 뒷박(12칸) */
#define BS4(a, b, c, d) a " - . " b " - . " c " - . " d " - . "                                     /* 셔플 베이스(12칸) */
#define PL(a, b, c, d) ". . " a " . . . " b " . . . " c " . . . " d " . "                           /* 살금살금 뜯기(16칸) */
#define Q4(a, b, c, d) a " . . . " b " . . . " c " . . . " d " . . . "                              /* 4분 음 끊어서 */
#define H2(a, b)       a " - - - - - - . " b " - - - - - - . "                                     /* 2분 음 둘 */
#define OP(a, b)       ". . " a " . " b " . "                                                      /* 3박의 쿵짝짝(6칸) */
#define B1(n)          n " - . . . . "
#define RP(a, b)       ". " a " " b " . " a " " b " "                                              /* 6/8의 물결(6칸) */
#define ST(a, b)       a " - - " b " - . "                                                         /* 6/8의 노 젓기(6칸) */
#define BAR "| "

static const song_t SONGS[BGM_N] = {
    [BGM_TITLE] = {
        "느긋한 기다림", "입장 화면, 로비", "느긋하고 통통 튀는 셔플", NULL,
        88, 4, 3, 8, 5, W_SQ25, W_SQ50, 0.85f, 0.9f, 0.8f, 1, {
        "A4 - C5 F5 - . E5 - D5 C5 - . " BAR "D5 - . Bb4 - D5 F5 - . D5 - . " BAR
        "E5 - G5 C5 - . E5 - G5 Bb5 - . " BAR "A5 - . G5 - F5 C5 - - - - . " BAR
        "F5 - . A5 - . D5 - E5 F5 - . " BAR "D5 - . F5 - . Bb4 - C5 D5 - . " BAR
        "E5 - . G5 - F5 E5 - D5 C5 - . " BAR "F5 - - - - . C5 - . A4 - . ",
        SH("A3", "C4") BAR SH("Bb3", "D4") BAR SH("Bb3", "E4") BAR SH("A3", "C4") BAR
        SH("A3", "D4") BAR SH("Bb3", "D4") BAR SH("G3", "E4") BAR SH("A3", "C4"),
        BS4("F2", "C3", "F3", "C3") BAR BS4("Bb2", "F3", "Bb2", "D3") BAR BS4("C3", "G2", "C3", "Bb2") BAR
        BS4("F2", "C3", "F3", "C3") BAR BS4("D3", "A2", "D3", "A2") BAR BS4("Bb2", "F2", "Bb2", "F2") BAR
        BS4("C3", "G2", "C3", "E3") BAR "F2 - . C3 - . F2 - - - - . ",
        "k . h s . h k . h s . h " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "k . h s . h k . s s s . " } },
    [BGM_ROCK] = {
        "조이는 발걸음", "돌 피하기", "가볍게 조이는 8비트", "돌 피하기",
        132, 4, 4, 8, 4 + 12, W_SQ25, W_SQ50, 0.7f, 0.95f, 0.6f, 0, {
        "E5 . G5 . B5 . . A5 G5 . F#5 . E5 . . . " BAR "D5 . E5 . . . B4 . D5 . E5 . G5 . F#5 . " BAR
        "E5 . G5 . C6 . . B5 A5 . G5 . E5 . . . " BAR "F#5 . . . A5 . . . D5 . E5 . F#5 . A5 . " BAR
        "B5 . . A5 G5 . . F#5 E5 . G5 . B5 . E6 . " BAR "D6 . B5 . G5 . E5 . F#5 . G5 . A5 . B5 . " BAR
        "C6 . . B5 A5 . . G5 A5 . C6 . E6 . . . " BAR "D#6 . . . F#5 . . . B5 . A5 . F#5 . D#5 . ",
        "G4*8 B4*8 " BAR "% " BAR "E4*8 G4*8 " BAR "F#4*8 A4*8 " BAR "G4*8 B4*8 " BAR "% " BAR "A4*8 C5*8 " BAR "D#4*8 F#4*8 ",
        ALT("E2", "E3") BAR "% " BAR ALT("C2", "C3") BAR ALT("D2", "D3") BAR ALT("E2", "E3") BAR "% " BAR
        ALT("A2", "A3") BAR ALT("B1", "B2"),
        "k . h . s . h . k k h . s . h h " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "k . h . s . s . k . s s s s s s " } },
    [BGM_SWAT] = {
        "발끝 걸음", "파리채 피하기", "살금살금 끊어 치는 단조", "파리채 피하기",
        112, 4, 4, 8, 2 + 12, W_SQ12, W_TRI, 0.6f, 0.4f, 0.45f, 0, {
        "D5 . . . F5 . E5 . D5 . . . A4 . . . " BAR "D5 . . . F5 . G5 . G#5 . A5 . . . . . " BAR
        "Bb5 . . . A5 . . . F5 . D5 . . . . . " BAR "E5 . . . C#5 . . . E5 . G5 . . F5 E5 . " BAR
        "D5 . . . F5 . E5 . D5 . . . C5 . . . " BAR "Bb4 . . . D5 . F5 . A5 . . . G5 . F5 . " BAR
        "G5 . . . Bb5 . . . D6 . . C6 Bb5 . A5 . " BAR "A5 . . . . . . . E5 . F5 . E5 . C#5 . ",
        PL("F4", "A4", "F4", "A4") BAR PL("F4", "A4", "D5", "A4") BAR PL("F4", "Bb4", "F4", "D4") BAR
        PL("E4", "C#5", "E4", "A4") BAR PL("F4", "A4", "F4", "A4") BAR PL("D4", "F4", "Bb4", "F4") BAR
        PL("G4", "Bb4", "D5", "Bb4") BAR PL("E4", "A4", "C#5", "A4"),
        Q4("D3", "C3", "Bb2", "A2") BAR Q4("D3", "E3", "F3", "D3") BAR Q4("Bb2", "A2", "G2", "F2") BAR
        Q4("A2", "E2", "A2", "C#3") BAR Q4("D3", "C3", "Bb2", "A2") BAR Q4("Bb2", "D3", "F3", "D3") BAR
        Q4("G2", "A2", "Bb2", "B2") BAR Q4("A2", "A2", "E2", "A2"),
        "k . h . . . h . k . h . s . h . " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "k . h . . . h . k . . . s s s . " } },
    [BGM_FOOD] = {
        "냠냠 왈츠", "음식 골라 먹기", "밝고 귀여운 3박자", "음식 골라 먹기",
        152, 3, 2, 16, 7, W_SQ50, W_TRI, 0.8f, 0.5f, 0.7f, 1, {
        "D5 - G5 - B5 - " BAR "A5 - G5 - D5 - " BAR "E5 - G5 - C6 - " BAR "B5 - - - . . " BAR
        "A5 - F#5 - D5 - " BAR "E5 - F#5 - A5 - " BAR "G5 - B5 - D6 - " BAR "D6 - - - . . " BAR
        "E5 - G5 - B5 - " BAR "C6 - B5 - G5 - " BAR "A5 - G5 - E5 - " BAR "G5 - - - . . " BAR
        "C#6 - A5 - E5 - " BAR "F#5 - A5 - C6 - " BAR "B5 - D6 - B5 - " BAR "G5 - - - . . ",
        OP("B3", "D4") BAR OP("B3", "D4") BAR OP("C4", "E4") BAR OP("B3", "D4") BAR
        OP("F#3", "A3") BAR OP("F#3", "A3") BAR OP("B3", "D4") BAR OP("B3", "D4") BAR
        OP("G3", "B3") BAR OP("G3", "B3") BAR OP("C4", "E4") BAR OP("C4", "E4") BAR
        OP("C#4", "E4") BAR OP("F#3", "C4") BAR OP("B3", "D4") BAR OP("B3", "D4"),
        B1("G2") BAR B1("G2") BAR B1("C3") BAR "G2 - . . D3 . " BAR B1("D3") BAR B1("D3") BAR B1("G2") BAR "G2 - . . D3 . " BAR
        B1("E2") BAR B1("E2") BAR B1("C3") BAR B1("C3") BAR B1("A2") BAR B1("D3") BAR B1("G2") BAR B1("G2"),
        "k . h . h . " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "k . h . s . " BAR
        "k . h . h . " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "k . s . s s " } },
    [BGM_FLAP] = {
        "높은 하늘", "플래핑 플라이", "높고 가볍게 날아가는 가락과 반짝이는 분산화음", "플래핑 플라이",
        144, 4, 4, 8, 9, W_SQ25, W_SQ12, 0.9f, 0.5f, 0.85f, 1, {
        "E6 - - - C#6 - - - A5 - - - B5 - C#6 - " BAR "G#6 - - - E6 - - - C#6 - - - - - . . " BAR
        "F#6 - - - A6 - - - F#6 - E6 - D6 - - - " BAR "E6 - - - B5 - - - G#5 - - - B5 - . . " BAR
        "C#6 - - - E6 - - - A6 - - - G#6 - F#6 - " BAR "F#6 - - - C#6 - - - A5 - - - C#6 - . . " BAR
        "D6 - - - F#6 - - - B6 - - - A6 - G#6 - " BAR "E6 - - - - - - - G#5 - - - B5 - D6 - ",
        ARP("A4", "C#5", "E5", "C#5") BAR ARP("G#4", "C#5", "E5", "C#5") BAR ARP("A4", "D5", "F#5", "D5") BAR
        ARP("G#4", "B4", "E5", "B4") BAR ARP("A4", "C#5", "E5", "C#5") BAR ARP("A4", "C#5", "F#5", "C#5") BAR
        ARP("B4", "D5", "F#5", "D5") BAR ARP("G#4", "B4", "E5", "B4"),
        H2("A2", "E2") BAR H2("C#3", "G#2") BAR H2("D3", "A2") BAR H2("E2", "B2") BAR
        H2("A2", "E2") BAR H2("F#2", "C#3") BAR H2("B2", "F#2") BAR H2("E2", "B2"),
        "k . h . . . h . s . h . . . h . " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "k . h . s . h . s . s . s s s s " } },
    [BGM_WEB] = {
        "끝없는 오르막", "거미줄 탈출", "마디마다 한 계단씩 계속 올라가는 곡", "거미줄 탈출",
        120, 4, 4, 8, 11 + 12, W_SQ25, W_SQ50, 0.85f, 0.95f, 0.5f, 0, {
        "B4 . D5 . F#5 - - - D5 . F#5 . B5 - - - " BAR "C#5 . F#5 . A#5 - - - F#5 . A#5 . C#6 - - - " BAR
        "D5 . F#5 . A5 - - - F#5 . A5 . D6 - - - " BAR "E5 . G5 . B5 - - - G5 . B5 . E6 - - - " BAR
        "F#5 . A#5 . C#6 - - - A#5 . C#6 . F#6 - - - " BAR "G5 . B5 . D6 - - - B5 . D6 . G6 - - - " BAR
        "A5 . C#6 . E6 - - - C#6 . E6 . A6 - - - " BAR "A#5 . C#6 . F#6 - - - E6 - D6 - C#6 - A#5 - ",
        "D4*16 " BAR "A#3*16 " BAR "F#4*16 " BAR "G4*16 " BAR "A#4*16 " BAR "B4*16 " BAR "C#5*16 " BAR "C#5*16 ",
        P8("B2") BAR P8("C#3") BAR P8("D3") BAR P8("E3") BAR P8("F#3") BAR P8("G3") BAR P8("A3") BAR P8("A#3"),
        "k . h . s . h . k . h k s . h h " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "k . s . s . s s s s s s s s s s " } },
    [BGM_BOAT] = {
        "노 젓는 노래", "보트 탈출", "노를 당기고 푸는 6/8 박자", "보트 탈출",
        96, 2, 3, 16, 10, W_SQ25, W_TRI, 0.9f, 0.6f, 0.9f, 1, {
        "F4 - Bb4 D5 - C5 " BAR "Bb4 - - - - . " BAR "G4 - Bb4 Eb5 - D5 " BAR "D5 - - C5 - . " BAR
        "C5 - F5 A5 - G5 " BAR "F5 - Eb5 C5 - . " BAR "D5 - F5 Bb5 - A5 " BAR "Bb5 - - - - . " BAR
        "G5 - F5 D5 - Bb4 " BAR "D5 - - G4 - . " BAR "Eb5 - D5 Bb4 - G4 " BAR "Bb4 - - - - . " BAR
        "C5 - Eb5 G5 - F5 " BAR "F5 - Eb5 C5 - A4 " BAR "Bb4 - D5 F5 - D5 " BAR "Bb4 - - - . . ",
        RP("F4", "D4") BAR RP("F4", "D4") BAR RP("G4", "Eb4") BAR RP("F4", "D4") BAR
        RP("A4", "F4") BAR RP("A4", "F4") BAR RP("F4", "D4") BAR RP("F4", "D4") BAR
        RP("Bb4", "G4") BAR RP("Bb4", "G4") BAR RP("G4", "Eb4") BAR RP("G4", "Eb4") BAR
        RP("Eb4", "C4") BAR RP("A4", "F4") BAR RP("F4", "D4") BAR RP("F4", "D4"),
        ST("Bb2", "F2") BAR ST("Bb2", "F2") BAR ST("Eb2", "Bb2") BAR ST("Bb2", "F2") BAR
        ST("F2", "C3") BAR ST("F2", "C3") BAR ST("Bb2", "F2") BAR ST("Bb2", "F2") BAR
        ST("G2", "D3") BAR ST("G2", "D3") BAR ST("Eb2", "Bb2") BAR ST("Eb2", "Bb2") BAR
        ST("C3", "G2") BAR ST("F2", "C3") BAR ST("Bb2", "F2") BAR ST("Bb2", "F2"),
        "k . . o . . " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "k . . o . . " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "k . . s s s " } },
    [BGM_RUN] = {
        "쫓고 쫓기는", "초파리 추격, 보스전 1페이즈", "빠르게 쫓기는 단조", "초파리 추격",
        160, 4, 4, 8, 0 + 12, W_SQ25, W_SQ12, 0.75f, 0.5f, 0.55f, 0, {
        "G5 . G5 . Eb5 . G5 . C6 - - - Bb5 . G5 . " BAR "Ab5 . G5 . F5 . Eb5 . D5 . Eb5 . F5 . . . " BAR
        "C6 . C6 . Ab5 . C6 . Eb6 - - - C6 . Ab5 . " BAR "Bb5 . Ab5 . G5 . F5 . D5 . F5 . Bb5 . . . " BAR
        "G5 . G5 . Eb5 . G5 . C6 - - - D6 . Eb6 . " BAR "D6 . C6 . Bb5 . G5 . Eb5 - - - G5 . . . " BAR
        "F5 . Ab5 . C6 . F6 . Eb6 . C6 . Ab5 . F5 . " BAR "G5 . B5 . D6 . F6 . G6 - - - - - . . ",
        P8("Eb4") BAR P8("Eb4") BAR P8("C4") BAR P8("D4") BAR P8("Eb4") BAR P8("Eb4") BAR P8("Ab3") BAR P8("B3"),
        ALT("C2", "C3") BAR "% " BAR ALT("Ab1", "Ab2") BAR ALT("Bb1", "Bb2") BAR ALT("C2", "C3") BAR "% " BAR
        ALT("F2", "F3") BAR ALT("G1", "G2"),
        "k . h k s . h . k . h k s . s h " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "k . s . k . s . s s s s s s s s " } },
    [BGM_FIGHT] = {
        "거대한 날개", "보스전 2페이즈 3D 싸움", "낮고 무겁게 몰아치는 말발굽 베이스", NULL,
        138, 4, 4, 8, 6 + 12, W_SQ50, W_SQ25, 0.9f, 0.5f, 0.6f, 1, {
        "F#4 - - - - - C#5 - - - - - A4 - B4 - " BAR "C#5 - - - - - E5 - - - D5 - C#5 - B4 - " BAR
        "A4 - - - - - F#4 - - - - - A4 - D5 - " BAR "E5 - - - - - - - G#4 - B4 - E5 - D5 - " BAR
        "F#5 - - - - - E5 - - - - - C#5 - A4 - " BAR "B4 - - - C#5 - - - A4 - - - F#4 - - - " BAR
        "D5 - - - - - B4 - - - - - F#4 - B4 - " BAR "E#4 - - - G#4 - - - C#5 - - - E#5 - - - ",
        STAB("C#4") BAR "% " BAR STAB("A3") BAR STAB("B3") BAR STAB("C#4") BAR "% " BAR STAB("F#3") BAR STAB("G#3"),
        GAL("F#2") BAR "% " BAR GAL("D2") BAR GAL("E2") BAR GAL("F#2") BAR "% " BAR GAL("B1") BAR GAL("C#2"),
        "k . k . s . . k k . k . s . s s " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR
        "k k s . k k s . s s s s s s s s " } },
    [BGM_JUDGE] = {
        "두근두근 판정", "판정(점수를 세는 동안, 관전)", "낮게 깔리는 기다림", NULL,
        100, 4, 2, 4, 9 + 12, W_SQ12, W_TRI, 0.9f, 0.95f, 0.5f, 1, {
        "E5*4 .*4 " BAR "F5*4 .*4 " BAR "D5*4 F5*4 " BAR "E5*4 G#4*4 ",
        "C4*8 " BAR "C4*8 " BAR "A3*8 " BAR "B3*8 ",
        "A2 . A2 . A2 . A2 . " BAR "F2 . F2 . F2 . F2 . " BAR "D2 . D2 . D2 . D2 . " BAR "E2 . E2 . E2 . E2 . ",
        "h . h . h . h . " BAR "% " BAR "% " BAR "h . h . h h h h " } },
    [BGM_WIN] = {
        "해냈다", "판정(이김, 비겨서 통과)", "밝게 뛰어오르는 장조", NULL,
        140, 4, 4, 4, 0, W_SQ25, W_SQ50, 0.85f, 0.95f, 0.6f, 1, {
        "C5 . E5 . G5 . C6 - - - G5 . C6 . E6 . " BAR "F6 - - - C6 - A5 - F5 . A5 . C6 - - - " BAR
        "B5 - - - D6 - - - G6 - F6 - D6 - B5 - " BAR "C6 - - - G5 - E5 - C6 - - - . . . . ",
        "E4*8 G4*8 " BAR "F4*8 A4*8 " BAR "D4*8 F4*8 " BAR "E4*8 G4*8 ",
        ALT("C3", "G2") BAR ALT("F2", "C3") BAR ALT("G2", "D3") BAR ALT("C3", "G2"),
        "k . h . s . h . k . h . s . h h " BAR "% " BAR "% " BAR "k . h . s . h . k . s s s s s s " } },
    [BGM_LOSE] = {
        "다음엔 꼭", "판정(짐)", "느리게 처지는 단조", NULL,
        76, 4, 2, 4, 7 + 12, W_SQ50, W_TRI, 0.9f, 0.95f, 0.9f, 1, {
        "D5 - - - C5 - Bb4 - " BAR "Eb5 - - - D5 - C5 - " BAR "A4 - - - F#4 - - - " BAR "G4 - - - - - . . ",
        "Bb3*8 " BAR "G3*8 " BAR "F#3*8 " BAR "Bb3*8 ",
        "G2*4 D2*4 " BAR "C2*4 G2*4 " BAR "D2*8 " BAR "G2*8 ",
        "k . . . . . h . " BAR "% " BAR "% " BAR "k . . . k . . . " } },
    [BGM_AWARD] = {
        "숨은 보너스 쇼", "숨은 보너스 시상", "막이 오르는 스윙", NULL,
        120, 4, 3, 4, 3, W_SQ25, W_SQ50, 0.85f, 0.5f, 0.8f, 1, {
        "Eb5 - G5 Bb5 - . G5 - Bb5 Eb6 - . " BAR "C6 - . Ab5 - C6 Eb6 - . C6 - . " BAR
        "D6 - . Bb5 - D6 F6 - . D6 - Bb5 " BAR "Eb6 - - - - . Bb5 - . G5 - . ",
        SH("G4", "Bb4") BAR SH("Ab4", "C5") BAR SH("F4", "Ab4") BAR SH("G4", "Bb4"),
        BS4("Eb2", "G2", "Bb2", "G2") BAR BS4("Ab2", "C3", "Eb3", "C3") BAR BS4("Bb2", "D3", "F3", "D3") BAR
        "Eb3 - . Bb2 - . Eb2 - - - - . ",
        "k . o s . h k . o s . h " BAR "% " BAR "% " BAR "k . o s . h k . s s s s " } },
    [BGM_GATE_GO] = {
        "진출!", "갈림길(보스전 진출)", "힘차게 솟아오르는 장조", NULL,
        150, 4, 4, 4, 2, W_SQ50, W_SQ25, 0.9f, 0.95f, 0.6f, 1, {
        "A4 . D5 . F#5 . A5 - - - - - . . . . " BAR "B5 . A5 . G5 . B5 - - - - - . . . . " BAR
        "C#6 . B5 . A5 . C#6 . E6 - - - - - . . " BAR "F#6 - - - - - - - D6 - - - - - . . ",
        "F#4*16 " BAR "D4*16 " BAR "E4*16 " BAR "F#4*16 ",
        P8("D3") BAR P8("G2") BAR P8("A2") BAR P8("D3"),
        "k . h . s . h . k . h . s . s s " BAR "% " BAR "% " BAR "k . s . s . s . s s s s s s s s " } },
    [BGM_GATE_FAIL] = {
        "아쉬운 갈림길", "갈림길(아무도 못 감)", "천천히 내려앉는 3박자 단조", NULL,
        66, 3, 2, 4, 5 + 12, W_SQ12, W_TRI, 0.9f, 0.95f, 0.95f, 1, {
        "C5 - - - Ab4 - " BAR "Bb4 - - - F4 - " BAR "G4 - - - E4 - " BAR "F4 - - - - - ",
        "F4*6 " BAR "Db4*6 " BAR "C4*6 " BAR "Ab3*6 ",
        "F2*6 " BAR "Bb2*6 " BAR "C3*6 " BAR "F2*6 ",
        "k . . . . . " BAR "% " BAR "% " BAR "% " } },
    [BGM_WARN] = {
        "경보", "보스전 등장 컷(WARNING)", "반음을 오가는 경보와 말발굽", NULL,
        150, 4, 4, 2, 4 + 12, W_SQ50, W_SQ25, 0.9f, 0.95f, 0.6f, 0, {
        "B4 - - - C5 - - - B4 - - - C5 - - - " BAR "B4 - - - C5 - - - D5 - - - C5 - - - ",
        "E4*16 " BAR "E4*16 ",
        GAL("E2") BAR GAL("E2"),
        "k . . k k . . k k . . k s . s . " BAR "k . . k k . . k s s s s s s s s " } },
    [BGM_BOSS_WIN] = {
        "초파리를 잡았다", "3D 싸움 이김", "크게 울리는 승리의 장조", NULL,
        132, 4, 4, 4, 7, W_SQ50, W_SQ25, 0.9f, 0.95f, 0.6f, 1, {
        "D5 - G5 - B5 - D6 - - - B5 - D6 - G6 - " BAR "E6 - - - - - C6 - E6 - G6 - - - E6 - " BAR
        "F#6 - - - D6 - A5 - D6 - F#6 - A6 - - - " BAR "G6 - - - - - - - D6 - B5 - G5 - - - ",
        "B4*16 " BAR "C5*16 " BAR "A4*16 " BAR "B4*16 ",
        ALT("G2", "D3") BAR ALT("C3", "G2") BAR ALT("D3", "A2") BAR ALT("G2", "D3"),
        "k . h . s . h . k k h . s . h . " BAR "% " BAR "% " BAR "k . s . k . s . k s s s s s s s " } },
    [BGM_BOSS_LOSE] = {
        "날아가 버렸다", "3D 싸움 짐", "어둡게 가라앉는 느린 단조", NULL,
        64, 4, 2, 4, 2 + 12, W_SQ50, W_TRI, 0.95f, 0.95f, 0.95f, 1, {
        "A4*4 F4*4 " BAR "Bb4*4 G4*4 " BAR "E4*4 C#4*4 " BAR "D4*8 ",
        "F3*8 " BAR "G3*8 " BAR "E3*8 " BAR "F3*8 ",
        "D2*8 " BAR "G2*8 " BAR "A2*8 " BAR "D2*8 ",
        "k . . . . . . . " BAR "% " BAR "% " BAR "k . . . k . . . " } },
    [BGM_DRUMROLL] = {
        "두구두구 밑소리", "1등 발표(북이 치는 동안)", "타악 없이 낮게 깔려 조금씩 오르는 지속음", NULL,
        60, 4, 2, 4, 0, W_SQ50, W_TRI, 1.0f, 1.0f, 1.0f, 1, {
        "G4*8 " BAR "Ab4*8 " BAR "A4*8 " BAR "B4*8 ",
        "E4*8 " BAR "C4*8 " BAR "F4*8 " BAR "D4*8 ",
        "C3*8 " BAR "% " BAR "% " BAR "% ",
        ".*8 " BAR "% " BAR "% " BAR "% " } },
    [BGM_RANK] = {
        "오늘의 순위", "최종 랭킹(1등 발표의 쾅 뒤부터)", "차분하게 마무리하는 장조", NULL,
        84, 4, 2, 8, 4, W_SQ25, W_TRI, 0.9f, 0.95f, 0.9f, 1, {
        "G#5 - - - B5 - E5 - " BAR "F#5 - - - D#5 - B4 - " BAR "E5 - - - G#5 - C#6 - " BAR "B5 - - - A5 - - - " BAR
        "G#5 - B5 - E6 - - - " BAR "D#6 - - - B5 - G#5 - " BAR "A5 - C#6 - B5 - A5 - " BAR "F#5 - - - - - . . ",
        "E4*8 " BAR "D#4*8 " BAR "E4*8 " BAR "C#4*8 " BAR "E4*8 " BAR "D#4*8 " BAR "C#4*8 " BAR "D#4*8 ",
        "E2*4 B2*4 " BAR "D#2*4 F#2*4 " BAR "C#2*4 G#2*4 " BAR "A2*4 E2*4 " BAR
        "E2*4 B2*4 " BAR "G#2*4 D#2*4 " BAR "A2*4 C#3*4 " BAR "B2*4 F#2*4 ",
        "k . h . . . h . " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " BAR "% " } },
};

/* ---- 표 읽기 ---- */
static struct { int n; uint8_t s[BGM_LANES][MAXSTEPS]; } TAB[BGM_N];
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

static int parse_lane(const song_t *sg, int lane, uint8_t *out, char *why, int cap)
{
    int bar_len = sg->beats * sg->spb, n = 0, bar_at = 0, prev_bar = -1, bar_no = 1;
    const char *p = sg->lane[lane];
    if (!p) { snprintf(why, (size_t)cap, "갈래 %d가 비었음", lane); return -1; }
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
        int first, rest;
        if (strcmp(tok, "-") == 0) { first = 0; rest = 0; }
        else if (strcmp(tok, ".") == 0) { first = 1; rest = lane == 3 ? 0 : 1; }
        else if (lane == 3) {
            first = 0;
            for (const char *c = tok; *c; c++) {
                int bit = *c == 'k' ? 1 : *c == 's' ? 2 : *c == 'h' ? 4 : *c == 'o' ? 8 : -1;
                if (bit < 0) { snprintf(why, (size_t)cap, "타악 갈래의 %d마디: 모르는 \"%s\"", bar_no, tok); return -1; }
                first |= bit;
            }
            rest = 0;
        } else {
            const char *e;
            first = parse_pitch(tok, &e);
            if (first < 24 || first > 108 || *e) { snprintf(why, (size_t)cap, "갈래 %d의 %d마디: 모르는 음 \"%s\"", lane, bar_no, tok); return -1; }
            rest = 0;
        }
        if (lane == 3 && strcmp(tok, ".") == 0) first = 0;
        for (int i = 0; i < count; i++) {
            if (n >= MAXSTEPS) { snprintf(why, (size_t)cap, "갈래 %d가 %d칸을 넘음", lane, MAXSTEPS); return -1; }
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
            int k = parse_lane(sg, l, TAB[t].s[l], why, sizeof why);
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

/* ---- 연주기 ---- */
#define ATK_K   0.012f               /* 올라오기: 표본마다 남은 몫의 이만큼(시간 상수 약 2ms) */
#define DEC_K   0.00025f             /* 머무는 음량으로 줄기(약 90ms) */
#define REL_S   (1.0f / (0.030f * SND_RATE))        /* 떼기: 30ms에 1에서 0으로 */
#define FADE_OUT (1.0f / (0.12f * SND_RATE))
#define FADE_IN  (1.0f / (0.15f * SND_RATE))
#define MIX_K   (1.0f / (0.06f * SND_RATE))         /* 갈래 음량을 옮기는 빠르기(약 60ms) */
#define GAIN_K  (1.0f / (0.08f * SND_RATE))
#define TEMPO_K (1.0f / (0.5f * SND_RATE))

static const float LANE_VOL[BGM_LANES + 2] = { 0.30f, 0.13f, 0.45f, 0.40f, 0.20f, 0.12f };   /* 가락, 화음, 베이스, 타악, 따라가는 가락, 16분 하이햇 */
static const float LANE_SUS[BGM_LANES + 1] = { 0.75f, 0.70f, 0.9f, 0.0f, 0.6f };
static const float LANE_PAN[BGM_LANES + 1] = { 0.0f, -0.30f, 0.0f, 0.0f, 0.35f };

static void targets(bgm_t *b)
{
    float *m = b->mix_to;
    switch (b->var) {
    case BGM_V_SOFT:  m[0] = 0.8f; m[1] = 0.0f; m[2] = 0.9f; m[3] = 0.0f; b->tempo_to = 0.92f; break;
    case BGM_V_PULSE: m[0] = 0.0f; m[1] = 1.0f; m[2] = 1.0f; m[3] = 0.0f; b->tempo_to = 1.0f; break;
    default:          m[0] = 1.0f; m[1] = 1.0f; m[2] = 1.0f; m[3] = 1.0f; b->tempo_to = 1.0f; break;
    }
    int extra = b->var == BGM_V_FULL && b->level >= 1;
    m[4] = extra ? 1.0f : 0.0f;
    m[5] = extra ? 1.0f : 0.0f;
    if (b->var == BGM_V_FULL && b->level >= 2) b->tempo_to *= BGM_FAST;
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

static void silence(bgm_t *b)
{
    memset(b->v, 0, sizeof b->v);
    memset(b->d, 0, sizeof b->d);
    b->pos = 0.0;
    b->step = -1;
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
        silence(b);
        memcpy(b->mix, b->mix_to, sizeof b->mix);
        b->tempo = b->tempo_to;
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

static double step_samples(const song_t *s)
{
    return (double)SND_RATE * 60.0 / ((double)s->bpm * s->spb);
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
    d->env = amp;
    d->age = 0;
    d->ph = 0.0;
}

/* 새 칸에 들어섰다: 그 칸의 음을 친다 */
static void trigger(bgm_t *b, int st)
{
    const song_t *sg = &SONGS[b->track];
    int n = TAB[b->track].n;
    double sl = step_samples(sg) / b->tempo;
    const float gates[3] = { sg->lead_gate, sg->harm_gate, sg->bass_gate };
    for (int l = 0; l < 3; l++) {
        int c = TAB[b->track].s[l][st];
        if (c >= 12) note_on(&b->v[l], c, (int)(note_len(TAB[b->track].s[l], n, st) * sl * gates[l]));
        else if (c == 1) b->v[l].gate = 0;
    }
    /* 따라가는 가락: 한 칸 늦게 한 옥타브 위로, 짧게 */
    int prev = (st + n - 1) % n, c = TAB[b->track].s[0][prev];
    if (c >= 12 && c + 12 <= 120) {
        int len = note_len(TAB[b->track].s[0], n, prev);
        note_on(&b->v[4], c + 12, (int)((len < 4 ? len : 4) * sl * 0.7));
    } else if (c == 1) b->v[4].gate = 0;
    int dr = TAB[b->track].s[3][st];
    if (dr & 1) drum_hit(&b->d[0], 1.0f);
    if (dr & 2) drum_hit(&b->d[1], 1.0f);
    if (dr & 4) drum_hit(&b->d[2], 0.8f);
    if (dr & 8) drum_hit(&b->d[3], 0.7f);
    if (!(dr & 12) && b->mix_to[5] > 0.0f && b->track != BGM_DRUMROLL)     /* 16분 하이햇(세기 1 이상) */
        drum_hit(&b->d[2], 0.8f * b->mix[5]);
}

static float wave(int w, double ph)
{
    switch (w) {
    case W_SQ12: return ph < 0.125 ? 1.0f : -1.0f;
    case W_SQ25: return ph < 0.25 ? 1.0f : -1.0f;
    case W_SQ50: return ph < 0.5 ? 1.0f : -1.0f;
    default:     return 4.0f * (float)fabs(ph - 0.5) - 1.0f;
    }
}

static float voice(bgm_voice_t *v, int w, float sus, int vib)
{
    if (!v->on) return 0.0f;
    if (v->gate > 0 && v->age < v->gate) {
        if (v->age < (int)(0.008f * SND_RATE)) v->env += (1.0f - v->env) * ATK_K;
        else v->env += (sus - v->env) * DEC_K;
    } else {
        v->gate = 0;
        v->env -= REL_S;
        if (v->env <= 0.0f) { v->env = 0.0f; v->on = 0; return 0.0f; }
    }
    double f = v->f;
    if (vib && v->age > (int)(0.15f * SND_RATE)) {
        v->lfo += 5.5 / SND_RATE;
        if (v->lfo >= 1.0) v->lfo -= 1.0;
        f *= 1.0 + 0.004 * sin(TWO_PI * v->lfo);
    }
    v->ph += f / SND_RATE;
    if (v->ph >= 1.0) v->ph -= floor(v->ph);
    v->age++;
    return wave(w, v->ph) * v->env;
}

/* 타악 넷: 킥(내려가는 사인), 스네어(잡음과 낮은 삼각파), 닫힌 하이햇과 열린 하이햇(높은 쪽만 남긴 잡음) */
static void drums(bgm_t *b, float *l, float *r)
{
    static const float dk[4] = { 0.99968f, 0.99950f, 0.99820f, 0.99972f };   /* 줄어드는 빠르기(약 70, 45, 13, 80ms) */
    float s = 0.0f, hat = 0.0f;
    bgm_drum_t *d = &b->d[0];
    if (d->env > 0.0005f) {
        float f = 45.0f + 110.0f * expf(-(float)d->age / (0.03f * SND_RATE));
        d->ph += f / SND_RATE;
        s += (float)sin(TWO_PI * d->ph) * d->env;
        d->env *= dk[0];
        d->age++;
    }
    d = &b->d[1];
    if (d->env > 0.0005f) {
        float nz = noise(b);
        d->lp += (nz - d->lp) * 0.35f;
        d->ph += 185.0 / SND_RATE;
        if (d->ph >= 1.0) d->ph -= 1.0;
        float tone = d->age < (int)(0.05f * SND_RATE) ? wave(W_TRI, d->ph) * 0.5f : 0.0f;
        s += (d->lp * 0.8f + tone) * d->env;
        d->env *= dk[1];
        d->age++;
    }
    for (int k = 2; k < 4; k++) {
        d = &b->d[k];
        if (d->env <= 0.0005f) continue;
        float nz = noise(b);
        d->lp += (nz - d->lp) * 0.3f;
        hat += (nz - d->lp) * d->env * 0.55f;
        d->env *= dk[k];
        d->age++;
    }
    float g = LANE_VOL[3] * b->mix[3];
    float hg = LANE_VOL[3] * (b->mix[3] > b->mix[5] ? b->mix[3] : b->mix[5]);
    *l += s * g + hat * hg * 0.85f;
    *r += s * g + hat * hg * 1.0f;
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
                silence(b);
                memcpy(b->mix, b->mix_to, sizeof b->mix);
                b->tempo = b->tempo_to;
                b->gain = b->gain_to;
            }
        } else if (b->fade < 1.0f && b->track != BGM_NONE) {
            b->fade += FADE_IN;
            if (b->fade > 1.0f) b->fade = 1.0f;
        }
        if (b->track == BGM_NONE) continue;
        const song_t *sg = &SONGS[b->track];
        int n = TAB[b->track].n;
        for (int i = 0; i < BGM_LANES + 2; i++) {    /* 갈래 음량, 전체 음량은 곧게 옮긴다(튀지 않게) */
            float d = b->mix_to[i] - b->mix[i];
            b->mix[i] += d > MIX_K ? MIX_K : d < -MIX_K ? -MIX_K : d;
        }
        float dg = b->gain_to - b->gain;
        b->gain += dg > GAIN_K ? GAIN_K : dg < -GAIN_K ? -GAIN_K : dg;
        b->tempo += (b->tempo_to - b->tempo) * TEMPO_K;
        int st = (int)b->pos;
        if (st != b->step) { b->step = st; trigger(b, st); }
        b->pos += b->tempo / step_samples(sg);
        if (b->pos >= n) { b->pos -= n; }
        float L = 0.0f, R = 0.0f;
        const int waves[5] = { sg->lead_w, sg->harm_w, W_TRI, W_TRI, W_SQ12 };
        for (int l = 0; l < 5; l++) {
            if (l == 3) continue;
            float s = voice(&b->v[l], waves[l], LANE_SUS[l], l == 0 && sg->vib) * LANE_VOL[l] * b->mix[l];
            float pl, pr;
            snd_pan_gains(LANE_PAN[l], &pl, &pr);
            L += s * pl * 1.41421356f;
            R += s * pr * 1.41421356f;
        }
        drums(b, &L, &R);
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
