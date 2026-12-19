/* 점으로 된 입체 뇌(ui/brain3d.c)에서 계산만 하는 곳을 본다.
 *   - 자료 파일(ui/assets/brain_points.bin): 머리가 맞고 점이 2만~4만 개, 집단 중심이 있다. 명령 뉴런 집단(DNp01, DNa02, DNp09, MN9)의
 *     중심이 다 있다
 *   - 각도: 틱마다 같은 만큼 돌고 B3_TURN_TICKS틱에 한 바퀴
 *   - 돌린 점: 점들을 싼 상자(가로 0~255, 세로 0~120, 깊이 0~85) 안의 자리는 어느 각도, 어느 네모 크기에서도 네모 밖으로 나가지 않는다. 가까운 정도는 0~256
 *   - 그리기: 네모 밖은 건드리지 않는다 */
#include "ui/brain3d.h"
#include "ui/hd.h"
#include "brain.h"
#include "t.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void data(void)
{
    FILE *f = fopen(B3_PATH, "rb");
    T_CHECK(f != NULL);
    if (!f) return;
    unsigned char h[16];
    T_EQ_INT((int)fread(h, 1, 16, f), 16);
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fclose(f);
    uint32_t n;
    uint16_t nc;
    memcpy(&n, h + 8, 4);
    memcpy(&nc, h + 12, 2);
    T_CHECK(memcmp(h, "SSPB", 4) == 0 && h[4] == 1);
    T_CHECK(n >= 20000 && n <= 40000);
    T_EQ_INT((int)len, (int)(16 + 4 * n + 4 * nc));
    T_CHECK(len <= 200 * 1024);
}

int main(void)
{
    data();
    T_EQ_INT(brain3d_load(B3_PATH), brain3d_points());
    T_CHECK(brain3d_points() >= 20000);
    T_CHECK(brain3d_centers() >= 4);
    int gx, gy;
    static const int cmd[] = { BR_ESCAPE, BR_TURN_L, BR_TURN_R, BR_WALK_L, BR_WALK_R, BR_FEED };
    for (size_t i = 0; i < sizeof cmd / sizeof cmd[0]; i++) T_CHECK(brain3d_spot(cmd[i], 10, 20, 47, 26, 0, &gx, &gy));
    T_CHECK(!brain3d_spot(BRAIN_GROUP_COUNT, 10, 20, 47, 26, 0, &gx, &gy));

    /* 각도 */
    T_EQ_INT(brain3d_angle(0), 0);
    T_EQ_INT(brain3d_angle(B3_TURN_TICKS), 0);
    T_EQ_INT(brain3d_angle(B3_TURN_TICKS / 2), B3_ANG / 2);
    int bad = 0;
    for (int t = 0; t < 3 * B3_TURN_TICKS; t++) {
        int d = (brain3d_angle(t + 1) - brain3d_angle(t) + B3_ANG) % B3_ANG;
        if (d < B3_ANG / B3_TURN_TICKS || d > B3_ANG / B3_TURN_TICKS + 1) bad++;
    }
    T_EQ_INT(bad, 0);

    /* 돌린 점은 네모 안에 */
    static const int size[][2] = { { 235, 130 }, { 376, 208 }, { 141, 78 }, { 60, 60 }, { 47, 26 } };
    int out = 0, near_bad = 0;
    for (size_t k = 0; k < sizeof size / sizeof size[0]; k++)
        for (int a = 0; a < B3_ANG; a += 7)
            for (int x = 0; x <= 255; x += 15)
                for (int y = 0; y <= 120; y += 24)
                    for (int z = 0; z <= 85; z += 17) {
                        int sx, sy, nr;
                        brain3d_project(x, y, z, a, size[k][0], size[k][1], &sx, &sy, &nr);
                        if (sx < 0 || sy < 0 || sx >= size[k][0] || sy >= size[k][1]) out++;
                        if (nr < 0 || nr > 256) near_bad++;
                    }
    T_EQ_INT(out, 0);
    T_EQ_INT(near_bad, 0);

    /* 그리기: 네모 밖은 그대로 */
    image_t *im = image_new(1440, 804);
    T_CHECK(im != NULL);
    if (im) {
        size_t n = (size_t)im->w * (size_t)im->h * 3;
        memset(im->px, 0x33, n);
        px_t p = px_begin(im);
        float stim[BRAIN_GROUP_COUNT] = { 0 }, rate[BRAIN_GROUP_COUNT] = { 0 };
        stim[BR_LOOM_L] = 1.0f; rate[BR_ESCAPE] = 1.0f;
        brain3d_act_t act = { stim, rate, NULL };
        T_CHECK(brain3d_draw(&p, 231, 104, 47, 26, 37, &act));
        int x0 = p.ox + 231 * p.s, y0 = p.oy + 104 * p.s, x1 = x0 + 47 * p.s, y1 = y0 + 26 * p.s;
        size_t outside = 0, inside = 0;
        for (int y = 0; y < im->h; y++)
            for (int x = 0; x < im->w; x++) {
                const uint8_t *q = im->px + ((size_t)y * (size_t)im->w + (size_t)x) * 3;
                int in = x >= x0 && x < x1 && y >= y0 && y < y1, ch = q[0] != 0x33 || q[1] != 0x33 || q[2] != 0x33;
                if (!in && ch) outside++;
                if (in && ch) inside++;
            }
        T_EQ_INT((int)outside, 0);
        T_CHECK(inside > 1000);
        image_free(im);
    }
    T_DONE();
}
