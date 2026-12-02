/**
 * @file    ad5933_regs.h
 * @brief   AD5933 暫存器與指令定義（依 ADI datasheet Rev. F）。
 *
 * 注意 AD5933 的 I²C 讀取方式與一般「寫位址 + 重啟讀」不同：
 *  - 單 byte 寫：  [S][addr+W][reg][data][P]
 *  - 設定指標：    [S][addr+W][0xB0][reg][P]
 *  - 單 byte 讀：  先設指標，再 [S][addr+R][data][P]
 *  - 區塊讀：      先設指標，再 [S][addr+W][0xA1][n][Sr][addr+R][d0..dn-1][P]
 */
#ifndef AD5933_REGS_H
#define AD5933_REGS_H

/* ---------- 暫存器位址 ---------- */
#define AD5933_REG_CTRL_HI      0x80   /* D15–D8：功能、振幅、PGA */
#define AD5933_REG_CTRL_LO      0x81   /* D7–D0：reset、時脈來源 */
#define AD5933_REG_START_FREQ   0x82   /* 0x82–0x84，24-bit，MSB 在前 */
#define AD5933_REG_FREQ_INC     0x85   /* 0x85–0x87 */
#define AD5933_REG_NUM_INC      0x88   /* 0x88–0x89，9-bit */
#define AD5933_REG_SETTLE       0x8A   /* 0x8A–0x8B，9-bit + 倍率 D10–D9 */
#define AD5933_REG_STATUS       0x8F
#define AD5933_REG_TEMP         0x92   /* 0x92–0x93，14-bit 二補數，1/32 °C */
#define AD5933_REG_REAL         0x94   /* 0x94–0x95，16-bit 二補數 */
#define AD5933_REG_IMAG         0x96   /* 0x96–0x97 */

/* ---------- I²C 特殊指令碼 ---------- */
#define AD5933_CMD_BLOCK_WRITE  0xA0
#define AD5933_CMD_BLOCK_READ   0xA1
#define AD5933_CMD_ADDR_PTR     0xB0

/* ---------- 控制暫存器功能碼（D15–D12）---------- */
typedef enum {
    AD5933_FN_NOP          = 0x0,
    AD5933_FN_INIT         = 0x1,   /* 以起始頻率激發，開始等待 */
    AD5933_FN_START_SWEEP  = 0x2,
    AD5933_FN_INC_FREQ     = 0x3,
    AD5933_FN_REPEAT_FREQ  = 0x4,
    AD5933_FN_MEASURE_TEMP = 0x9,
    AD5933_FN_POWER_DOWN   = 0xA,
    AD5933_FN_STANDBY      = 0xB,
} ad5933_fn_t;

/* ---------- 控制暫存器低 byte ---------- */
#define AD5933_CTRL_LO_RESET    0x10
#define AD5933_CTRL_LO_EXT_CLK  0x08

/* ---------- 狀態暫存器 ---------- */
#define AD5933_ST_TEMP_VALID    0x01
#define AD5933_ST_DATA_VALID    0x02
#define AD5933_ST_SWEEP_DONE    0x04

#endif /* AD5933_REGS_H */
