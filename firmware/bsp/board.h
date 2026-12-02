/**
 * @file    board.h
 * @brief   NUCLEO-F411RE + ThermoZ 擴充板腳位與周邊 handle。
 *
 * 周邊初始化（時脈、GPIO、I2C、SPI、ADC、IWDG、TIM2、USB）由 CubeMX 產生於 main.c；
 * 這裡只集中「哪支腳做什麼」，換板子只改這個檔。
 */
#ifndef BOARD_H
#define BOARD_H

#include "main.h"          /* CubeMX 產生，內含 stm32f4xx_hal.h */
#include <stdbool.h>

/* ---------- CubeMX 產生的 handle ---------- */
extern I2C_HandleTypeDef  hi2c1;     /* AD5933 #1：PB8 SCL / PB9 SDA */
extern I2C_HandleTypeDef  hi2c2;     /* AD5933 #2：PB10 SCL / PB3 SDA */
extern SPI_HandleTypeDef  hspi2;     /* ADS1220 + DAC8551，Mode 1，1 MHz */
extern ADC_HandleTypeDef  hadc1;     /* 監控，掃描 6 通道 + DMA circular */
extern IWDG_HandleTypeDef hiwdg;     /* 1 s */
extern TIM_HandleTypeDef  htim2;     /* 32-bit，1 MHz 時間戳 */
extern UART_HandleTypeDef huart2;    /* Nucleo ST-LINK 虛擬 COM，除錯 log */

/* ---------- I²C 腳位（匯流排復原時要切成 GPIO 用）---------- */
#define I2C1_SCL_PORT   GPIOB
#define I2C1_SCL_PIN    GPIO_PIN_8
#define I2C1_SDA_PORT   GPIOB
#define I2C1_SDA_PIN    GPIO_PIN_9
#define I2C1_SCL_AF     GPIO_AF4_I2C1
#define I2C1_SDA_AF     GPIO_AF4_I2C1

#define I2C2_SCL_PORT   GPIOB
#define I2C2_SCL_PIN    GPIO_PIN_10
#define I2C2_SDA_PORT   GPIOB
#define I2C2_SDA_PIN    GPIO_PIN_3
#define I2C2_SCL_AF     GPIO_AF4_I2C2
#define I2C2_SDA_AF     GPIO_AF9_I2C2    /* PB3 的 I2C2_SDA 在 AF9 */

/* ---------- AD5933 電源負載開關（晶片沒有 reset 腳，卡死時斷電重啟）---------- */
#define Z1_PWR_PORT     GPIOC
#define Z1_PWR_PIN      GPIO_PIN_10
#define Z2_PWR_PORT     GPIOC
#define Z2_PWR_PIN      GPIO_PIN_11

/* ---------- SPI2 片選與 ADS1220 DRDY ---------- */
#define ADS_CS_PORT     GPIOB
#define ADS_CS_PIN      GPIO_PIN_12
#define DAC_CS_PORT     GPIOC
#define DAC_CS_PIN      GPIO_PIN_6
#define ADS_DRDY_PORT   GPIOC
#define ADS_DRDY_PIN    GPIO_PIN_7

/* ---------- TEC ---------- */
#define TEC_EN_PORT     GPIOC            /* 外部下拉：MCU 重置期間 TEC 一定關閉 */
#define TEC_EN_PIN      GPIO_PIN_8
#define TEC_FAULT_PORT  GPIOC            /* ADN8834 FAULT，低電位有效 */
#define TEC_FAULT_PIN   GPIO_PIN_9

/* ---------- ADC1 掃描順序（rank 1..6，需與 CubeMX 設定一致）---------- */
enum {
    ADC_CH_VIN = 0,     /* PA0，分壓 1:5 */
    ADC_CH_3V3,         /* PA1，分壓 1:2 */
    ADC_CH_5VA,         /* PA4，分壓 1:2 */
    ADC_CH_ITEC,        /* PC0，ADN8834 ITEC 輸出 */
    ADC_CH_VTEC,        /* PC1，ADN8834 VTEC 輸出 */
    ADC_CH_HEATSINK,    /* PC2，散熱片 NTC 分壓 */
    ADC_CH_COUNT
};

static inline void board_pin_write(GPIO_TypeDef *port, uint16_t pin, bool high)
{
    HAL_GPIO_WritePin(port, pin, high ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static inline bool board_pin_read(GPIO_TypeDef *port, uint16_t pin)
{
    return HAL_GPIO_ReadPin(port, pin) == GPIO_PIN_SET;
}

/** 把所有輸出設成安全狀態：TEC 關、CS 拉高、AD5933 供電。scheduler 啟動前呼叫。 */
void board_safe_outputs(void);

/** AD5933 斷電重啟（ch = 0/1），阻塞約 50 ms，只能在任務中呼叫 */
void board_z_power_cycle(uint8_t ch);

#endif /* BOARD_H */
