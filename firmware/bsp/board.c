#include "board.h"
#include "FreeRTOS.h"
#include "task.h"

void board_safe_outputs(void)
{
    board_pin_write(TEC_EN_PORT, TEC_EN_PIN, false);
    board_pin_write(ADS_CS_PORT, ADS_CS_PIN, true);
    board_pin_write(DAC_CS_PORT, DAC_CS_PIN, true);
    board_pin_write(Z1_PWR_PORT, Z1_PWR_PIN, true);
    board_pin_write(Z2_PWR_PORT, Z2_PWR_PIN, true);
}

void board_z_power_cycle(uint8_t ch)
{
    GPIO_TypeDef *port = (ch == 0u) ? Z1_PWR_PORT : Z2_PWR_PORT;
    uint16_t      pin  = (ch == 0u) ? Z1_PWR_PIN  : Z2_PWR_PIN;
    board_pin_write(port, pin, false);
    vTaskDelay(pdMS_TO_TICKS(30));      /* 等去耦電容放電 */
    board_pin_write(port, pin, true);
    vTaskDelay(pdMS_TO_TICKS(20));      /* 等晶片內部振盪器穩定 */
}
