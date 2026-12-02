#include "i2c_bus.h"
#include "app_config.h"
#include "timebase.h"

#define MAX_BUSES 2
static i2c_bus_t *s_buses[MAX_BUSES];

static i2c_bus_t *find_bus(I2C_HandleTypeDef *h)
{
    for (int i = 0; i < MAX_BUSES; i++) {
        if (s_buses[i] != NULL && s_buses[i]->hi2c == h) {
            return s_buses[i];
        }
    }
    return NULL;
}

err_t i2c_bus_init(i2c_bus_t *b)
{
    b->done = xSemaphoreCreateBinaryStatic(&b->done_buf);
    b->result = 0;
    for (int i = 0; i < MAX_BUSES; i++) {
        if (s_buses[i] == NULL || s_buses[i] == b) {
            s_buses[i] = b;
            return ERR_OK;
        }
    }
    return ERR_NOMEM;
}

/* ---------- ISR 回呼（HAL 的 weak 函式在此覆寫）---------- */
static void complete_from_isr(I2C_HandleTypeDef *h, int8_t result)
{
    i2c_bus_t *b = find_bus(h);
    if (b == NULL) {
        return;
    }
    b->result = result;
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(b->done, &woken);
    portYIELD_FROM_ISR(woken);
}

void HAL_I2C_MasterTxCpltCallback(I2C_HandleTypeDef *h) { complete_from_isr(h, 0); }
void HAL_I2C_MasterRxCpltCallback(I2C_HandleTypeDef *h) { complete_from_isr(h, 0); }
void HAL_I2C_MemTxCpltCallback(I2C_HandleTypeDef *h)    { complete_from_isr(h, 0); }
void HAL_I2C_MemRxCpltCallback(I2C_HandleTypeDef *h)    { complete_from_isr(h, 0); }
void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *h)
{
    complete_from_isr(h, (HAL_I2C_GetError(h) & HAL_I2C_ERROR_AF) ? (int8_t)ERR_HW : (int8_t)ERR_IO);
}

/* ---------- 共用：啟動後等待完成 ---------- */
static err_t finish(i2c_bus_t *b, HAL_StatusTypeDef st)
{
    if (st != HAL_OK) {
        /* HAL_BUSY 通常代表 BUSY 旗標卡住（SDA 被拉低） */
        b->stats.bus_err++;
        i2c_bus_recover(b);
        return ERR_IO;
    }
    if (xSemaphoreTake(b->done, pdMS_TO_TICKS(I2C_XFER_TIMEOUT_MS)) != pdTRUE) {
        b->stats.timeout++;
        i2c_bus_recover(b);
        return ERR_TIMEOUT;
    }
    if (b->result == (int8_t)ERR_HW) {
        b->stats.nack++;            /* 晶片沒回 ACK：斷電、焊接或位址問題 */
        return ERR_HW;
    }
    if (b->result != 0) {
        b->stats.bus_err++;
        i2c_bus_recover(b);
        return ERR_IO;
    }
    b->stats.xfer_ok++;
    return ERR_OK;
}

static void drain(i2c_bus_t *b)
{
    (void)xSemaphoreTake(b->done, 0);   /* 清掉逾時後才到的舊通知 */
    b->result = 0;
}

err_t i2c_bus_write(i2c_bus_t *b, uint8_t addr7, const uint8_t *data, uint16_t len)
{
    drain(b);
    return finish(b, HAL_I2C_Master_Transmit_IT(b->hi2c, (uint16_t)(addr7 << 1), (uint8_t *)data, len));
}

err_t i2c_bus_read(i2c_bus_t *b, uint8_t addr7, uint8_t *data, uint16_t len)
{
    drain(b);
    return finish(b, HAL_I2C_Master_Receive_IT(b->hi2c, (uint16_t)(addr7 << 1), data, len));
}

err_t i2c_bus_write_read(i2c_bus_t *b, uint8_t addr7, const uint8_t *prefix, uint8_t prefix_len,
                         uint8_t *data, uint16_t len)
{
    uint16_t mem;
    uint16_t size;
    if (prefix_len == 1u) {
        mem = prefix[0];
        size = I2C_MEMADD_SIZE_8BIT;
    } else if (prefix_len == 2u) {
        mem = (uint16_t)((prefix[0] << 8) | prefix[1]);   /* HAL 先送 MSB */
        size = I2C_MEMADD_SIZE_16BIT;
    } else {
        return ERR_PARAM;
    }
    drain(b);
    return finish(b, HAL_I2C_Mem_Read_IT(b->hi2c, (uint16_t)(addr7 << 1), mem, size, data, len));
}

/* ---------- 卡死復原 ---------- */
static void delay_us(uint32_t us)
{
    uint64_t end = time_now_us() + us;
    while (time_now_us() < end) {
    }
}

static void pin_od_output(GPIO_TypeDef *port, uint16_t pin)
{
    GPIO_InitTypeDef g = {0};
    g.Pin = pin;
    g.Mode = GPIO_MODE_OUTPUT_OD;
    g.Pull = GPIO_PULLUP;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(port, &g);
}

void i2c_bus_recover(i2c_bus_t *b)
{
    HAL_I2C_DeInit(b->hi2c);

    pin_od_output(b->scl_port, b->scl_pin);
    pin_od_output(b->sda_port, b->sda_pin);
    board_pin_write(b->sda_port, b->sda_pin, true);     /* 放開 SDA，讓從端決定電位 */
    board_pin_write(b->scl_port, b->scl_pin, true);
    delay_us(5);

    /* 最多 9 個 clock，讓從端把卡住的 byte 吐完並放開 SDA */
    for (int i = 0; i < 9 && !board_pin_read(b->sda_port, b->sda_pin); i++) {
        board_pin_write(b->scl_port, b->scl_pin, false);
        delay_us(5);
        board_pin_write(b->scl_port, b->scl_pin, true);
        delay_us(5);
    }

    /* 手動 STOP：SCL 高時 SDA 由低轉高 */
    board_pin_write(b->scl_port, b->scl_pin, false);
    delay_us(5);
    board_pin_write(b->sda_port, b->sda_pin, false);
    delay_us(5);
    board_pin_write(b->scl_port, b->scl_pin, true);
    delay_us(5);
    board_pin_write(b->sda_port, b->sda_pin, true);
    delay_us(5);

    /* STM32F4 errata：BUSY 旗標可能卡住，需用 SWRST 清除 */
    b->hi2c->Instance->CR1 |= I2C_CR1_SWRST;
    b->hi2c->Instance->CR1 &= ~I2C_CR1_SWRST;

    HAL_I2C_Init(b->hi2c);                              /* MspInit 會把腳位切回 AF */
    b->stats.recover++;
}
