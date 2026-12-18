/* snd_cue.h : 게임의 사건을 효과음으로 (ui/snd_cue.c)
 *
 * 화면 연출이 이미 아는 사건의 자리에서 한 줄씩 부른다. 연출과 같은 때를 쓰려고 그 연출의 시간 함수를 그대로 쓴다
 * (카운트다운 card_count_at, 판정 fx_end_*, 숨은 보너스 award_show_spot, 1등 발표 fxb_drum_hit, 콤보 마디 fxh_mark).
 * 그리는 장은 틱을 건너뛸 수 있으므로 "지난번에 본 때와 지금 사이에 지나간 박자"를 모두 낸다.
 * 상태는 함수마다 하나이고 그 함수를 부르는 스레드 하나만 쓴다(snd_cue_boss는 수신 스레드, 나머지는 그리는 스레드).
 * 소리를 켜지 않았으면(snd_init을 부르지 않은 스테이지 실행기, 봇, 검사) 아무것도 하지 않는다. */
#ifndef SSP_SND_CUE_H
#define SSP_SND_CUE_H

#include <stdint.h>
#include "screen.h"
#include "ui/award_show.h"
#include "boss/boss.h"
#include "boss/boss_view.h"

/* 미니게임: 보는 칸의 새 틱마다(ui/juice.c). ev는 COMBO_EV_*, combo는 지금 콤보, fever는 이 틱에 피버가 시작됐는가,
 * state는 그 칸의 STAGE_*. 점수(삑), 실점(퍽), 콤보 마디(3, 5, 10, 20, 30), 피버, 탈락 */
void snd_cue_juice(int tick, int ev, int combo, int fever, int state);
/* 단계: 그리는 장마다(core/client.c). phase는 PH_*, at은 그 단계를 받은 때(ms, 같은 단계를 가린다), t는 그 뒤 흐른 초,
 * ready는 내가 준비했는가(로비, 규칙 카드. 모르면 -1). 카운트다운의 3, 2, 1, 시작, 시간 끝, 준비 완료 */
void snd_cue_phase(int phase, int64_t at, double t, int ready);
/* 미니게임의 마지막 10초: 초가 바뀔 때마다 째깍. fast면(남은 시간을 빨리 감는 중) 내지 않는다 */
void snd_cue_clock(int tick, int ticks_left, int n_ticks, int fast);
/* 판정 화면: 보너스 한 줄마다 딩, 승자 공개 때 이김, 짐, 비겨서 통과 */
void snd_cue_verdict(const round_result_t *r);
/* 숨은 보너스 공개(ui/award_show.c): 받은 사람이 뜨는 틱에 짠 */
void snd_cue_award(const award_view_t *v, double t);
/* 1등 발표(ui/fx_big.c의 art_champion): c는 발표의 틱(밖이면 -1). 북채가 치는 틱에 북, 쾅에 심벌, 이어서 우승 팡파르 */
void snd_cue_champ(int c);
/* 보스전 상태를 받을 때마다(수신 스레드). 그 틱의 사건과 승패. me는 내 번호(관전이면 -1), look은 내 시선 */
void snd_cue_boss(const boss_snap_t *b, int me, uint16_t look);
/* 보스전을 그릴 때마다(그리는 스레드): 초파리 날갯소리를 화면의 눈(boss_view_eye)에서 본 좌우와 거리로 */
void snd_cue_fly(const boss_snap_t *b, const boss_view_t *v);

#endif
