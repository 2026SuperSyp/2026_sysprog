/* cfg.h : 설정 파일 불러오기 (코어 전용). 읽는 함수 cfg_get은 include/stage.h에 있다. */
#ifndef SSP_CFG_H
#define SSP_CFG_H

void cfg_load(const char *path);     /* 파일이 없으면 경고만 남긴다 */
/* cfg_get과 같되 없어도 경고를 남기지 않는다(모든 게임에 두지 않는, 실행기가 읽는 값) */
float cfg_get_opt(const char *key, float fallback);

#endif
