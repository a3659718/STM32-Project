#include "config_store.h"
#include "app_config.h"
#include "app_state.h"
#include "tec_task.h"
#include "board.h"
#include "crc.h"
#include "log.h"
#include <string.h>

#define CFG_MAGIC      0x46435A54u   /* "TZCF" */
#define CFG_VERSION    1u
#define CFG_ADDR_A     0x08008000u   /* Sector 2 */
#define CFG_ADDR_B     0x0800C000u   /* Sector 3 */
#define CFG_SECTOR_A   FLASH_SECTOR_2
#define CFG_SECTOR_B   FLASH_SECTOR_3

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t reserved;
    uint32_t seq;
    uint32_t len;
    uint32_t crc;          /* 涵蓋 config_t 本體 */
} cfg_hdr_t;

static config_t s_cfg;
static uint32_t s_seq;
static uint8_t  s_active;  /* 0 = A，1 = B */

void config_defaults(config_t *c)
{
    memset(c, 0, sizeof(*c));
    c->pid_kp = TEC_DEFAULT_KP;
    c->pid_ki = TEC_DEFAULT_KI;
    c->pid_kd = TEC_DEFAULT_KD;
    /* 10 kΩ NTC 常見係數；量產時以三點校正覆寫 */
    c->ntc_sample.a = 1.009249522e-3f;
    c->ntc_sample.b = 2.378405444e-4f;
    c->ntc_sample.c = 2.019202697e-7f;
    c->ntc_heatsink = c->ntc_sample;
    c->t_min_c = TEC_T_MIN_C;
    c->t_max_c = TEC_T_MAX_C;
    c->keep_tec_on_host_loss = 1u;
    c->sweep_requires_tec = 1u;
    c->z_calib_chip_temp_c[0] = 25.0f;
    c->z_calib_chip_temp_c[1] = 25.0f;
}

static bool slot_valid(uint32_t addr, cfg_hdr_t *out)
{
    const cfg_hdr_t *h = (const cfg_hdr_t *)addr;
    if (h->magic != CFG_MAGIC || h->version != CFG_VERSION || h->len != sizeof(config_t)) {
        return false;
    }
    const uint8_t *body = (const uint8_t *)(addr + sizeof(cfg_hdr_t));
    if (crc32_ieee(body, sizeof(config_t)) != h->crc) {
        return false;
    }
    *out = *h;
    return true;
}

bool config_load(void)
{
    cfg_hdr_t a, b;
    bool va = slot_valid(CFG_ADDR_A, &a);
    bool vb = slot_valid(CFG_ADDR_B, &b);
    if (!va && !vb) {
        config_defaults(&s_cfg);
        s_seq = 0u;
        s_active = 1u;              /* 下次寫到 A */
        return false;
    }
    bool use_b = vb && (!va || (int32_t)(b.seq - a.seq) > 0);
    uint32_t addr = use_b ? CFG_ADDR_B : CFG_ADDR_A;
    memcpy(&s_cfg, (const void *)(addr + sizeof(cfg_hdr_t)), sizeof(config_t));
    s_seq = use_b ? b.seq : a.seq;
    s_active = use_b ? 1u : 0u;
    return true;
}

config_t *config_get(void) { return &s_cfg; }

static err_t program(uint32_t addr, const uint8_t *src, uint32_t len)
{
    for (uint32_t i = 0; i < len; i += 4u) {
        uint32_t w = 0xFFFFFFFFu;
        memcpy(&w, src + i, (len - i) >= 4u ? 4u : (len - i));
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addr + i, w) != HAL_OK) {
            return ERR_IO;
        }
    }
    return ERR_OK;
}

err_t config_save(void)
{
    sys_state_t st = app_state_get();
    if (tec_is_enabled() || st == ST_SWEEPING) {
        return ERR_STATE;           /* 抹除期間 CPU 停頓，不能在控制中進行 */
    }
    uint8_t  target = (uint8_t)(s_active ^ 1u);
    uint32_t addr   = target ? CFG_ADDR_B : CFG_ADDR_A;

    cfg_hdr_t h;
    memset(&h, 0, sizeof(h));
    h.magic = CFG_MAGIC;
    h.version = CFG_VERSION;
    h.seq = s_seq + 1u;
    h.len = sizeof(config_t);
    h.crc = crc32_ieee((const uint8_t *)&s_cfg, sizeof(config_t));

    HAL_IWDG_Refresh(&hiwdg);
    HAL_FLASH_Unlock();
    FLASH_EraseInitTypeDef er = {0};
    er.TypeErase = FLASH_TYPEERASE_SECTORS;
    er.Sector = target ? CFG_SECTOR_B : CFG_SECTOR_A;
    er.NbSectors = 1;
    er.VoltageRange = FLASH_VOLTAGE_RANGE_3;
    uint32_t bad_sector = 0;
    err_t e = (HAL_FLASHEx_Erase(&er, &bad_sector) == HAL_OK) ? ERR_OK : ERR_IO;
    HAL_IWDG_Refresh(&hiwdg);
    /* 先寫本體再寫標頭：中途斷電時標頭仍是空白，這份不會被當成有效 */
    if (e == ERR_OK) {
        e = program(addr + sizeof(cfg_hdr_t), (const uint8_t *)&s_cfg, sizeof(config_t));
    }
    if (e == ERR_OK) {
        e = program(addr, (const uint8_t *)&h, sizeof(h));
    }
    HAL_FLASH_Lock();

    if (e == ERR_OK) {
        s_seq = h.seq;
        s_active = target;
        LOG_I("config saved seq=%lu slot=%c", (unsigned long)s_seq, target ? 'B' : 'A');
    } else {
        LOG_E("config save failed");
    }
    return e;
}
