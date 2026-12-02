/**
 * @file    proto_defs.h
 * @brief   PC ↔ MCU 協定定義：封包類型、指令 ID、NAK 錯誤碼、payload 結構。
 *
 * 封包格式（小端序）：
 *   | A5 5A | ver(1) | type(1) | seq(2) | len(2) | payload(len) | crc16(2) |
 *   CRC16-CCITT (poly 0x1021, init 0xFFFF) 計算範圍：ver ~ payload。
 *
 * 這個檔案是 PC 端 Python 套件的唯一依據，任何修改都要同步升 PROTO_VERSION。
 */
#ifndef PROTO_DEFS_H
#define PROTO_DEFS_H

#include <stdint.h>

#define PROTO_VERSION      1
#define PROTO_SYNC0        0xA5
#define PROTO_SYNC1        0x5A
#define PROTO_HDR_LEN      8      /* sync(2) + ver + type + seq(2) + len(2) */
#define PROTO_CRC_LEN      2

/* ---------- 封包類型 ---------- */
typedef enum {
    PT_CMD    = 0x01,   /* PC → MCU */
    PT_ACK    = 0x02,   /* MCU → PC，payload = cmd_id + 回傳資料 */
    PT_NAK    = 0x03,   /* MCU → PC，payload = cmd_id + nak_code */
    PT_ZPOINT = 0x10,   /* 阻抗量測點（一包多點） */
    PT_TELEM  = 0x11,   /* 1 Hz 遙測 */
    PT_EVENT  = 0x20,   /* 故障、狀態變化、掃頻完成 */
    PT_LOG    = 0x30,   /* 文字日誌 */
} pkt_type_t;

/* ---------- 指令 ID（CMD payload 第一個 byte）---------- */
typedef enum {
    CMD_GET_INFO     = 0x01,
    CMD_GET_STATUS   = 0x02,
    CMD_PING         = 0x03,   /* 主機心跳，每秒一次 */
    CMD_Z_CONFIG     = 0x10,
    CMD_Z_SWEEP      = 0x11,
    CMD_Z_STOP       = 0x12,
    CMD_Z_TEMP       = 0x13,
    CMD_TEC_SET      = 0x20,
    CMD_TEC_ENABLE   = 0x21,
    CMD_TEC_PID      = 0x22,
    CMD_CALIB_READ   = 0x40,
    CMD_CALIB_WRITE  = 0x41,
    CMD_CONFIG_SAVE  = 0x42,
    CMD_CLEAR_FAULT  = 0x50,
    CMD_ENTER_BOOT   = 0x7F,
} cmd_id_t;

/* ---------- NAK 錯誤碼 ---------- */
typedef enum {
    NAK_UNKNOWN_CMD  = 0x01,
    NAK_BAD_LEN      = 0x02,
    NAK_BAD_PARAM    = 0x03,
    NAK_BAD_STATE    = 0x04,   /* 例如溫控未穩定就要求掃頻 */
    NAK_BUSY         = 0x05,
    NAK_HW_ERROR     = 0x06,
    NAK_TIMEOUT      = 0x07,
    NAK_INTERNAL     = 0x08,
} nak_code_t;

/* ---------- 系統狀態 ---------- */
typedef enum {
    ST_BOOT = 0, ST_SELFTEST, ST_IDLE, ST_TEC_SETTLING, ST_READY, ST_SWEEPING, ST_FAULT,
} sys_state_t;

/* ---------- 故障碼（bit mask，可同時多個）---------- */
typedef enum {
    FAULT_NONE           = 0,
    FAULT_NTC_OPEN_SHORT = 1u << 0,
    FAULT_OVER_TEMP      = 1u << 1,
    FAULT_RUNAWAY        = 1u << 2,
    FAULT_TEC_HW         = 1u << 3,   /* ADN8834 FAULT 腳 */
    FAULT_TEC_OVERCUR    = 1u << 4,
    FAULT_VIN            = 1u << 5,
    FAULT_RAIL           = 1u << 6,
    FAULT_HEATSINK       = 1u << 7,
    FAULT_SPI            = 1u << 8,    /* TEC 的 ADC/DAC 通訊連續失敗 */
    FAULT_SELFTEST       = 1u << 9,    /* 開機時 TEC 子系統初始化失敗 */
} fault_bits_t;

/* ---------- 警告碼（bit mask，不會讓系統進 FAULT）---------- */
typedef enum {
    WARN_NONE          = 0,
    WARN_VIN           = 1u << 0,
    WARN_RAIL          = 1u << 1,
    WARN_ITEC          = 1u << 2,
    WARN_HEATSINK      = 1u << 3,
    WARN_TEMP_DEV      = 1u << 4,    /* 樣品溫度偏離設定 > 1 °C（READY 之後） */
    WARN_Z1_OFFLINE    = 1u << 5,    /* AD5933 #1 復原失敗，通道停用 */
    WARN_Z2_OFFLINE    = 1u << 6,
    WARN_Z_TEMP_DRIFT  = 1u << 7,    /* AD5933 晶片溫度偏離校正溫度 > 5 °C */
    WARN_STACK         = 1u << 8,    /* 某任務 stack 餘量 < 25% */
    WARN_HOST_LOST     = 1u << 9,
    WARN_MCU_TEMP      = 1u << 10,
} warn_bits_t;

/* ---------- 事件碼 ---------- */
typedef enum {
    EV_STATE_CHANGED  = 0x01,   /* data = 新狀態 */
    EV_FAULT          = 0x02,   /* data = fault bits */
    EV_SWEEP_DONE     = 0x10,   /* data = (ch << 16) | sweep_id */
    EV_SWEEP_ABORTED  = 0x11,   /* data = (ch << 16) | sweep_id，aux = err */
    EV_POINT_OVERFLOW = 0x12,
    EV_HOST_LOST      = 0x20,
    EV_I2C_RECOVERED  = 0x21,   /* data = ch */
    EV_WARN           = 0x30,   /* data = 新出現的 warn bits */
} event_code_t;

#pragma pack(push, 1)

/* AD5933 輸出振幅（對應控制暫存器 D10–D9）*/
typedef enum { Z_RANGE_2V = 0, Z_RANGE_200MV = 1, Z_RANGE_400MV = 2, Z_RANGE_1V = 3 } z_range_t;

/* CMD_Z_CONFIG payload */
typedef struct {
    uint8_t  ch_mask;          /* bit0 = 通道 1，bit1 = 通道 2 */
    uint8_t  range;            /* z_range_t */
    uint8_t  pga_x5;           /* 0 = ×1，1 = ×5 */
    uint8_t  log_sweep;        /* 0 = 線性（晶片原生），1 = 對數（逐點重設） */
    uint8_t  ext_clock;        /* 0 = 內部 16.776 MHz，1 = 外部 MCLK */
    uint8_t  rfb_index;        /* 前端回授電阻選擇（硬體類比開關），僅記錄 */
    uint16_t points;           /* 2 ~ 512 */
    uint16_t settle_cycles;    /* 0 ~ 2044 */
    float    f_start_hz;
    float    f_stop_hz;
    uint32_t ext_mclk_hz;      /* ext_clock = 1 時使用 */
} pl_z_config_t;

/* 單一量測點，24 bytes。R/I 為原始碼，校正在 PC 端套用。 */
typedef struct {
    uint64_t ts_us;            /* 讀到資料的時間 */
    float    freq_hz;
    int16_t  re;
    int16_t  im;
    uint16_t idx;              /* 本次掃頻第幾點 */
    uint16_t sweep_id;
    uint8_t  ch;               /* 0 / 1 */
    uint8_t  flags;            /* ZP_FLAG_* */
    int16_t  temp_c100;        /* 當下樣品溫度 × 100 */
} z_point_t;

#define ZP_FLAG_SAT     0x01
#define ZP_FLAG_LOW     0x02
#define ZP_FLAG_LAST    0x04

/* PT_ZPOINT payload：count + 點陣列 */
typedef struct {
    uint8_t   count;
    uint8_t   reserved;
    z_point_t pts[];           /* count 筆 */
} pl_zpoints_hdr_t;

/* CMD_GET_INFO 回應 */
typedef struct {
    uint8_t  fw_major, fw_minor, fw_patch, hw_rev;
    uint32_t git_hash;
    uint32_t serial;
    uint8_t  proto_ver;
    uint8_t  reset_cause;      /* fault.h reset_cause_t */
    uint16_t reset_count;
    uint32_t last_fault_pc;    /* 上次 HardFault 的 PC，0 = 無 */
    uint32_t last_missing_hb;  /* 上次看門狗重置時沒回報心跳的任務 bits */
} pl_info_t;

/* CMD_GET_STATUS 回應 / PT_TELEM payload */
typedef struct {
    uint64_t ts_us;
    uint8_t  state;            /* sys_state_t */
    uint8_t  tec_enabled;
    uint8_t  tec_stable;
    uint8_t  z_busy_mask;
    uint32_t faults;           /* fault_bits_t */
    uint32_t warns;
    float    t_sample_c;
    float    t_setpoint_c;
    float    tec_output;       /* -1 ~ +1 */
    float    t_heatsink_c;
    float    vin_v, v3v3, v5a, itec_a, vtec_v;
    float    z_chip_temp_c[2];
    uint16_t cpu_load_pct10;   /* CPU 使用率 × 10 */
    uint16_t min_stack_words;  /* 所有任務最小 stack 餘量 */
    uint32_t err_i2c[2];
    uint32_t err_spi;
    uint32_t point_overflow;
    uint32_t frame_crc_err;
} pl_status_t;

/* PT_EVENT payload */
typedef struct {
    uint64_t ts_us;
    uint8_t  code;             /* event_code_t */
    uint8_t  reserved[3];
    uint32_t data;
    int32_t  aux;
} pl_event_t;

/* CMD_TEC_PID payload */
typedef struct {
    float kp, ki, kd;
} pl_tec_pid_t;

/* CMD_CALIB_READ / WRITE：以 offset 分段存取校正 blob */
typedef struct {
    uint16_t offset;
    uint16_t len;              /* READ 時為要讀的長度；WRITE 時後面接資料 */
} pl_calib_hdr_t;

#pragma pack(pop)

#endif /* PROTO_DEFS_H */
