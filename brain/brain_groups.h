/* 진짜 뇌에서 게임이 쓰는 뉴런 집단의 표. 이 표 하나가 출처다.
 *   - tools/brain_groups.c가 이 표로 세포 유형 표(annotations.tsv)에서 뉴런을 골라 data/brain_groups.txt를 만든다.
 *   - brain/brain_real.c가 이 표의 이름으로 data/brain_groups.txt에서 집단을 찾는다.
 * 집단의 이름은 brain.h의 집단 이름(BR_...)을 그대로 글자로 쓴다. 줄 순서가 brain_groups.txt의 줄 순서다.
 * 집단을 새로 쓰려면 여기에 한 줄 넣고 make brain-groups 를 돌린다. */
#ifndef SSP_BRAIN_GROUPS_H
#define SSP_BRAIN_GROUPS_H

#include "brain.h"

#include <stddef.h>

/* 고르는 칸.
 *   BG_TYPE   cell_type이나 hemibrain_type이 값 가운데 하나
 *   BG_TASTE  cell_class가 gustatory이고 cell_sub_class가 값 가운데 하나 */
enum { BG_TYPE, BG_TASTE };
/* 쪽(side 칸). BG_BOTH는 좌우를 모두 넣는다 */
enum { BG_BOTH, BG_LEFT, BG_RIGHT };

#define BG_VALUES 2

typedef struct {
    brain_group_t group;
    const char   *name;
    int           by;                    /* BG_TYPE, BG_TASTE */
    const char   *values[BG_VALUES];     /* 빈 칸은 NULL */
    int           side;                  /* BG_BOTH, BG_LEFT, BG_RIGHT */
} brain_group_def_t;

#define BG(g, by, side, ...) { g, #g, by, { __VA_ARGS__ }, side }

static const brain_group_def_t brain_group_defs[] = {
    BG(BR_LOOM_L,    BG_TYPE,  BG_LEFT,  "LC4", "LPLC2"),
    BG(BR_LOOM_R,    BG_TYPE,  BG_RIGHT, "LC4", "LPLC2"),
    BG(BR_SUGAR,     BG_TASTE, BG_BOTH,  "sugar"),
    BG(BR_BITTER,    BG_TASTE, BG_BOTH,  "bitter"),
    /* 표에서 짠맛이라고 적힌 집단(LB3d, LB3b)은 이 모델에서 먹기를 늘린다. 먹기를 줄이는 것은
     * 'glutamate'라고 적힌 LB1e다. 초당 90번 이상 자극하면 뇌 전체가 폭주하므로 세게 넣지 않는다 */
    BG(BR_SALT,      BG_TASTE, BG_BOTH,  "glutamate"),
    BG(BR_WATER,     BG_TASTE, BG_BOTH,  "water"),
    BG(BR_ESCAPE,    BG_TYPE,  BG_BOTH,  "DNp01"),
    BG(BR_TURN_L,    BG_TYPE,  BG_LEFT,  "DNa02", "DNa01"),
    BG(BR_TURN_R,    BG_TYPE,  BG_RIGHT, "DNa02", "DNa01"),
    BG(BR_BACKWARD,  BG_TYPE,  BG_BOTH,  "MDN"),
    BG(BR_FEED,      BG_TYPE,  BG_BOTH,  "CB0701"),          /* 주둥이를 내미는 운동 뉴런(MN9) */
    /* 몸을 움직이는 명령 뉴런(보스전). 근거와 잰 값은 docs/brain-notes.md */
    BG(BR_OBJECT_L,  BG_TYPE,  BG_LEFT,  "LC9"),             /* 물체를 보는 시각 뉴런. DNp09에 가장 많이 들어온다 */
    BG(BR_OBJECT_R,  BG_TYPE,  BG_RIGHT, "LC9"),
    BG(BR_WALK_L,    BG_TYPE,  BG_LEFT,  "DNp09"),           /* 앞으로 걷기 명령 뉴런(P9, Bidaye 외 2020) */
    BG(BR_WALK_R,    BG_TYPE,  BG_RIGHT, "DNp09"),
    BG(BR_STEER_L,   BG_TYPE,  BG_LEFT,  "DNa02"),           /* 방향 전환 명령 뉴런(Rayshubskiy 외 2024) */
    BG(BR_STEER_R,   BG_TYPE,  BG_RIGHT, "DNa02"),
    BG(BR_SURFACE_L, BG_TYPE,  BG_LEFT,  "LPLC4"),           /* 착지 명령 뉴런(DNp07)에 가장 많이 들어오는 시각 뉴런 */
    BG(BR_SURFACE_R, BG_TYPE,  BG_RIGHT, "LPLC4"),
    BG(BR_AIRTURN_L, BG_TYPE,  BG_LEFT,  "DNp06"),           /* 날면서 피해 도는 명령 뉴런(Kim 외 2023) */
    BG(BR_AIRTURN_R, BG_TYPE,  BG_RIGHT, "DNp06"),
    BG(BR_LAND,      BG_TYPE,  BG_BOTH,  "DNp07"),           /* 착지 명령 뉴런(Ache 외 2019) */
};
#undef BG
#define BRAIN_GROUP_DEFS ((int)(sizeof brain_group_defs / sizeof brain_group_defs[0]))

/* 집단의 이름. 표에 없으면 NULL */
static inline const char *brain_group_name(brain_group_t g)
{
    for (int i = 0; i < BRAIN_GROUP_DEFS; i++)
        if (brain_group_defs[i].group == g) return brain_group_defs[i].name;
    return NULL;
}

#endif
