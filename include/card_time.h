/* card_time.h : 규칙 카드의 때 가운데 서버와 클라이언트가 같이 쓰는 것
 *
 * 미니게임의 규칙 카드는 처음 CARD_REEL_MS 동안 "다음 게임" 돌림판이 돈다(클라이언트, ui/card_hd.c). 서버는 뛰는 사람이
 * 모두 스페이스를 누르면 카드를 넘기는데(core/server.c의 card_check), 돌림판이 멈춘 것을 보기 전에 넘어가지 않게 사람이
 * 있는 판의 미니게임 카드는 뜬 뒤 CARD_HOLD_MS까지는 둔다(누른 것은 그때도 바로 센다). 보스전 1페이즈의 카드와 검사용
 * 빠른 모드(--fast)는 전과 같다 */
#ifndef SSP_CARD_TIME_H
#define SSP_CARD_TIME_H

#define CARD_REEL_MS 1200            /* 돌림판이 멈추는 때 */
#define CARD_HOLD_MS 1500            /* 모두 눌러도 카드를 두는 때(멈춘 게임을 0.3초는 본다) */

#endif
