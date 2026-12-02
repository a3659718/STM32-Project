#include "dac8551_calc.h"

uint16_t dac8551_u_to_code(float u)
{
    if (u > 1.0f) {
        u = 1.0f;
    } else if (u < -1.0f) {
        u = -1.0f;
    }
    float c = 32768.0f + u * 32767.0f;
    return (uint16_t)(c + 0.5f);
}
