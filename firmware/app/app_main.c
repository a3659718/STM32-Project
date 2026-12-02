#include "app_main.h"
#include "app_config.h"
#include "app_state.h"
#include "board.h"
#include "cmd_dispatch.h"
#include "config_store.h"
#include "fault.h"
#include "i2c_bus.h"
#include "log.h"
#include "monitor.h"
#include "stream.h"
#include "supervisor.h"
#include "tec_task.h"
#include "timebase.h"
#include "usb_link.h"
#include "z_task.h"

/* ---------- 匯流排與裝置 ---------- */
static i2c_bus_t s_i2c[Z_CHANNELS] = {
    { .hi2c = &hi2c1, .scl_port = I2C1_SCL_PORT, .scl_pin = I2C1_SCL_PIN,
      .sda_port = I2C1_SDA_PORT, .sda_pin = I2C1_SDA_PIN },
    { .hi2c = &hi2c2, .scl_port = I2C2_SCL_PORT, .scl_pin = I2C2_SCL_PIN,
      .sda_port = I2C2_SDA_PORT, .sda_pin = I2C2_SDA_PIN },
};
static spi_bus_t s_spi2 = { .hspi = &hspi2 };
static spi_dev_t s_ads  = { .bus = &s_spi2, .cs_port = ADS_CS_PORT, .cs_pin = ADS_CS_PIN };
static spi_dev_t s_dac  = { .bus = &s_spi2, .cs_port = DAC_CS_PORT, .cs_pin = DAC_CS_PIN };

spi_dev_t *app_spi_ads(void) { return &s_ads; }
spi_dev_t *app_spi_dac(void) { return &s_dac; }

/* ---------- 任務（全部靜態配置，scheduler 啟動後不再 malloc）---------- */
#define TASK_DEF(id, words) \
    static StackType_t id##_stack[words]; \
    static StaticTask_t id##_tcb

TASK_DEF(t_tec, STACK_TEC);
TASK_DEF(t_z1, STACK_Z);
TASK_DEF(t_z2, STACK_Z);
TASK_DEF(t_usbrx, STACK_USB_RX);
TASK_DEF(t_cmd, STACK_CMD);
TASK_DEF(t_tx, STACK_STREAM_TX);
TASK_DEF(t_mon, STACK_MONITOR);
TASK_DEF(t_sup, STACK_SUPERVISOR);
TASK_DEF(t_log, STACK_LOG);

enum { T_TEC, T_Z1, T_Z2, T_USBRX, T_CMD, T_TX, T_MON, T_SUP, T_LOG, T_COUNT };
static app_task_t s_tasks[T_COUNT];

size_t app_tasks(const app_task_t **out)
{
    *out = s_tasks;
    return T_COUNT;
}

static void spawn(int idx, TaskFunction_t fn, const char *name, uint16_t words, void *arg,
                  UBaseType_t prio, StackType_t *stack, StaticTask_t *tcb)
{
    s_tasks[idx].handle = xTaskCreateStatic(fn, name, words, arg, prio, stack, tcb);
    s_tasks[idx].stack_words = words;
    s_tasks[idx].name = name;
    configASSERT(s_tasks[idx].handle != NULL);
}

void app_init(void)
{
    /* 1. 安全狀態與診斷資料最先處理 */
    fault_boot_init();
    board_safe_outputs();
    timebase_start();

    /* 2. 參數 */
    (void)config_load();

    /* 3. 服務層物件（只建立 RTOS 物件，不碰需要任務環境的硬體） */
    supervisor_init();
    log_init();
    usb_link_init();
    stream_init();
    app_state_init();
    monitor_init();
    cmd_init();
    (void)spi_bus_init(&s_spi2);
    for (uint8_t ch = 0; ch < Z_CHANNELS; ch++) {
        (void)i2c_bus_init(&s_i2c[ch]);
        z_init(ch, &s_i2c[ch]);
    }
    (void)tec_set_setpoint(25.0f);

    /* 4. 任務。晶片自我測試在各自任務開頭執行（需要 I²C 中斷與 vTaskDelay） */
    spawn(T_TEC,   tec_task,        "tTec",   STACK_TEC,        NULL,            PRIO_TEC,        t_tec_stack,   &t_tec_tcb);
    spawn(T_Z1,    z_task,          "tZ1",    STACK_Z,          (void *)0,       PRIO_Z,          t_z1_stack,    &t_z1_tcb);
    spawn(T_Z2,    z_task,          "tZ2",    STACK_Z,          (void *)1,       PRIO_Z,          t_z2_stack,    &t_z2_tcb);
    spawn(T_USBRX, usb_rx_task,     "tUsbRx", STACK_USB_RX,     NULL,            PRIO_USB_RX,     t_usbrx_stack, &t_usbrx_tcb);
    spawn(T_CMD,   cmd_task,        "tCmd",   STACK_CMD,        NULL,            PRIO_CMD,        t_cmd_stack,   &t_cmd_tcb);
    spawn(T_TX,    stream_task,     "tTx",    STACK_STREAM_TX,  NULL,            PRIO_STREAM_TX,  t_tx_stack,    &t_tx_tcb);
    spawn(T_MON,   monitor_task,    "tMon",   STACK_MONITOR,    NULL,            PRIO_MONITOR,    t_mon_stack,   &t_mon_tcb);
    spawn(T_SUP,   supervisor_task, "tSup",   STACK_SUPERVISOR, NULL,            PRIO_SUPERVISOR, t_sup_stack,   &t_sup_tcb);
    spawn(T_LOG,   log_task,        "tLog",   STACK_LOG,        NULL,            PRIO_LOG,        t_log_stack,   &t_log_tcb);

    LOG_I("ThermoZ fw %d.%d.%d reset=%u count=%u", FW_VERSION_MAJOR, FW_VERSION_MINOR, FW_VERSION_PATCH,
          (unsigned)fault_reset_cause(), (unsigned)fault_record()->reset_count);
}
