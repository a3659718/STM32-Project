# 在 PC 上跑純邏輯單元測試（gcc / clang）：  make -C tests/unit
FW   = ../../firmware
SRCS = test_main.c \
       $(FW)/protocol/crc.c $(FW)/protocol/frame.c \
       $(FW)/drivers/ad5933_calc.c $(FW)/drivers/dac8551_calc.c \
       $(FW)/control/pid.c $(FW)/control/tec_logic.c
INCS = -I$(FW)/common -I$(FW)/protocol -I$(FW)/drivers -I$(FW)/control
CFLAGS = -std=c11 -Wall -Wextra -Werror -O1 -g

test_runner: $(SRCS)
	$(CC) $(CFLAGS) $(INCS) $(SRCS) -lm -o $@
	./$@

clean:
	rm -f test_runner test_runner.exe
