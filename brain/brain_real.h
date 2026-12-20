/* brain_real.h : 진짜 뇌를 게임 틱에 맞춰 돌리는 부분 (코어 전용) */
#ifndef SSP_BRAIN_REAL_H
#define SSP_BRAIN_REAL_H

#include <stdint.h>
#include "brain/brain_host.h"

/* dir 안의 brain.bin과 brain_groups.txt를 연다. 0이면 성공. */
int  brain_real_open(const char *dir);
int  brain_real_ready(void);
void brain_real_reset(uint32_t seed);

/* 한 틱을 계산한다. stim은 이번 틱의 자극, rate는 다음 틱에 보여 줄 반응이다(각각 BRAIN_GROUP_COUNT개). */
void brain_real_tick(const float *stim, float *rate);

const brain_map_t *brain_real_map(void);

/* 자발적 좌우 움직임(우리가 더한 것. 논문 모델은 자극이 없으면 조용하다). 방향 전환 명령 뉴런(DNa02)에 흥분성 시냅스를
 * 가장 많이 보내는 뉴런 다섯(좌우 따로, 게임 집단 밖)에, 평균으로 돌아오는 무작위 걸음 x(시간 상수 tau_s초, 표준 편차 1)에
 * 따라 x > 0이면 왼쪽에 hz * x, x < 0이면 오른쪽에 hz * (-x)로 초당 발화를 넣는다. 방향 명령은 뇌가 계산해서 나온다.
 * hz가 0이면 논문 모델 그대로다. 난수는 brain_real_reset의 씨앗에서 나온다 */
void brain_real_wander(float hz, float tau_s);
/* 게임이 정한 세기(설정 파일의 brain_wander). 환경 변수 SSP_BRAIN_WANDER_HZ가 있으면 무시한다(실험이 이긴다) */
void brain_real_wander_game(float hz);
/* 도약 길의 입구에 넣는 자발적 입력(우리가 더한 것). 거대 섬유 뉴런 DNp01(BR_ESCAPE)에 흥분성 시냅스를 가장 많이 보내는
 * 뉴런 다섯에, 좌우 움직임과 따로 도는 평균으로 돌아오는 무작위 걸음 y의 양수 쪽만큼 hz * y로 초당 발화를 넣는다(바람이나
 * 공기의 흐름 같은 갑작스러운 감각 입력). 도약 명령은 뇌가 계산해서 나온다. 0이면 끔. 설정 파일의 brain_wander_escape.
 * 환경 변수 SSP_BRAIN_WANDER_ESC가 있으면 그것이 이긴다 */
void brain_real_wander_escape(float hz);      /* 위치 자료(brain_map.bin)가 없으면 NULL */

#endif
