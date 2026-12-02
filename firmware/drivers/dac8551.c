#include "dac8551.h"

err_t dac8551_write_code(spi_dev_t *d, uint16_t code)
{
    /* 24-bit 框：[6 bit 不理會 | PD1 PD0 = 00 正常輸出] [D15..D8] [D7..D0] */
    uint8_t tx[3] = { 0x00, (uint8_t)(code >> 8), (uint8_t)code };
    return spi_dev_xfer(d, tx, NULL, 3u);
}

err_t dac8551_write_u(spi_dev_t *d, float u)
{
    return dac8551_write_code(d, dac8551_u_to_code(u));
}
