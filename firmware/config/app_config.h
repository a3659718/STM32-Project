/**
 * @file    app_config.h
 * @brief   ThermoZ TZ-2 全域設定：版本、任務優先權、stack、時序與安全門檻。
 *
 * 所有「魔術數字」集中在這裡。改門檻請同步更新設計文件第 11 章的監控表。
 */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* ---------- 版本 ---------- */
#define FW_VERSION_MAJOR        0
#define FW_VERSION_MINOR        1
#define FW_VERSION_PATCH        0
#ifndef FW_GIT_HASH
#define FW_GIT_HASH             0x00000000u   /* build 時以 -DFW_GIT_HASH=0x... 帶入 */
#endif
#define HW_REVISION             1

/* ---------- 量測通道 ---------- */
#define Z_CHANNELS              2
#define Z_MAX_POINTS            512           /* AD5933 遞增次數暫存器 9-bit → 最多 512 點 */
#define Z_I2C_ADDR              0x0D          /* AD5933 位址固定，不可改 */
#define Z_MCLK_INTERNAL_HZ      16776000u
#define Z_MCLK_EXTERNAL_HZ      16000000u     /* 板上共用振盪器；低頻模式改 MCO1 = 2 MHz */
#define Z_MAX_FREQ_HZ           100000u
#define Z_POLL_INTERVAL_MS      1             /* 狀態暫存器輪詢間隔 */
#define Z_POINT_TIMEOUT_MARGIN_MS 100         /* 單點逾時 = 穩定時間 + DFT 時間 + 此餘裕 */
#define Z_IDLE_CHECK_MS         5000          /* 閒置時每 5 s 做一次晶片健康檢查 */
#define Z_INIT_SETTLE_MS        10            /* Init 後等待樣品穩定再 Start */
#define Z_LOW_SIGNAL_MAG        60            /* √(R²+I²) 小於此值標記為訊號過小 */
#define Z_SAT_LIMIT             32000         /* |R| 或 |I| 超過此值標記為飽和 */
#define Z_I2C_RETRY             3             /* I²C 失敗後復原重試次數，仍失敗則斷電重啟 */

/* ---------- I²C / SPI ---------- */
#define I2C_XFER_TIMEOUT_MS     20
#define SPI_XFER_TIMEOUT_MS     10
#define SPI_MUTEX_TIMEOUT_MS    20

/* ---------- TEC 溫控 ---------- */
#define TEC_PERIOD_MS           100           /* 10 Hz */
#define TEC_T_MIN_C             10.0f
#define TEC_T_MAX_C             50.0f
#define TEC_SETPOINT_MIN_C      15.0f
#define TEC_SETPOINT_MAX_C      45.0f
#define TEC_RAMP_C_PER_S        1.0f
#define TEC_STABLE_BAND_C       0.05f
#define TEC_STABLE_TIME_MS      30000u
#define TEC_DEFAULT_KP          0.27f
#define TEC_DEFAULT_KI          0.011f
#define TEC_DEFAULT_KD          0.0f
#define TEC_RUNAWAY_U           0.5f          /* |u| 超過此值才開始累計 */
#define TEC_RUNAWAY_WINDOW_MS   20000u
#define TEC_RUNAWAY_MIN_DELTA_C 0.05f         /* 視窗內至少要往正確方向移動這麼多 */
#define TEC_RUNAWAY_MIN_ERR_C   0.5f          /* 誤差夠大時才判斷，避免穩態誤判 */
#define NTC_RATIO_OPEN          0.98f         /* 比例式讀值高於此 → NTC 開路 */
#define NTC_RATIO_SHORT         0.02f         /* 低於此 → NTC 短路 */
#define NTC_R_REF_OHM           10000.0f

/* ---------- 監控門檻 ---------- */
#define MON_PERIOD_MS           100
#define MON_TELEM_PERIOD_MS     1000
#define MON_VIN_WARN_V          11.0f
#define MON_VIN_FAULT_V         10.0f
#define MON_RAIL_WARN_PCT       5.0f
#define MON_RAIL_FAULT_PCT      10.0f
#define MON_ITEC_WARN_A         1.2f
#define MON_ITEC_FAULT_A        1.5f
#define MON_HEATSINK_WARN_C     60.0f
#define MON_HEATSINK_FAULT_C    70.0f
#define HOST_HB_TIMEOUT_MS      3000u

/* ---------- 看門狗 ---------- */
#define IWDG_TIMEOUT_MS         1000
#define SUPERVISOR_PERIOD_MS    200

/* ---------- 協定 ---------- */
#define FRAME_MAX_PAYLOAD       1024
#define CMD_MAX_PAYLOAD         160           /* CALIB_WRITE：4 B 標頭 + 最多 128 B 資料 */
#define CMD_QUEUE_DEPTH         8
#define POINT_QUEUE_DEPTH       64
#define POINTS_PER_FRAME        32            /* 32 × 24 B = 768 B payload */
#define USB_RX_STREAM_BYTES     1024
#define USB_TX_TIMEOUT_MS       50

/* ---------- 日誌 ---------- */
#define LOG_QUEUE_DEPTH         24
#define LOG_LINE_MAX            96

/* ---------- 任務優先權（數字越大越高；configMAX_PRIORITIES 需 ≥ 8）---------- */
#define PRIO_TEC                6
#define PRIO_Z                  5
#define PRIO_USB_RX             4
#define PRIO_CMD                4
#define PRIO_STREAM_TX          3
#define PRIO_MONITOR            2
#define PRIO_SUPERVISOR         1
#define PRIO_LOG                1

/* ---------- 任務 stack（單位：word = 4 bytes）---------- */
#define STACK_TEC               384
#define STACK_Z                 384
#define STACK_USB_RX            256
#define STACK_CMD               512
#define STACK_STREAM_TX         384
#define STACK_MONITOR           384
#define STACK_SUPERVISOR        128
#define STACK_LOG               256

#endif /* APP_CONFIG_H */
