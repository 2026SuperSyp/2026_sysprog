/* fx_wipe.h : 보스전에 들어갈 때의 넘김(줄어들며 닫힘)
 *
 * 다른 넘김(규칙 설명, 판정, 랭킹이 뜰 때 왼쪽부터 쓸고 지나가는 것, core/client.c의 wipe_image)과 모양이 달라서,
 * 넘김만 보고도 "이번에는 다른 판(보스전)이 온다"를 안다. 보스전 갈림길("보스전 진출!")의 마지막 FX_SHRINK_MS 동안
 * 그 화면이 가운데로 줄어들며 검은 테두리가 조여 오고, 다 닫히면 검은 화면에서 등장 컷(WARNING)이 시작된다.
 * 장마다 화면 전체가 바뀌므로 매끄럽게 줄이지 않고 몇 단계로 끊는다(Sixel로 보내는 장 수를 줄인다). */
#ifndef SSP_FX_WIPE_H
#define SSP_FX_WIPE_H

#include "ui.h"

struct image;                        /* ui/hd.h */

#define FX_SHRINK_MS 600             /* 넘김의 길이(12틱): 다섯 단계로 줄어든 뒤 두 틱 동안 다 검다 */

/* 넘김이 시작된 뒤 ms가 지났을 때 남은 그림의 크기(1이 원래 크기, 0이면 다 닫혔다). 넘김 밖이면 -1 */
float fx_shrink_scale(int ms);
/* 그림을 가운데로 scale배 줄이고 바깥을 검게 칠한다. 줄어든 그림의 가장자리에 금빛 테를 두른다 */
void fx_shrink_image(struct image *im, float scale);
/* 같은 것을 캔버스(글자 칸 화면)에 */
void fx_shrink_canvas(canvas_t *c, float scale);

#endif
