# 슈퍼 시프 파티 빌드 규칙
#
#   make                         전부 빌드
#   make help                    이 명령 목록을 보여 줌
#   make syscalls                게임이 실제로 부르는 시스템 콜의 종류를 셈 (빌드된 목적 파일에서)
#   make test                    자동 검사
#   make test-fail               고장 상황 검사 (스테이지 죽이기, 접속 끊기, 잘못된 메시지, 스레드 경합, 데몬 등 12가지)
#   make run STAGE=이름          스테이지 하나를 3분할 화면으로 실행 (SEED=, PLAYERS=, BRAIN=fast|slow|real)
#   make bot STAGE=이름          화면 없이 여러 판을 돌려 검사
#   make screen SCREEN=이름      화면 하나를 예시 상태로 띄움 (CASE=)
#   make log STAGE=이름          스테이지 로그를 따라 읽음
#   make termbench               터미널 속도 측정
#   make sound-test              효과음을 하나씩 이름을 찍으며 내 본다(무엇으로 소리를 내는지 먼저 알린다)
#   make server                  서버를 띄움 (PORT=, ORDER=이름,이름, BRAIN=. ORDER를 빼면 서버의 기본 순서: 여섯 게임 가운데 네 개가 섞여 나옴)
#   make client                  서버에 접속 (HOST=, PORT=, NAME=)
#   make play                    게임 창을 열어 게임 실행 (WSL의 Windows Terminal: 글자 크기를 맞춘 전체 화면 창을 새로 엶)
#   make demo-local              한 컴퓨터에서 서버, 봇 2명, 사람 1명으로 한 판 (진짜 뇌. 자료가 없으면 먼저 받음. BRAIN=fast면 규칙 뇌)
#   make brain-data              진짜 뇌에 필요한 자료를 받아 data/ 에 준비 (한 번만. 약 126MB. curl과 C 도구로)
#   make brain-groups            뇌 자료 가운데 뉴런 집단 목록과 위치만 다시 만듦 (1초쯤. 서버가 "뇌 자료가 옛것"이라고 할 때)
#   make brainprobe              진짜 뇌에 자극을 넣어 보고 반응과 계산 시간을 표로 봄
#   make test-stage STAGE=이름   그 스테이지가 서버에서도 도는지 봄(서버 + 봇 2명으로 2라운드). BRAIN=real도 됨
#   make brain-table [BRAIN=real] 자극의 세기별로 뇌의 반응을 표로 봄(스테이지 수치를 정할 때)
#   make bossbot [BRAIN=real]    보스전 계산부를 화면 없이 여러 판 돌려 전략별 승률을 표로 봄
#   make boss-train [BRAIN=real] 보스전의 수치를 봇과의 대전으로 맞춤(CPU 수만큼 프로세스를 띄움. 결과는 boss/trained.ini)
#   make brain-compare           대조 실험: 진짜 배선과 섞은 배선의 반응을 나란히 봄 (섞은 배선이 없으면 씨앗 1로 만듦. BRAIN=shuffled로 실행도 됨)
#   make previews                규칙 카드의 미리보기 자료를 다시 만듦 (ui/assets/preview/. 스테이지를 정해 둔 키로 돌려 찍는다)
#   make release                발표용 빌드를 build/release/ 에 만듦 (make MODE=release 와 같다)
#
# 빌드 방식은 두 가지다. 위의 어느 명령에나 MODE=release 를 붙일 수 있다(예: make server MODE=release).
#   MODE=dev (기본)              build/dev/ 에 만든다. 메모리 검사를 켠다. 만들고 검사할 때 쓴다
#                                (검사 도구가 없는 컴퓨터에서는 저절로 검사 없이 빌드한다)
#   MODE=release                 build/release/ 에 만든다. 검사 없이 최적화한다. 발표할 때 쓴다
#
# 경로는 전부 상대 경로다. 저장소 폴더 이름에 공백이 있어도 깨지지 않게 하려는 것이다.

.DEFAULT_GOAL := all

# 환경 변수에서 온 값은 쓰지 않는다. WSL에는 NAME 같은 환경 변수가 이미 있다.
define only_from_cmdline
ifeq ($$(origin $(1)),environment)
override $(1) :=
endif
endef
$(foreach v,STAGE SEED PLAYERS SCREEN CASE BRAIN HOST PORT ORDER NAME MODE,$(eval $(call only_from_cmdline,$(v))))

# 빌드 방식. 방식마다 폴더가 달라서 두 방식의 목적 파일은 섞이지 않는다.
override MODE := $(or $(MODE),dev)

CC      := gcc
B       := build/$(MODE)
ifeq ($(MODE),dev)
# 메모리 검사 도구(libasan, libubsan)가 깔려 있지 않은 컴퓨터에서도 make 가 되게 한다.
# 검사를 켠 빈 프로그램이 링크되는지 먼저 보고, 안 되면 검사 없이 빌드한다(알림 한 줄).
SAN     := -fsanitize=address,undefined -fno-sanitize-recover=undefined
ifeq ($(shell d=$$(mktemp -d) && printf 'int main(void){return 0;}\n' | $(CC) $(SAN) -x c - -o $$d/a 2>/dev/null && echo ok; rm -rf "$$d"),)
$(info 알림: 메모리 검사 도구(libasan, libubsan)가 없어 검사 없이 빌드합니다.)
SAN     :=
endif
CFLAGS  := -std=gnu11 -Wall -Wextra -g -O1 -fno-omit-frame-pointer $(SAN) \
           -D_GNU_SOURCE -Iinclude -I. -MMD -MP -pthread
LDFLAGS := $(SAN) -pthread
else ifeq ($(MODE),release)
# assert는 남긴다(NDEBUG를 주지 않는다).
CFLAGS  := -std=gnu11 -Wall -Wextra -g -O2 -D_GNU_SOURCE -Iinclude -I. -MMD -MP -pthread
LDFLAGS := -pthread
else
$(error MODE는 dev 또는 release 입니다 (받은 값: $(MODE)))
endif
LDLIBS  := -lm

# 터미널을 쓰는 프로그램이 어떻게 끝났든 터미널을 되돌린다.
RESTORE := stty sane 2>/dev/null; printf '\033[?9001l\033[?1004l\033[?1003l\033[?1006l\033[?25h\033[?1049l\033[0m'

# ---- 소스 목록 -------------------------------------------------------------
KIT_SRC    := $(filter-out brain/brain_proc.c,$(wildcard ui/*.c brain/*.c boss/*.c core/log.c core/cfg.c core/rng.c) core/ranking.c core/toplist.c)
HOST_SRC   := $(wildcard core/stage_host.c core/stage_main.c core/host_bot.c core/host_local.c core/host_pipe.c \
                         core/default_screens.c core/scenes.c core/msg.c core/frame.c)
NET_SRC    := $(wildcard core/server.c core/client.c core/brain_sup.c core/selfdir.c brain/brain_proc.c)
SCREEN_SRC := $(wildcard screens/*.c)
TEST_SRC   := $(wildcard tests/test_*.c)
STAGES     := $(notdir $(patsubst %/,%,$(wildcard stages/*/)))
STAGE_SRC  := $(wildcard stages/*/*.c)

KIT_OBJ    := $(patsubst %.c,$(B)/%.o,$(KIT_SRC))
HOST_OBJ   := $(patsubst %.c,$(B)/%.o,$(HOST_SRC))
SCREEN_OBJ := $(patsubst %.c,$(B)/%.o,$(SCREEN_SRC))
TEST_BIN   := $(patsubst tests/%.c,$(B)/tests/%,$(TEST_SRC))

# 실행기가 있을 때만 스테이지 실행 파일을 만든다.
ifneq ($(wildcard core/stage_main.c),)
STAGE_BIN  := $(addprefix $(B)/stage_,$(STAGES))
endif
ifneq ($(wildcard tools/screen_preview.c),)
TOOL_BIN   += $(B)/screen_preview
endif
ifneq ($(wildcard tools/termbench.c),)
TOOL_BIN   += $(B)/termbench
endif
ifneq ($(wildcard core/server.c),)
TOOL_BIN   += $(B)/server $(B)/client $(B)/brain_proc
endif
ifneq ($(wildcard tools/brainprobe.c),)
TOOL_BIN   += $(B)/brainprobe
endif
ifneq ($(wildcard tools/bossbot.c),)
TOOL_BIN   += $(B)/bossbot
endif
ifneq ($(wildcard tools/braintable.c),)
TOOL_BIN   += $(B)/braintable
endif
TOOL_BIN   += $(B)/brain_groups $(B)/sound_test
# 혼자 링크하는 작은 도구들(tools/이름.c 하나가 실행 파일 하나). 다른 프로그램을 띄우는 일은 tools/spawn.h로 한다
SOLO_TOOLS := brain_data stagecheck syscalls botcheck brain_compare play brain_points
TOOL_BIN   += $(addprefix $(B)/,$(SOLO_TOOLS))

ALL_SRC := $(KIT_SRC) $(HOST_SRC) $(NET_SRC) $(SCREEN_SRC) $(TEST_SRC) $(STAGE_SRC) $(wildcard tools/*.c)

.PHONY: previews help syscalls test-stage brain-table bossbot boss-train all test run bot screen log termbench brain-data brain-groups brain-check brainprobe server client demo-local clean need-stage need-screen test-fail release
all: $(KIT_OBJ) $(STAGE_BIN) $(TOOL_BIN)

# 검사가 띄우는 클라이언트는 소리를 내지 않는다(SSP_SOUND=0). 검사를 돌릴 때마다 스피커에서 효과음이 나지 않게 하려는
# 것이다. 소리 모듈의 계산과 통신 꾸러미는 tests/test_snd.c가 소리 서버 없이 본다
test test-fail test-stage: export SSP_SOUND := 0

# 빌드된 목적 파일에서 부르는 시스템 콜을 세어 보여 준다(tools/syscalls.c).
syscalls: all
	@$(B)/syscalls $(B)

# 이 파일 맨 위의 명령 목록을 그대로 보여 준다.
help:
	@sed -n '3,/^$$/p' Makefile | sed 's/^# \{0,1\}//'

# 발표용 빌드를 한 번에 만든다.
release:
	@$(MAKE) --no-print-directory MODE=release all

# ---- 컴파일 ----------------------------------------------------------------
# 스테이지와 화면 코드는 쓰지 않는 인자가 흔하다(t, dt 등). 그 경고는 끈다.
$(B)/stages/%.o $(B)/screens/%.o: CFLAGS += -Wno-unused-parameter

# 뇌 시뮬레이터는 속도가 중요하다. 검사 옵션 없이 최적화해서 컴파일한다.
$(B)/brain/lif.o: CFLAGS := -std=gnu11 -Wall -Wextra -g -O2 -D_GNU_SOURCE -Iinclude -I. -MMD -MP

$(B)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c -o $@ $<

# 스테이지마다 실행 파일 하나. 목적 파일을 그대로 링크한다(보관 파일로 묶지 않는다).
define STAGE_RULE
$(B)/stage_$(1): $$(HOST_OBJ) $$(KIT_OBJ) $$(SCREEN_OBJ) $$(patsubst %.c,$(B)/%.o,$$(wildcard stages/$(1)/*.c)) | $(B)/stagecheck
	@mkdir -p $$(@D)
	@$(B)/stagecheck $(1) $$(patsubst %.c,$(B)/%.o,$$(wildcard stages/$(1)/*.c))
	$$(CC) $$(LDFLAGS) -o $$@ $$^ $$(LDLIBS)
endef
$(foreach s,$(STAGES),$(eval $(call STAGE_RULE,$(s))))

# 규칙 카드의 미리보기 자료를 만드는 도구(tools/preview_cap.c). 스테이지를 이 프로세스 안에서 돌려야 해서 스테이지마다
# 하나다. 스테이지 실행 파일의 main(core/stage_main.c)은 빼고 붙인다
PREVIEW_BIN := $(addprefix $(B)/preview_cap_,$(STAGES))
define PREVIEW_RULE
$(B)/preview_cap_$(1): $(B)/tools/preview_cap.o $$(filter-out $(B)/core/stage_main.o,$$(HOST_OBJ)) $$(KIT_OBJ) $$(SCREEN_OBJ) $$(patsubst %.c,$(B)/%.o,$$(wildcard stages/$(1)/*.c))
	@mkdir -p $$(@D)
	$$(CC) $$(LDFLAGS) -o $$@ $$^ $$(LDLIBS)
endef
$(foreach s,$(STAGES),$(eval $(call PREVIEW_RULE,$(s))))

previews: $(PREVIEW_BIN)
	@mkdir -p ui/assets/preview
	@for s in $(STAGES); do $(B)/preview_cap_$$s $$s ui/assets/preview/$$s.pvw || exit 1; done

$(B)/screen_preview: $(B)/tools/screen_preview.o $(B)/core/default_screens.o $(KIT_OBJ) $(SCREEN_OBJ)
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(B)/termbench: $(B)/tools/termbench.o $(KIT_OBJ)
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(B)/server: $(B)/core/server.o $(B)/core/brain_sup.o $(B)/core/selfdir.o $(B)/core/msg.o $(B)/core/frame.o $(KIT_OBJ)
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

# 뇌 프로세스. 서버가 띄운다. 모델(가짜 뇌, 진짜 뇌)과 공유 메모리 부분만 링크한다.
# 실행 파일 이름이 brain이 아닌 것은 build/dev/brain 이 목적 파일 폴더이기 때문이다.
$(B)/brain_proc: $(addprefix $(B)/brain/,brain_proc.o brain_model.o brain_real.o lif.o brain_shm.o)
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(B)/client: $(B)/core/client.o $(B)/core/msg.o $(B)/core/frame.o $(B)/core/scenes.o \
             $(B)/core/default_screens.o $(KIT_OBJ) $(SCREEN_OBJ)
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

# 효과음과 배경 음악을 들어 보는 도구(tools/sound_test.c). 소리 부분(ui/snd*.c, ui/bgm.c)만 링크한다
$(B)/sound_test: $(B)/tools/sound_test.o $(B)/ui/snd.o $(B)/ui/snd_mix.o $(B)/ui/snd_pa.o $(B)/ui/bgm.o
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(B)/brainprobe: $(B)/tools/brainprobe.o $(B)/brain/lif.o
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

# 뉴런 집단 목록과 위치를 원본 표에서 만드는 도구(tools/brain_groups.c). 다른 코드 없이 혼자 링크한다
$(B)/brain_groups: $(B)/tools/brain_groups.o
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(addprefix $(B)/,$(SOLO_TOOLS)): $(B)/%: $(B)/tools/%.o
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(B)/braintable: $(B)/tools/braintable.o $(KIT_OBJ)
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(B)/bossbot: $(B)/tools/bossbot.o $(KIT_OBJ)
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(B)/tests/%: $(B)/tests/%.o $(KIT_OBJ)
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

# 시나리오 검사(tests/scn_*.c, 도우미 tests/scn.c), 단위 검사를 차례로 돌리는 것(tests/run_units.c),
# 단위 검사가 바깥 프로그램(usbipd, powershell 등) 대신 띄우는 가짜(tests/fake_*.c). 게임 코드는 링크하지 않는다
SCN_BIN  := $(patsubst tests/%.c,$(B)/tests/%,$(wildcard tests/scn_*.c))
FAKE_BIN := $(patsubst tests/%.c,$(B)/tests/%,$(wildcard tests/fake_*.c))

$(B)/tests/scn_%: $(B)/tests/scn_%.o $(B)/tests/scn.o
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(B)/tests/fake_%: $(B)/tests/fake_%.o
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(B)/tests/run_units: $(B)/tests/run_units.o
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

# 가짜를 띄우는 단위 검사는 가짜의 자리(빌드 방식마다 다르다)를 컴파일할 때 받고, 가짜가 먼저 빌드되어 있어야 한다
FAKE_USERS := test_wslbt test_btctl test_pods_setup test_room test_snd
$(patsubst %,$(B)/tests/%.o,$(FAKE_USERS)): CFLAGS += -DFAKE_DIR='"$(B)/tests"'
$(patsubst %,$(B)/tests/%,$(FAKE_USERS)): | $(FAKE_BIN)

-include $(patsubst %.c,$(B)/%.d,$(wildcard tests/scn*.c tests/fake_*.c tests/run_units.c))

# ---- 실행 ------------------------------------------------------------------
test: $(TEST_BIN) $(STAGE_BIN) $(B)/server $(B)/client $(B)/brain_proc $(B)/tests/run_units $(SCN_BIN)
	@$(B)/tests/run_units $(TEST_BIN)
	@SSP_BUILD=$(B) $(B)/tests/scn_e2e
	@SSP_BUILD=$(B) $(B)/tests/scn_brain
	@SSP_BUILD=$(B) $(B)/tests/scn_fallback
	@SSP_BUILD=$(B) $(B)/tests/scn_boss
	@SSP_BUILD=$(B) $(B)/tests/scn_phase2
	@SSP_BUILD=$(B) $(B)/tests/scn_rejoin
	@SSP_BUILD=$(B) $(B)/tests/scn_verdict
	@SSP_BUILD=$(B) $(B)/tests/scn_rules
	@SSP_BUILD=$(B) $(B)/tests/scn_pause

need-stage:
	@if [ -z "$(STAGE)" ]; then echo "STAGE=이름 을 주세요. 있는 스테이지: $(STAGES)"; exit 2; fi
	@if [ ! -d "stages/$(STAGE)" ]; then echo "stages/$(STAGE) 폴더가 없습니다. 있는 스테이지: $(STAGES)"; exit 2; fi

need-screen:
	@if [ -z "$(SCREEN)" ]; then echo "SCREEN=lobby|result|ranking|spectate 를 주세요"; exit 2; fi

run: need-stage
	@$(MAKE) --no-print-directory $(B)/stage_$(STAGE)
	@mkdir -p build/logs
	@$(B)/stage_$(STAGE) --local --seed=$(or $(SEED),1) --players=$(or $(PLAYERS),3) --brain=$(or $(BRAIN),fast) \
	    2> build/logs/stage_$(STAGE).log; st=$$?; $(RESTORE); \
	 n=$$(grep -c '^경고' build/logs/stage_$(STAGE).log); \
	 echo "끝 (종료 코드 $$st, 경고 $$n개). 로그: build/logs/stage_$(STAGE).log"; \
	 tail -n 10 build/logs/stage_$(STAGE).log; exit $$st

bot: need-stage
	@$(MAKE) --no-print-directory $(B)/stage_$(STAGE) $(B)/botcheck
	@$(B)/botcheck $(STAGE)

screen: need-screen
	@$(MAKE) --no-print-directory $(B)/screen_preview
	@$(B)/screen_preview --screen=$(SCREEN) --case=$(or $(CASE),1); st=$$?; $(RESTORE); exit $$st

.PHONY: sound-test
sound-test:
	@$(MAKE) --no-print-directory $(B)/sound_test
	@$(B)/sound_test

termbench:
	@$(MAKE) --no-print-directory $(B)/termbench
	@$(B)/termbench; st=$$?; $(RESTORE); exit $$st

# 서버는 스테이지 실행 파일을 직접 띄우므로 먼저 전부 빌드한다.
server: all brain-check
	@$(B)/server --port=$(or $(PORT),4620) $(if $(ORDER),--order=$(ORDER)) --brain=$(or $(BRAIN),real)

client: all
	@$(B)/client --host=$(or $(HOST),127.0.0.1) --port=$(or $(PORT),4620) --name=$(or $(NAME),PLAYER); \
	 st=$$?; $(RESTORE); exit $$st

# 게임 창 열기(tools/play.c). WSL의 Windows Terminal에서는 글자 크기를 맞춘 프로필(tools/wt_profile.json)을 넣고 그
# 프로필로 전체 화면 창을 새로 열어 그 안에서 게임을 띄운다. 그 밖의 터미널에서는 지금 창에서 띄운다. 발표용 빌드를 쓴다
.PHONY: play
play: release
	@build/release/play

# 봇은 서버가 꺼져도 얼마 동안 다시 붙으려 한다. 남은 봇이 다음에 띄운 서버의 자리를 차지하면 사람이 관전으로 밀리므로,
# 시작할 때 지난번의 봇을 치우고 끝날 때 봇도 같이 끈다.
# 봇은 따로 정하지 않으면 120초 뒤 스스로 끝난다(검사가 멈추지 않게 하려는 값). 한 판은 그보다 길어서 --bot-sec를 넉넉히 준다.
demo-local: all brain-check
	@mkdir -p build/logs
	@pkill -f "^build/[a-z]*/client --bot --bot-sec=3600 --wait=3 --port=$(or $(PORT),4620) " 2>/dev/null; \
	 $(B)/server --port=$(or $(PORT),4620) $(if $(ORDER),--order=$(ORDER)) --brain=$(or $(BRAIN),real) \
	    > build/logs/server.log 2>&1 & sv=$$!; sleep 0.5; \
	 $(B)/client --bot --bot-sec=3600 --wait=3 --port=$(or $(PORT),4620) --name=BOT1 > build/logs/bot1.log 2>&1 & b1=$$!; \
	 sleep 0.2; $(B)/client --bot --bot-sec=3600 --wait=3 --port=$(or $(PORT),4620) --name=BOT2 > build/logs/bot2.log 2>&1 & b2=$$!; \
	 sleep 0.2; $(B)/client --no-title --port=$(or $(PORT),4620) --name=$(or $(NAME),YOU); st=$$?; $(RESTORE); \
	 kill $$sv $$b1 $$b2 2>/dev/null; exit $$st

# 서버와 클라이언트가 고장 상황을 버티는지 본다. 포트 4720~4730을 쓴다(tests/failrun.c).
test-fail: all $(B)/tests/failrun $(B)/tests/fail_peer
	@SSP_BUILD=$(B) $(B)/tests/failrun

# 고장 상황 검사의 실행기(tests/failrun.c)와 검사용 접속자이자 가짜 스테이지(tests/fail_peer.c). 둘 다 파일 하나로 되고
# 다른 코드를 링크하지 않는다. 검사 도구는 켜지 않는다(검사하는 것은 이것들이 띄우는 서버와 클라이언트다)
$(B)/tests/failrun $(B)/tests/fail_peer: $(B)/tests/%: tests/%.c include/protocol.h include/stage.h
	@mkdir -p $(@D)
	$(CC) -std=gnu11 -Wall -Wextra -g -O1 -D_GNU_SOURCE -Iinclude -I. -o $@ $<

# 진짜 뇌에 필요한 자료를 받아 data/ 에 준비한다(tools/brain_data.c). 배선(data/brain.bin)은 미리 바꿔 둔 파일을
# 저장소의 Release에서 받아 sha256을 맞춰 보고, 뉴런 집단과 위치는 C 도구(tools/brain_groups.c)가 원본 표(data/raw)에서 만든다
brain-data: $(B)/brain_data $(B)/brain_groups
	@$(B)/brain_data

# 뉴런 집단 목록(data/brain_groups.txt)과 위치(data/brain_map.bin)만 다시 만든다. 받아 둔 원본 표(data/raw)에서 만들므로
# 새로 받는 것은 없다. 코드를 받은 뒤 게임이 쓰는 뉴런 집단(brain/brain_groups.h)이 늘었으면 이것을 돌린다
brain-groups: $(B)/brain_groups
	@$(B)/brain_groups data/raw data

# make server와 make demo-local은 진짜 뇌가 기본이다. 자료(data/brain.bin)가 아직 없으면 먼저 받는다(한 번만, 약 126MB).
# BRAIN=fast로 띄우면 받지 않는다. 받지 못해도 멈추지 않는다: 서버가 스스로 규칙 뇌로 바꿔 띄운다
.PHONY: brain-have
brain-have:
	@if [ "$(or $(BRAIN),real)" = real ] && [ ! -f data/brain.bin ]; then \
	    echo "진짜 초파리 뇌의 자료를 받습니다 (한 번만, 약 126MB). 받지 않고 규칙 뇌로 하려면 BRAIN=fast 를 붙입니다"; \
	    $(MAKE) --no-print-directory brain-data || echo "자료를 받지 못했습니다. 규칙 뇌로 시작합니다"; fi

# 진짜 뇌로 띄우기 전에: 자료가 없으면 받고(brain-have), 집단 목록이 옛것이면 알아서 다시 만든다
brain-check: $(B)/brain_groups brain-have
	@if [ "$(or $(BRAIN),real)" = real ] && [ -f data/brain.bin ]; then $(B)/brain_groups data/raw data --if-stale; fi

# 그 스테이지가 서버에서도 도는지 본다. 포트 4670을 쓴다.
test-stage: need-stage all $(B)/tests/scn_stage
	@SSP_BUILD=$(B) $(B)/tests/scn_stage $(STAGE) $(or $(PORT),4670) $(or $(BRAIN),fast)

# 자극의 세기별로 뇌의 반응을 표로 본다. BRAIN=real이면 진짜 뇌의 표도 찍는다
brain-table:
	@$(MAKE) --no-print-directory $(B)/braintable
	@$(B)/braintable $(if $(filter real,$(BRAIN)),--brain=real)

# 보스전 계산부를 화면 없이 여러 판 돌려 전략별 승률을 본다. BRAIN=real이면 진짜 뇌로도 돌린다
bossbot:
	@$(MAKE) --no-print-directory $(B)/bossbot
	@$(B)/bossbot $(if $(filter real,$(BRAIN)),--brain=real)

# 병렬 자가 대전 훈련: CPU 수만큼 프로세스를 띄워 보스전의 게임 규칙 수치를 봇과의 대전으로 맞춘다. 결과는 boss/trained.ini.
# 옵션은 TRAIN="--gens=20 --target-sec=45" 처럼 준다. 되돌리려면 boss/trained.ini를 지운다
boss-train:
	@$(MAKE) --no-print-directory MODE=release build/release/bossbot
	@build/release/bossbot --train $(if $(filter real,$(BRAIN)),--brain=real) $(TRAIN)

brainprobe:
	@$(MAKE) --no-print-directory $(B)/brainprobe
	@$(B)/brainprobe data

# 섞은 배선(data/shuffled)이 없으면 만들고, 두 배선의 반응을 나란히 찍는다.
.PHONY: brain-compare
brain-compare:
	@$(MAKE) --no-print-directory $(B)/brainprobe $(B)/brain_compare
	@$(B)/brain_compare data data/shuffled

log: need-stage
	@tail -n 50 -f build/logs/stage_$(STAGE).log

clean:
	rm -rf build

-include $(patsubst %.c,$(B)/%.d,$(ALL_SRC))
