/* sneak_want.h : 3D 싸움에서 Shift를 누른 채 움직이는 동안만 살금살금
 *
 * 서버의 살금살금은 켜고 끄는 상태다(BOSS_SNEAK, 클라이언트는 'c'를 보낸다). 사람은 그 키를 누르지 않는다.
 * 클라이언트가 바라는 상태를 정하고, 받은 상태(boss_snap_t의 p[me].sneak)와 다를 때만 그 키를 보내 맞춘다.
 * 받은 상태와 견주므로 재접속, 쓰러짐, 새 판에서도 어긋난 채로 남지 않는다.
 *
 * 바라는 상태
 *   - 터미널이 키의 누름과 뗌을 따로 알려 주면(Windows Terminal의 win32-input-mode, ui/term.c가 켠다): 이동 키가
 *     눌려 있고 그 키의 마지막 사건에 Shift가 함께 눌려 있었으면 살금. 키를 떼면 바로 보통이다.
 *   - 알려 주지 않는 터미널: Shift는 따로 오지 않고, Shift와 함께 누른 이동 키는 대문자 W A S D로 온다.
 *     마지막으로 온 이동 글자가 대문자이면 살금, 소문자이면 보통. 이동 글자가 SNEAK_IDLE_MS 동안 오지 않으면
 *     멈춘 것으로 보고 보통이다. 키를 누르고 있어도 터미널은 처음에 0.25~0.5초 쉬었다가 되풀이하므로 그보다 길게 둔다.
 *   - Caps Lock이 켜져 있으면 글자의 대소문자가 뒤집혀 거꾸로 된다(키 안내 화면에 적어 둔다).
 * 함수와 상수뿐이고 전역 변수는 없다(tests/test_sneak_want.c) */
#ifndef SSP_SNEAK_WANT_H
#define SSP_SNEAK_WANT_H

#include <stdint.h>
#include <string.h>

#define SNEAK_IDLE_MS 600        /* 이동 글자가 이만큼 오지 않으면 멈춘 것으로 친다(누름과 뗌을 알려 주지 않는 터미널) */
#define SNEAK_WAIT_MS 400        /* 맞추는 키를 보낸 뒤 받은 상태가 바뀌기를 기다리는 시간. 넘으면 다시 보낸다 */

typedef struct {
    int     have_key, upper;     /* 이동 글자가 온 적이 있는가, 마지막 것이 대문자였는가 */
    int64_t key_at;              /* 마지막 이동 글자가 온 때(ms) */
    int     waiting;             /* 맞추는 키를 보내고 받은 상태가 바뀌기를 기다리는 중 */
    int64_t sent_at;
} sneak_want_t;

static inline void sneak_want_reset(sneak_want_t *s) { memset(s, 0, sizeof *s); }

/* 누름과 뗌을 알려 주지 않는 터미널에서 온 글자. 이동 글자(w a s d, W A S D)이면 적고 1을 돌려준다 */
static inline int sneak_want_key(sneak_want_t *s, int code, int64_t now)
{
    int lower = code | 0x20;
    if (code <= 0 || code >= 128 || !(lower == 'w' || lower == 'a' || lower == 's' || lower == 'd')) return 0;
    s->have_key = 1;
    s->upper = code >= 'A' && code <= 'Z';
    s->key_at = now;
    return 1;
}

/* 지금 바라는 상태(1 살금살금). held_any: 누름과 뗌을 알려 주는 터미널에서 이동 키가 하나라도 눌려 있다,
 * held_shift: 그 키의 마지막 사건에 Shift가 함께 눌려 있었다 */
static inline int sneak_want(const sneak_want_t *s, int held_any, int held_shift, int64_t now)
{
    if (held_any) return held_shift != 0;
    return s->have_key && s->upper && now - s->key_at < SNEAK_IDLE_MS;
}

/* 서버에 맞추는 키를 지금 보낼까. can: 지금 걸을 수 있다(살아 있고 싸우는 중), have: 받은 상태.
 * 1을 돌려주면 부르는 쪽이 그 키를 한 번 보낸다 */
static inline int sneak_want_sync(sneak_want_t *s, int want, int can, int have, int64_t now)
{
    if (!can || (want != 0) == (have != 0)) { s->waiting = 0; return 0; }
    if (s->waiting && now - s->sent_at < SNEAK_WAIT_MS) return 0;
    s->waiting = 1;
    s->sent_at = now;
    return 1;
}

#endif
