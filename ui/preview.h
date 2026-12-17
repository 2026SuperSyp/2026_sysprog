/* preview.h : 규칙 카드의 미리보기 그림 (코어 전용)
 *
 * 규칙 카드(ui/card_hd.c)는 진행 화면의 내 칸 자리에 그 게임을 실제로 찍은 장면 2~4장을 0.5초쯤씩 되풀이해 보여 주고,
 * 그 위에 게임이 쓰는 키 묶음(키보드에 놓인 모양)을 한 자리에 겹쳐 그려 장면마다 그때 누르는 키를 눌린 모양으로 바꾼다.
 * 장면은 스테이지를 정해 둔 키로 돌려 찍어 저장소에 넣어 둔 자료다(ui/assets/preview/스테이지이름.pvw, 만드는 도구
 * tools/preview_cap.c, make previews). 클라이언트는 스테이지의 폴더 이름을 모르고 게임 이름(stage_info_t의 title)만
 * 받으므로 자료 안에 게임 이름을 적어 두고 그것으로 찾는다.
 *
 * 파일 형식 (숫자는 리틀 엔디언)
 *   머리      "SSPV", 판 번호(1바이트, 지금 1), 장면 수 n(1바이트, 1~PV_MAX_SCENES), 칸 너비와 높이(1바이트씩, PANE_W, PANE_H),
 *             키 묶음의 자리(1바이트, 0이면 장면을 보고 고른다, 1~PV_SPOTS면 pv_key_spot의 그 후보)
 *   게임 이름  길이(1바이트, 1~PV_TITLE_MAX-1)와 UTF-8 글자
 *   장면 n개  키 이름의 길이(1바이트, 0~PV_KEY_MAX-1)와 글자("A", "SPACE" 등. 0이면 키를 그리지 않는다),
 *             보이는 시간(2바이트, ms, 100~5000), 그림의 바이트 수(4바이트), 그림
 *   그림      칸의 색 번호(color_t)를 왼쪽 위부터 한 줄씩 이어 (개수 1~255, 색 번호) 쌍으로 줄인 것. 개수의 합이 칸의
 *             픽셀 수와 같아야 하고 색 번호는 PV_COLOR_MAX보다 작아야 한다
 *   꼬리      앞의 모든 바이트의 FNV-1a 32비트 값(4바이트). 깨진 파일을 가려낸다
 * 일곱 스테이지의 자료를 합쳐 40KB쯤이다(장면 하나가 0.4~3KB). */
#ifndef SSP_PREVIEW_H
#define SSP_PREVIEW_H

#include <stddef.h>
#include <stdint.h>
#include "ui.h"

#define PV_MAX_SCENES 4
#define PV_TITLE_MAX  64
#define PV_KEY_MAX    16
#define PV_COLOR_MAX  64             /* 색 번호의 한도(스테이지 색 24개와 코어 색. ui/palette.c) */
#define PV_DIR        "ui/assets/preview"
#define PV_SPOTS      8              /* 키 묶음 자리의 후보 수(pv_key_spot) */

typedef struct {
    char key[PV_KEY_MAX];            /* 이 장면에서 누르는 키("A", "D", "W", "SPACE"). 빈 글자열이면 그리지 않는다 */
    int ms;                          /* 보이는 시간 */
    uint8_t *px;                     /* PANE_W * PANE_H개의 색 번호 */
} pv_scene_t;

typedef struct {
    char title[PV_TITLE_MAX];        /* 게임 이름 */
    int n;
    int spot;                        /* 키 묶음의 자리: 0이면 장면을 보고 고르고, 1~PV_SPOTS면 그 후보(만드는 도구가 정한다) */
    pv_scene_t scene[PV_MAX_SCENES];
} pv_t;

/* 자료로 만든다. out이 NULL이거나 cap이 모자라면 필요한 바이트 수만 돌려준다. 잘못된 값이면 0 */
size_t pv_encode(const pv_t *p, uint8_t *out, size_t cap);
/* 읽는다. 형식이 틀리거나 깨졌으면 -1이고 out은 비어 있다(pv_free하지 않아도 된다). 맞으면 0이고 그림을 새로 잡는다 */
int  pv_decode(const uint8_t *buf, size_t len, pv_t *out);
void pv_free(pv_t *p);

/* 목록에서 게임 이름이 같은 것. 없으면 NULL */
const pv_t *pv_lookup(const pv_t *list, int n, const char *title);
/* 처음 부를 때 PV_DIR의 *.pvw를 모두 읽어 두고(틀린 파일은 건너뛴다) 게임 이름으로 찾는다. 그리는 스레드에서만 부른다 */
const pv_t *pv_find(const char *title);

/* 되풀이: t초에 보이는 장면의 번호. at에 그 장면이 뜬 뒤 흐른 초를 돌려준다(NULL이면 돌려주지 않는다) */
int pv_scene_at(const pv_t *p, double t, double *at);

/* 키 묶음(w x h칸)을 놓을 자리(칸 기준 왼쪽 위). 후보는 1 아래 왼쪽, 2 아래 오른쪽, 3 가운데 왼쪽, 4 가운데 오른쪽,
 * 5 위 왼쪽, 6 위 오른쪽, 7 아래 가운데, 8 위 가운데(가장자리에서 2칸 띄운다). p->spot이 후보 번호면 그것을 쓰고, 0이면
 * 장면들이 가장 덜 붐비는 후보를 고른다(장면마다 가장 흔한 색이 아닌 픽셀에 1, 장면 사이에 바뀌는 픽셀에는 더 크게.
 * 같으면 번호가 작은 것). 장면이 바뀌어도 묶음이 옮겨 다니지 않게 모든 장면에 한 자리다. 못 정하면 -1 */
int pv_key_spot(const pv_t *p, int w, int h, int *x, int *y);

#endif
