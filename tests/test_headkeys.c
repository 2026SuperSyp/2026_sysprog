/* 고개 움직임을 키로 바꾸기(ui/headkeys.c)와 끄덕임 재기(ui/airpods.c의 airpods_nod).
 *   키:     고개를 가운데에서 넘게 돌리면 A/D, 숙이면 S, 들면 W가 한 번 눌리고, 그대로 있으면 키보드처럼 되풀이되는가.
 *           문턱 근처에서 떨려도 키가 깜빡이지 않는가. 가만히 있을 때 쌓인 오차가 가운데로 돌아오는가
 *   끄덕임: 가만히 있으면 똑바로 볼 때의 방향을 잡는가, 한 번 숙여 맞춘 뒤 숙이면 양수 들면 음수인가, 옆으로 기울인 것은
 *           세지 않는가, 숙인 채 오래 있으면 그 자세가 새 기준이 되는가, 에어팟을 빼 두면(방향이 딴판) 쉬는가 */
#include "ui/airpods.h"
#include "ui/headkeys.h"
#include "t.h"

#include <math.h>
#include <string.h>

/* 한 걸음(0.02초). 눌린 키들을 글자열로 돌려준다 */
static const char *step(headkeys_t *h, int64_t *now, double dyaw, double pitch)
{
    static char out[8];
    uint16_t keys[HEADKEYS_MAX];
    *now += 20;
    int n = headkeys_step(h, dyaw, pitch, 0.02, *now, keys);
    for (int i = 0; i < n; i++) out[i] = (char)keys[i];
    out[n] = '\0';
    return out;
}

/* ms 동안 가만히 있으면서 눌린 키를 모두 모은다 */
static const char *hold(headkeys_t *h, int64_t *now, double pitch, int ms)
{
    static char all[128];
    size_t n = 0;
    all[0] = '\0';
    for (int t = 0; t < ms; t += 20) {
        const char *k = step(h, now, 0.0, pitch);
        if (n + strlen(k) < sizeof all) { strcpy(all + n, k); n += strlen(k); }
    }
    return all;
}

static void test_turn(void)
{
    headkeys_t h = { 0 };
    int64_t now = 1000;
    T_CHECK(strcmp(hold(&h, &now, 0.0, 500), "") == 0);              /* 가만히 있으면 아무것도 */
    T_CHECK(strcmp(step(&h, &now, 8.0, 0.0), "") == 0);              /* 조금 돌린 것은 아니다 */
    T_CHECK(strcmp(step(&h, &now, 8.0, 0.0), "d") == 0);             /* 16도: 오른쪽 */
    T_EQ_INT(headkeys_held(&h), HEADKEY_D);
    T_CHECK(strcmp(hold(&h, &now, 0.0, 240), "") == 0);              /* 바로 되풀이하지 않는다(키보드처럼 처음에는 뜸을 들인다) */
    const char *rep = hold(&h, &now, 0.0, 600);                      /* 그대로 있으면 되풀이 */
    T_CHECK(strlen(rep) >= 5 && strlen(rep) <= 10);
    T_CHECK(strspn(rep, "d") == strlen(rep));

    step(&h, &now, -5.0, 0.0);                                       /* 11도: 문턱 아래지만 아직 놓지 않는다(떨림) */
    T_EQ_INT(headkeys_held(&h), HEADKEY_D);
    T_CHECK(strcmp(step(&h, &now, -8.0, 0.0), "") == 0);             /* 3도: 놓는다 */
    T_EQ_INT(headkeys_held(&h), 0);
    T_CHECK(strcmp(step(&h, &now, -20.0, 0.0), "a") == 0);           /* -17도: 왼쪽 */
    T_CHECK(strcmp(step(&h, &now, 34.0, 0.0), "d") == 0);            /* 한 번에 반대쪽으로: 놓고 바로 누른다(보트의 노 젓기) */
    T_EQ_INT(headkeys_held(&h), HEADKEY_D);
}

static void test_drift(void)
{
    /* 가운데 근처에 쌓인 오차는 가만히 있는 동안 사라진다. 그래서 작은 움직임이 쌓여 키가 되지 않는다 */
    headkeys_t h = { 0 };
    int64_t now = 0;
    step(&h, &now, 6.0, 0.0);
    hold(&h, &now, 0.0, 6000);
    T_CHECK(fabs(h.yaw) < 1.0);
    T_CHECK(strcmp(step(&h, &now, 8.0, 0.0), "") == 0);              /* 6도가 남아 있었다면 여기서 눌렸을 것이다 */
    /* 넘게 돌린 채로 있는 동안은 끌어당기지 않는다(돌리고 있는 것이지 오차가 아니다) */
    step(&h, &now, 12.0, 0.0);
    hold(&h, &now, 0.0, 6000);
    T_EQ_INT(headkeys_held(&h), HEADKEY_D);
    T_CHECK(h.yaw > 15.0);
}

static void test_nod_keys(void)
{
    headkeys_t h = { 0 };
    int64_t now = 0;
    T_CHECK(strcmp(step(&h, &now, 0.0, 8.0), "") == 0);
    T_CHECK(strcmp(step(&h, &now, 0.0, 16.0), "s") == 0);            /* 숙이면 S */
    T_CHECK(strcmp(step(&h, &now, 0.0, 10.0), "") == 0);             /* 아직 누르고 있다 */
    T_EQ_INT(headkeys_held(&h), HEADKEY_S);
    T_CHECK(strcmp(step(&h, &now, 0.0, 3.0), "") == 0);
    T_EQ_INT(headkeys_held(&h), 0);
    T_CHECK(strcmp(step(&h, &now, 0.0, -12.0), "w") == 0);           /* 들면 W. 드는 쪽은 덜 움직여도 된다 */
    T_CHECK(strcmp(step(&h, &now, 0.0, 0.0), "") == 0);
    T_CHECK(strcmp(step(&h, &now, 20.0, 20.0), "ds") == 0);          /* 돌리면서 숙이면 둘 다 */
    T_EQ_INT(headkeys_held(&h), HEADKEY_D | HEADKEY_S);
}

/* ---- 끄덕임 재기 ---- */
static uint64_t t_ns = 5000;

/* 중력이 (gx, gy, gz)인 표본을 sec초 동안 넣는다. moving이면 고개가 움직이는 중이다. 마지막에 잰 숙인 각도를 돌려준다 */
static double pose(airpods_nod_t *n, double gx, double gy, double gz, double sec, int moving)
{
    double out = 0.0;
    for (int k = 0; k < (int)(sec / 0.02 + 0.5); k++) {
        airpods_sample_t s = { .t_ns = (t_ns += 20000000ULL) };
        s.grav[0] = (int16_t)lround(gx); s.grav[1] = (int16_t)lround(gy); s.grav[2] = (int16_t)lround(gz);
        s.gyro[0] = moving ? 400 : 0;
        out = airpods_nod(n, &s);
    }
    return out;
}

#define RAD(d) ((d) * 3.14159265358979 / 180.0)

static void test_nod(void)
{
    airpods_nod_t n = { 0 };
    /* 똑바로: 중력은 -z. 1.5초 가만히 있어야 기준이 잡힌다 */
    pose(&n, 0, 0, -1000, 1.0, 0);
    T_EQ_INT(airpods_nod_ready(&n), 0);
    pose(&n, 0, 0, -1000, 1.0, 0);
    T_EQ_INT(airpods_nod_ready(&n), 1);
    T_EQ_INT(airpods_nod_ok(&n), 0);                                 /* 숙이는 쪽은 아직 모른다 */

    /* 20도 숙인다(중력이 y쪽으로 기운다고 하자). 맞추기 전에는 0을 돌려주고 기운 각도만 알려 준다 */
    double y20 = 1000 * sin(RAD(20)), z20 = -1000 * cos(RAD(20));
    T_CHECK(pose(&n, 0, y20, z20, 0.2, 1) == 0.0);
    T_CHECK(fabs(n.lean - 20.0) < 0.5);
    airpods_nod_learn(&n);
    T_EQ_INT(airpods_nod_ok(&n), 1);
    T_CHECK(fabs(pose(&n, 0, y20, z20, 0.1, 1) - 20.0) < 0.5);       /* 숙이면 양수 */
    T_CHECK(fabs(pose(&n, 0, -1000 * sin(RAD(15)), -1000 * cos(RAD(15)), 0.1, 1) + 15.0) < 0.5);     /* 들면 음수 */
    T_CHECK(fabs(pose(&n, 1000 * sin(RAD(20)), 0, z20, 0.1, 1)) < 1.0);                              /* 옆으로 기울인 것은 0 */
    T_CHECK(fabs(n.lean - 20.0) < 0.5);

    /* 숙인 채 가만히 있어도 2.5초까지는 기준이 그대로다: 숙인 것(S)이 풀리지 않고, 고개를 들면 0으로 돌아온다.
     * 전에는 1.5초 만에 숙인 자세가 기준이 돼서 S가 풀리고, 고개를 들면 든 것(W)으로 읽혀 W가 저절로 연달아 눌렸다 */
    T_CHECK(pose(&n, 0, y20, z20, 2.5, 0) > 18.0);
    T_CHECK(fabs(pose(&n, 0, 0, -1000, 0.1, 1)) < 1.0);
    /* 조금 기운 채(5도) 1.5초 있으면 그 자세가 기준이 된다(자세를 고쳐 앉은 것으로 본다) */
    double y5 = 1000 * sin(RAD(5)), z5 = -1000 * cos(RAD(5));
    T_CHECK(pose(&n, 0, y5, z5, 1.0, 0) > 4.0);
    T_CHECK(fabs(pose(&n, 0, y5, z5, 1.0, 0)) < 0.5);
    /* 많이 기운 채로는 4초 넘게 있어야 기준이 된다(고개를 숙이고 있는 것이 아니라 자세가 바뀐 것이다) */
    pose(&n, 0, 0, -1000, 2.0, 0);
    pose(&n, 0, y20, z20, 0.1, 1);                                   /* 숙이는 움직임(멈춰 있은 시간이 다시 0부터) */
    T_CHECK(pose(&n, 0, y20, z20, 3.5, 0) > 18.0);
    T_CHECK(fabs(pose(&n, 0, y20, z20, 1.0, 0)) < 1.0);
    T_EQ_INT(airpods_nod_ok(&n), 1);
    T_CHECK(pose(&n, 0, 0, -1000, 0.1, 1) < -15.0);                  /* 거기서 고개를 들면 음수 */
    pose(&n, 0, 0, -1000, 4.5, 0);

    /* 에어팟을 빼서 내려놓으면 방향이 딴판이 된다. 그때는 재지 않는다. 다시 꽂으면 이어서 잰다 */
    pose(&n, 1000, 0, 0, 4.5, 0);
    T_EQ_INT(airpods_nod_ok(&n), 0);
    T_CHECK(pose(&n, 940, 342, 0, 0.1, 1) == 0.0);
    pose(&n, 0, 0, -1000, 4.5, 0);
    T_EQ_INT(airpods_nod_ok(&n), 1);
    T_CHECK(fabs(pose(&n, 0, y20, z20, 0.1, 1) - 20.0) < 0.5);

    /* 켠 직후의 빈 표본(중력 0)은 건너뛴다 */
    airpods_sample_t empty = { .t_ns = (t_ns += 20000000ULL) };
    T_CHECK(airpods_nod(&n, &empty) == 0.0);
    T_EQ_INT(airpods_nod_ok(&n), 1);
}

int main(void)
{
    test_turn();
    test_drift();
    test_nod_keys();
    test_nod();
    T_DONE();
}
