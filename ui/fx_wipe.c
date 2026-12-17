/* 보스전에 들어갈 때의 넘김(fx_wipe.h). 갈림길 화면이 가운데로 줄어들며 닫힌다.
 *
 * 단계: 100ms(2틱)마다 한 번씩 작아지고(0.84 -> 0.64 -> 0.42 -> 0.20 -> 0.06), 마지막 2틱은 다 검다. 나가는 것은
 * 점점 빨리 빠져야 자연스러워서 뒤로 갈수록 크게 줄인다. 단계 사이에는 그림이 바뀌지 않아 보낼 것이 없다.
 * 줄인 그림은 가장 가까운 픽셀을 가져온다. 한 단계가 0.1초뿐이라 글자의 한 줄이 빠지는 것은 보이지 않는다 */
#include "ui/fx_wipe.h"
#include "ui/hd.h"
#include "ui/ui_internal.h"

#include <stdlib.h>
#include <string.h>

static const float steps[] = { 0.84f, 0.64f, 0.42f, 0.20f, 0.06f, 0.0f };
#define N_STEPS ((int)(sizeof steps / sizeof steps[0]))

float fx_shrink_scale(int ms)
{
    if (ms < 0 || ms >= FX_SHRINK_MS) return -1.0f;
    int k = ms * N_STEPS / FX_SHRINK_MS;
    return steps[k < N_STEPS ? k : N_STEPS - 1];
}

/* 줄어든 그림이 놓이는 네모: 가운데를 지키고 w x h의 scale배 */
static void shrunk_rect(int w, int h, float scale, int *x0, int *y0, int *sw, int *sh)
{
    *sw = (int)((float)w * scale + 0.5f);
    *sh = (int)((float)h * scale + 0.5f);
    *x0 = (w - *sw) / 2;
    *y0 = (h - *sh) / 2;
}

void fx_shrink_image(image_t *im, float scale)
{
    static uint8_t *copy;
    static size_t cap;
    if (!im || scale >= 1.0f) return;
    size_t bytes = (size_t)im->w * (size_t)im->h * 3;
    int x0, y0, sw, sh;
    shrunk_rect(im->w, im->h, scale < 0.0f ? 0.0f : scale, &x0, &y0, &sw, &sh);
    if (sw < 2 || sh < 2) { memset(im->px, 0, bytes); return; }
    if (cap < bytes) {
        uint8_t *p = realloc(copy, bytes);
        if (!p) { memset(im->px, 0, bytes); return; }
        copy = p;
        cap = bytes;
    }
    memcpy(copy, im->px, bytes);
    memset(im->px, 0, bytes);
    /* 줄인 네모의 픽셀마다 원래 그림에서 같은 몫의 자리를 가져온다. 가운데 픽셀은 가운데 픽셀이 된다 */
    float cx = (float)im->w * 0.5f, cy = (float)im->h * 0.5f;
    for (int y = y0; y < y0 + sh; y++) {
        int sy = (int)(cy + ((float)y - cy) / scale);
        if (sy < 0) sy = 0;
        if (sy >= im->h) sy = im->h - 1;
        const uint8_t *src = copy + (size_t)sy * (size_t)im->w * 3;
        uint8_t *dst = im->px + ((size_t)y * (size_t)im->w + (size_t)x0) * 3;
        for (int x = x0; x < x0 + sw; x++, dst += 3) {
            int sx = (int)(cx + ((float)x - cx) / scale);
            if (sx < 0) sx = 0;
            if (sx >= im->w) sx = im->w - 1;
            memcpy(dst, src + (size_t)sx * 3, 3);
        }
    }
    /* 조여 오는 테: 줄어든 그림의 가장자리에 금빛 선(다른 넘김의 경계선과 같은 색) */
    float t = (float)im->w / 480.0f;
    if (t < 1.0f) t = 1.0f;
    hd_rrect_stroke(im, (float)x0 - t, (float)y0 - t, (float)sw + 2.0f * t, (float)sh + 2.0f * t, 0.0f, t, hd_rgb(250, 215, 70), 1.0f);
}

void fx_shrink_canvas(canvas_t *c, float scale)
{
    static color_t *copy;
    static size_t cap;
    if (!c || scale >= 1.0f) return;
    size_t n = (size_t)c->w * (size_t)c->h;
    int x0, y0, sw, sh;
    shrunk_rect(c->w, c->h, scale < 0.0f ? 0.0f : scale, &x0, &y0, &sw, &sh);
    if (sw < 2 || sh < 2) { ui_clear(c, C_BLACK); return; }
    if (cap < n) {
        color_t *p = realloc(copy, n * sizeof *p);
        if (!p) { ui_clear(c, C_BLACK); return; }
        copy = p;
        cap = n;
    }
    memcpy(copy, c->px, n * sizeof *copy);
    ui_clear(c, C_BLACK);
    float cx = (float)c->w * 0.5f, cy = (float)c->h * 0.5f;
    for (int y = y0; y < y0 + sh; y++) {
        int sy = (int)(cy + ((float)y - cy) / scale);
        if (sy < 0) sy = 0;
        if (sy >= c->h) sy = c->h - 1;
        for (int x = x0; x < x0 + sw; x++) {
            int sx = (int)(cx + ((float)x - cx) / scale);
            if (sx < 0) sx = 0;
            if (sx >= c->w) sx = c->w - 1;
            c->px[(size_t)y * (size_t)c->w + (size_t)x] = copy[(size_t)sy * (size_t)c->w + (size_t)sx];
        }
    }
    if (x0 > 0 && y0 > 0) {                          /* 금빛 테(한 픽셀) */
        ui_rect(c, x0 - 1, y0 - 1, sw + 2, 1, C_YELLOW);
        ui_rect(c, x0 - 1, y0 + sh, sw + 2, 1, C_YELLOW);
        ui_rect(c, x0 - 1, y0, 1, sh, C_YELLOW);
        ui_rect(c, x0 + sw, y0, 1, sh, C_YELLOW);
    }
}
