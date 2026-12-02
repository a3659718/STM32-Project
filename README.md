# ThermoZ (TZ-2) 韌體骨架

雙通道 AD5933 阻抗量測 + TEC 恆溫控制的 STM32F411RE 資料擷取板韌體。
PC 經 USB CDC 下指令、收掃頻資料；MCU 負責時序、安全與控溫，**校正運算放在 PC 端**。

📘 互動式設計文件（方塊圖、AD5933 掃頻模擬、PID 模擬、主管追問 Q&A）：[`docs/index.html`](docs/index.html)
（開啟 GitHub Pages：Settings → Pages → Branch `main` / `/docs`）

> 狀態：骨架（v0.1.0）。純邏輯模組已有單元測試；HAL/RTOS 相依檔已用 stub 做語法與型別檢查。
> **尚未在實機或 arm-none-eabi-gcc 上建置過**，Bootloader 與 PC 端程式不在此專案內。

---

## 目錄

```
thermoz/
├─ firmware/
│  ├─ config/     app_config.h          所有常數：頻率、限值、任務優先權、堆疊大小
│  ├─ common/     err.h                 err_t 與 ERR_CHECK
│  ├─ protocol/   proto_defs.h          封包型別、指令 ID、payload 結構（#pragma pack 1）
│  │              crc.c  frame.c        CRC16-CCITT / CRC32、封包編碼與重同步解析器
│  ├─ drivers/    ad5933*.c             AD5933（I²C 0x0D）暫存器、掃頻、溫度、單點逾時
│  │              i2c_bus.c             中斷式 I²C + 匯流排復原（9 clock + STOP + SWRST）
│  │              spi_bus.c             SPI2 共用匯流排（mutex）+ 片選裝置
│  │              ads1220.c dac8551.c   TEC 量溫 ADC / 電流設定 DAC
│  ├─ control/    pid.c tec_logic.c     PID（抗飽和）、斜率限制、穩定判斷、失控偵測、NTC
│  ├─ bsp/        board.c/h             腳位、CubeMX handle、安全輸出
│  ├─ services/   timebase  fault  supervisor  log  usb_link  stream  config_store  monitor
│  └─ app/        app_main  app_state  tec_task  z_task  cmd_dispatch  rtos_hooks
└─ tests/
   ├─ unit/       test_main.c tlite.h build.ps1 Makefile   純邏輯單元測試（95 項）
   └─ syntax/     check.ps1 stub_*.h                       全部 26 個 .c 的主機端語法檢查
```

`*_calc.c`、`pid.c`、`tec_logic.c`、`crc.c`、`frame.c` 不依賴 HAL/RTOS，可在 PC 上測。

## 任務架構

| 任務 | 優先權 | 週期 / 觸發 | 職責 |
|---|---|---|---|
| tec | 6 | 100 ms (vTaskDelayUntil) | 讀 ADS1220 → PID → DAC8551；斜率限制、失控偵測 |
| z1 / z2 | 5 | 指令佇列 | 各自擁有一顆 AD5933（不共用鎖），掃頻、輪詢狀態、逐點送出 |
| usb_rx | 4 | stream buffer | 封包解析 → 指令佇列 |
| cmd | 4 | 指令佇列 | 驗證長度與狀態後分派，回 ACK/NAK |
| stream_tx | 3 | 點佇列 | 每 32 點打包一個 frame 送出 |
| monitor | 2 | 100 ms | ADC 電壓/電流/散熱片、遙測 1 Hz、警告/故障判斷 |
| supervisor | 1 | 200 ms | 每任務 heartbeat（event group）全到齊才餵 IWDG；堆疊水位 |
| log | 1 | 佇列 | UART2 除錯訊息 |

故障會鎖定（latched），要等 `CMD_CLEAR_FAULT` 才清除；任何故障都會先關 TEC_EN。

---

## 整合到 CubeMX 專案

### 1. 時脈與周邊（STM32F411RE）

| 周邊 | 設定 |
|---|---|
| RCC | HSE 8 MHz（Nucleo 用 ST-LINK MCO）→ SYSCLK 100 MHz、**USB 48 MHz** |
| TIM2 | Prescaler 99、Period 0xFFFFFFFF、開 update 中斷 → 1 MHz 32-bit 時間戳 |
| I2C1 | 400 kHz，PB8 SCL / PB9 SDA，開 event + error 中斷 |
| I2C2 | 400 kHz，PB10 SCL / **PB3 SDA (AF9)**，開 event + error 中斷 |
| SPI2 | Mode 1（CPOL 0 / CPHA 1），約 1 MHz，CS 用軟體 GPIO |
| ADC1 | 6 rank 掃描、DMA circular：PA0 VIN、PA1 3V3、PA4 5VA、PC0 ITEC、PC1 VTEC、PC2 散熱片（順序需與 `board.h` 一致） |
| IWDG | 約 1 s |
| USART2 | 115200，除錯 log |
| USB_OTG_FS | Device，CDC class |
| GPIO 輸出 | PC8 TEC_EN（外部下拉）、PC10/PC11 AD5933 電源、PB12 ADS_CS、PC6 DAC_CS |
| GPIO 輸入 | PC7 ADS_DRDY、PC9 TEC_FAULT（低有效） |
| NVIC | **取消勾選 HardFault 的 “Generate IRQ handler”**（用 `fault.c` 的版本） |
| SYS | Timebase Source 選 TIM2 以外的計時器（如 TIM11），因為 FreeRTOS 用 SysTick |

### 2. FreeRTOS（CMSIS_V2）設定

本專案直接使用 FreeRTOS 原生 API 和**靜態配置**：

```c
#define configSUPPORT_STATIC_ALLOCATION        1
#define configMAX_PRIORITIES                   8     /* 至少 8 */
#define configCHECK_FOR_STACK_OVERFLOW         2
#define configUSE_MALLOC_FAILED_HOOK           1
#define configUSE_MUTEXES                      1
#define configGENERATE_RUN_TIME_STATS          1     /* monitor 用 ulTaskGetIdleRunTimeCounter 算 CPU 負載 */
#define INCLUDE_uxTaskGetStackHighWaterMark    1
#define INCLUDE_xTaskGetSchedulerState         1
#define INCLUDE_vTaskDelayUntil                1
/* run-time stats 計時器由 rtos_hooks.c 提供（TIM2 1 MHz）*/
#define portCONFIGURE_TIMER_FOR_RUN_TIME_STATS configureTimerForRunTimeStats
#define portGET_RUN_TIME_COUNTER_VALUE         getRunTimeCounterValue
```

事件群組與 stream buffer 需加入 `event_groups.c`、`stream_buffer.c`（CubeMX 預設會帶）。
CubeMX 產生的 `defaultTask` 可以刪掉，或保留但讓它 `vTaskDelete(NULL)`。

### 3. 掛勾（全部放在 USER CODE 區塊內，重新產生不會被覆蓋）

| 檔案 | 位置 | 加入 |
|---|---|---|
| `freertos.c` | `MX_FREERTOS_Init()` → `USER CODE BEGIN RTOS_THREADS` | `app_init();` |
| `main.c` | `HAL_TIM_PeriodElapsedCallback()` | `timebase_tim_irq(htim);` |
| `usbd_cdc_if.c` | `CDC_Receive_FS()` | `usb_link_on_rx_isr(Buf, *Len);`（之後保留原本的 `USBD_CDC_ReceivePacket`）|
| `usbd_cdc_if.c` | `CDC_TransmitCplt_FS()` | `usb_link_on_tx_done_isr();` |

`app_init()` 會依序：讀 reset 原因與故障紀錄（`fault_boot_init`）→ `board_safe_outputs` → `timebase_start` →
`config_load` → 建立所有佇列/信號量/匯流排物件 → 建立 9 個任務。晶片自我測試在各任務開頭執行（需要中斷與 `vTaskDelay`）。I²C 的完成/錯誤 callback 由 `i2c_bus.c` 覆寫 HAL 的 `__weak` 版本。

### 4. 連結檔與 Flash 配置

```
0x0800_0000  Sector 0–1  32 KB   Bootloader（未包含在本專案）
0x0800_8000  Sector 2    16 KB   設定 A ┐ 雙區輪替 + CRC32，寫入時另一區仍有效
0x0800_C000  Sector 3    16 KB   設定 B ┘
0x0801_0000  Sector 4–7  448 KB  應用程式
```

沒有 Bootloader 時，應用程式可先放在 0x08000000 開發，但**不要**讓程式碼蓋到 Sector 2–3。
有 Bootloader 時，`FLASH ORIGIN = 0x08010000`，並在 `SystemInit` 設 `VECT_TAB_OFFSET 0x10000`。

故障紀錄需要一個重置後不清除的 RAM 區段，在 `.ld` 的 `.bss` 之前加：

```ld
.noinit (NOLOAD) :
{
  . = ALIGN(4);
  *(.noinit)
  *(.noinit*)
  . = ALIGN(4);
} >RAM
```

Flash 抹除期間 CPU 會停住（16 KB 約 250 ms 以上），所以 `config_save()` 只在 TEC 關閉且沒有掃頻時才允許。

### 5. 加入編譯路徑

把 `firmware/` 底下各資料夾加入 include path，所有 `.c` 加入編譯。建議旗標：

```
-std=c11 -Wall -Wextra -Werror -Wdouble-promotion -fno-common -ffunction-sections -fdata-sections
-DFW_GIT_HASH=0x$(git rev-parse --short=8 HEAD)
```

---

## 測試

純邏輯單元測試（gcc 或 Visual Studio cl 擇一）：

```powershell
powershell -ExecutionPolicy Bypass -File tests\unit\build.ps1
```

所有 `.c`（含 HAL/RTOS 相依檔）對 stub 標頭做語法與型別檢查：

```powershell
powershell -ExecutionPolicy Bypass -File tests\syntax\check.ps1
```

stub 只驗證「呼叫方式與型別正確」，不驗證時序與硬體行為。

## 實機驗證清單（上板後第一輪）

1. USB 列舉、`GET_INFO` 回版本與 reset 原因；拔插 USB 不當機
2. 拔掉 PC 端程式 3 s → `HOST_HB_TIMEOUT` 依設定關 TEC
3. AD5933：讀溫度、用 200 Ω / 1 kΩ / 10 kΩ 電阻跑掃頻，比對 PC 校正後數值
4. 掃頻中拔 SDA 線 → I²C 復原 → 失敗 3 次後斷電重啟晶片，事件有回報
5. TEC：開路/短路 NTC、TEC_FAULT 腳、失控（反接 TEC）都會鎖定故障並關 TEC_EN
6. 註解掉某任務的 heartbeat → 約 1 s 後 IWDG 重置，`GET_INFO` 看得到 missing_hb
7. 刻意 HardFault（寫 0x0）→ 重開後讀到 PC/LR/CFSR 與任務名稱
8. `CONFIG_SAVE` 後斷電再上電，設定仍在；寫入中途斷電，舊設定仍可讀

## 尚未實作（TODO）

- Bootloader（`CMD_ENTER_BOOT` 只寫入 magic 後重置）
- `CMD_Z_RESEND`：`z_task` 已保留最近一次完整掃頻，尚未提供重送指令
- PC 端程式（Python）：封包收發、GF 校正、Bode/Nyquist 圖
- 低頻模式（MCO1 = 2 MHz 外部時脈）只有常數，尚未接上切換流程
