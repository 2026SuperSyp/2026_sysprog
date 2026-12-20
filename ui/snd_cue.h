/* snd_cue.h : 게임의 사건을 효과음으로 (ui/snd_cue.c)
 *
 * 화면 연출이 이미 아는 사건의 자리에서 한 줄씩 부른다. 연출과 같은 때를 쓰려고 그 연출의 시간 함수를 그대로 쓴다
 * (카운트다운 card_count_at, 판정 fx_end_*, 숨은 보너스 award_show_spot, 1등 발표 fxb_drum_hit, 콤보 마디 fxh_mark).
 * 그리는 장은 틱을 건너뛸 수 있으므로 "지난번에 본 때와 지금 사이에 지나간 박자"를 모두 낸다.
 * 상태는 함수마다 하나이고 그 함수를 부르는 스레드 하나만 쓴다(snd_cue_boss는 수신 스레드, snd_cue_key와 snd_cue_boss_*는
 * 입력 스레드, 나머지는 그리는 스레드). 여러 스레드가 보는 것(스테이지의 소리 묶음, 관전 중인가)은 원자 값이다.
 * 소리를 켜지 않았으면(snd_init을 부르지 않은 스테이지 실행기, 봇, 검사) 아무것도 하지 않는다.
 *
 * 게임마다 다른 소리(팔레트): 같은 "점수 얻음, 실점, 탈락"이라도 스테이지 이름으로 고른 묶음의 음색으로 낸다.
 * 클라이언트는 미니게임의 세부 사건을 받지 않으므로 점수가 바뀐 양으로 사건을 가린다(stages/이름/config.ini의 점수).
 *
 * 목소리(snd_say): READY, GO!(카운트다운), FEVER!, COMBO!(10, 20, 30콤보), PERFECT!(도장), TIME UP!/FINISH!(판정의 첫 장),
 * BONUS!(첫 보너스 줄), 이겼어요!/아쉬워요(승자 공개), 안 물렸어요!/물렸어요(추격 판정), 보스전 진출!(갈림길), WARNING!(등장 컷),
 * 격파!/졌어요(보스전), 최종 일등!(1등 발표의 쾅 직후). 같은 사건의 효과음은 그대로 두고 말하는 동안 소리 스레드가 낮춘다. */
#ifndef SSP_SND_CUE_H
#define SSP_SND_CUE_H

#include <stdint.h>
#include "screen.h"
#include "protocol.h"
#include "ui/award_show.h"
#include "boss/boss.h"
#include "boss/boss_view.h"

/* 소리 묶음(팔레트) */
enum { SND_PAL_NONE, SND_PAL_ROCK, SND_PAL_SWAT, SND_PAL_FOOD, SND_PAL_FLAP, SND_PAL_WEB, SND_PAL_BOAT, SND_PAL_RUN, SND_PAL_N };
int  snd_pal_of(const char *title);              /* 스테이지 이름("돌 피하기" 등)의 묶음. 모르면 SND_PAL_NONE */
/* 지금 판의 스테이지(그리는 스레드가 단계마다). chase면 보스전 1페이즈(추격) */
void snd_cue_stage(const char *title, int chase);
/* 관전 중이면 1: 모든 소리를 작게 낸다 */
void snd_cue_watching(int on);
/* 초파리 칸이 화면의 어느 쪽에 있는가(-1 왼쪽 ~ 1 오른쪽) */
void snd_cue_fly_pan(float pan);
/* 강물: 보트 탈출을 하는 동안(진행 단계, 빨리 감기가 아닐 때) 깔린다. 그리는 장마다 부른다. 판정으로 넘어가면 0.3초에 잦아든다 */
int  snd_cue_river_on(int pal, int phase, int fast, int paused);   /* 일시 정지(paused) 동안에도 잦아든다 */
void snd_cue_ambience(int phase, int fast, int paused);

/* 미니게임: 보는 칸의 새 틱마다(ui/juice.c, 점수가 시간에 따라 오르는 판은 core/client.c).
 * ev는 COMBO_EV_*, combo는 지금 콤보, fever는 이 틱에 피버가 시작됐는가, state는 그 칸의 STAGE_*, score와 delta는 그 칸의
 * 점수와 이 틱에 바뀐 양, fly_delta는 초파리 칸의 점수가 바뀐 양, judge는 이 틱에 찍힌 판정 도장(JUDGE_*, 없으면 0) */
typedef struct { int tick, ev, combo, fever, state, score, delta, fly_delta, judge; } snd_juice_t;
void snd_cue_juice(const snd_juice_t *j);
/* 그 묶음에서 점수를 delta만큼 얻었을 때와 잃었을 때의 소리(SND_*. 소리가 없으면 -1) */
int  snd_cue_gain_kind(int pal, int delta);
int  snd_cue_loss_kind(int pal);
/* 이어서 n번째로 얻은 점수의 음 높이(반음): 장음계를 타고 오른다(도 레 미 파 솔 라 시 도, 그 위 레 미 파에서 멈춘다) */
int  snd_cue_run_step(int n);
/* 화면 사건이 dt_ms 뒤이고 들리기까지 lead_ms(출력 지연 + 말소리의 앞머리)가 걸린다: 지금 넣어야 하면 늦출 시간, 아직이면 -1 */
int  snd_cue_due(double dt_ms, int lead_ms);
double snd_cue_count_at(int k);      /* 카운트다운의 k번째(0 셋, 1 둘, 2 하나, 3 시작) 화면 사건의 때(초) */
double snd_cue_roll_at(int i);
double snd_cue_champ_roll_at(int i); /* 1등 발표의 두구두구 i번째 타의 때(장면의 시간, 초). 다 쳤으면 -1 */       /* 판정의 두구두구 i번째 타격의 때(판정 화면의 시간). 다 쳤으면 -1 */
void snd_cue_top_climb(int64_t at, int started);   /* 역대 순위의 새 기록 줄이 한 줄 앞지를 때마다 톡(한 걸음씩 높게) */
double snd_cue_roll_at_p(int i, int photo);   /* 사진 판정(ui/fx_end.h)이면 돋보기 앞에서 멈추고 마지막 한 번이 공개 순간 */
/* 이어서 n번째 PERFECT의 세기: 5의 배수에서만 1(10의 배수는 2), 그 밖은 0. 세기가 있을 때만 "Perfect!" 목소리 */
int  snd_cue_judge_lvl(int n);
/* 역전(dir 1)이나 추월당함(-1)을 알린 틱 */
void snd_cue_flip(int tick, int dir);
/* 단계: 그리는 장마다(core/client.c). phase는 PH_*, at은 그 단계를 받은 때(ms, 같은 단계를 가린다), t는 그 뒤 흐른 초,
 * ready는 내가 준비했는가(로비, 규칙 카드. 모르면 -1). 카운트다운의 3, 2, 1, 시작, 시간 끝, 준비 완료, 화면 쓸림 */
void snd_cue_phase(int phase, int64_t at, double t, int ready);
/* 규칙 카드: tc는 카드의 시간(갈림길 뒤부터, 초). 카드가 뜰 때. 넘어가는 소리는 카운트다운이 시작할 때 snd_cue_phase가 낸다 */
void snd_cue_card(int64_t at, double tc);
/* 로비와 규칙 카드: 누가 들어오고 다른 사람이 준비할 때 */
void snd_cue_seats(const phase_msg_t *ph);
/* 연장전: 그 카운트다운 단계를 받은 때 */
void snd_cue_overtime(int64_t at);
/* 연장전의 진행: 보스전의 "체력 하나 남음" 두근(SND_HP_LOW)을 SND_HEART_TICKS틱마다 고르게. 새 틱일 때만, 빨리 감는 동안은 쉰다.
 * 진행 화면의 두 점수도 같은 박자에 한 칸 뛴다(ui/play_hd.c) */
#define SND_HEART_TICKS 16
void snd_cue_heart(int tick, int fast);
/* 갈림길: fail이면 "보스전 실패", 아니면 "보스전 진출!" */
void snd_cue_gate(int64_t at, int fail);
/* 보스전 등장 컷: age_ms는 컷이 시작된 뒤 흐른 시간. WARNING 글자가 박히는 때에 경고음 */
void snd_cue_warning(int64_t at, int age_ms);
/* 랭킹 표: t는 표의 시간(초), n은 줄 수, record면 내 이름이 새 기록에 있다 */
void snd_cue_rank(int64_t at, double t, int n, int record);
/* 판정의 첫 장: "TIME UP!"(finish 0) 또는 "FINISH!"(1)를 목소리로. at은 판정 단계를 받은 때, t는 그 뒤 흐른 초 */
void snd_cue_endword(int64_t at, double t, int finish);
/* 접속이 끊김(lost 1)과 다시 붙음(0). 수신 스레드 */
void snd_cue_net(int lost);
/* 미니게임의 마지막 10초: 초가 바뀔 때마다 째깍(3초부터는 센 째깍). fast면(남은 시간을 빨리 감는 중) 내지 않는다 */
void snd_cue_clock(int tick, int ticks_left, int n_ticks, int fast);
/* 초파리 추격의 할 일 알림(내 칸의 ui_beat_read 값): 3, 2, 1이 될 때 짧은 삑, 지금(4)이 될 때 높은 삑. 새 틱일 때만 */
void snd_cue_beat(int tick, int v);
/* 판정 화면: 점수 세기의 드르륵과 땡, 보너스 한 줄마다 딩, 승자 공개 때 이김, 짐, 비겨서 통과(추격이면 그 판정),
 * 이유 한 줄의 때에 부활, 연승, 아슬, 기회를 잃음 */
void snd_cue_verdict(const round_result_t *r);
/* 숨은 보너스 공개(ui/award_show.c): 받은 사람이 뜨는 틱에 짠 */
void snd_cue_award(const award_view_t *v, double t);
/* 1등 발표(ui/fx_big.c의 art_champion): tc는 장면의 시간(초). 북채가 치는 틱에 북, 쾅에 심벌과 Winner! 목소리, 이어서 우승 팡파르 */
void snd_cue_champ(double tc);

/* 내가 누른 키(입력 스레드, 미니게임 진행 중이고 내가 뛰는 중일 때). code는 'a', 'd', 'w', 's', ' ', 'f' 가운데 하나로
 * 바꾼 것. 그 게임의 동작 소리를 바로 낸다 */
void snd_cue_key(int code);
/* 보스전의 내 조작(입력 스레드): 걸음을 보낼 때마다(소리는 걸음의 박자에 한 번, sneak이면 살금살금 작고 느리게), 뛰어오름 */
void snd_cue_boss_step(int sneak);
void snd_cue_boss_jump(void);
/* 내려섬(그리는 스레드: 화면에 그린 뜀이 끝난 때) */
void snd_cue_boss_land(void);
/* 보스전 상태를 받을 때마다(수신 스레드). 그 틱의 사건과 승패, 상태의 변화(초파리 체력, 먹기, 날갯짓 예고, 끈끈이에서
 * 벗어남, 내 체력, 무기와 살금살금). me는 내 번호(관전이면 -1), look은 내 시선, wave_r은 날갯짓 바람이 닿는 거리 */
void snd_cue_boss(const boss_snap_t *b, int me, uint16_t look, float wave_r);
/* 보스전을 그릴 때마다(그리는 스레드): 초파리 날갯소리를 화면의 눈(boss_view_eye)에서 본 좌우와 거리로 */
void snd_cue_fly(const boss_snap_t *b, const boss_view_t *v);

#endif
