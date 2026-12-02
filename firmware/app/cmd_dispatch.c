#include "cmd_dispatch.h"
#include "app_config.h"
#include "app_state.h"
#include "config_store.h"
#include "fault.h"
#include "frame.h"
#include "monitor.h"
#include "supervisor.h"
#include "tec_task.h"
#include "usb_link.h"
#include "z_task.h"
#include "log.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include <string.h>

typedef struct {
    uint16_t seq;
    uint8_t  id;
    uint16_t len;
    uint8_t  data[CMD_MAX_PAYLOAD];
} cmd_msg_t;

#define RESP_MAX 256

static QueueHandle_t  s_q;
static StaticQueue_t  s_q_buf;
static uint8_t        s_q_storage[CMD_QUEUE_DEPTH * sizeof(cmd_msg_t)];
static frame_parser_t s_parser;

/* 重送防護：同一個 seq + id 再來一次，只回上次的結果，不重複執行 */
static bool     s_has_last;
static uint16_t s_last_seq;
static uint8_t  s_last_id;
static uint8_t  s_last_type;
static uint16_t s_last_len;
static uint8_t  s_last_resp[1 + RESP_MAX];

void cmd_init(void)
{
    s_q = xQueueCreateStatic(CMD_QUEUE_DEPTH, sizeof(cmd_msg_t), s_q_storage, &s_q_buf);
    frame_parser_init(&s_parser);
}

uint32_t cmd_frame_crc_errors(void) { return s_parser.crc_err + s_parser.hdr_err; }

uint8_t cmd_err_to_nak(err_t e)
{
    switch (e) {
    case ERR_PARAM:   return NAK_BAD_PARAM;
    case ERR_STATE:   return NAK_BAD_STATE;
    case ERR_BUSY:    return NAK_BUSY;
    case ERR_HW:      return NAK_HW_ERROR;
    case ERR_IO:      return NAK_HW_ERROR;
    case ERR_TIMEOUT: return NAK_TIMEOUT;
    default:          return NAK_INTERNAL;
    }
}

static void send_nak_direct(uint16_t seq, uint8_t id, uint8_t code)
{
    uint8_t p[2] = { id, code };
    (void)usb_link_send(PT_NAK, seq, p, 2u, USB_TX_TIMEOUT_MS);
}

/* ---------- tUsbRx ---------- */
static void on_frame(void *ctx, const frame_t *f)
{
    (void)ctx;
    if (f->type != PT_CMD || f->len < 1u) {
        return;
    }
    cmd_msg_t m;
    m.seq = f->seq;
    m.id  = f->payload[0];
    m.len = (uint16_t)(f->len - 1u);
    if (m.len > CMD_MAX_PAYLOAD) {
        send_nak_direct(m.seq, m.id, NAK_BAD_LEN);
        return;
    }
    memcpy(m.data, &f->payload[1], m.len);
    if (m.id == CMD_PING) {
        monitor_host_ping();
    }
    if (xQueueSend(s_q, &m, 0) != pdTRUE) {
        send_nak_direct(m.seq, m.id, NAK_BUSY);
    }
}

void usb_rx_task(void *arg)
{
    (void)arg;
    uint8_t buf[64];
    for (;;) {
        supervisor_heartbeat(HB_USB_RX);
        size_t n = usb_link_read(buf, sizeof(buf), 100u);
        if (n > 0u) {
            frame_parser_push(&s_parser, buf, n, on_frame, NULL);
        }
    }
}

/* ---------- 指令處理：回傳 NAK 碼（0 = 成功），回應資料寫入 out ---------- */
#define NEED_LEN(n) do { if (m->len != (n)) return NAK_BAD_LEN; } while (0)
#define TRY(expr)   do { err_t _e = (expr); if (_e != ERR_OK) return cmd_err_to_nak(_e); } while (0)

static uint8_t h_get_info(const cmd_msg_t *m, uint8_t *out, uint16_t *olen)
{
    NEED_LEN(0u);
    const fault_record_t *r = fault_record();
    pl_info_t info;
    memset(&info, 0, sizeof(info));
    info.fw_major = FW_VERSION_MAJOR;
    info.fw_minor = FW_VERSION_MINOR;
    info.fw_patch = FW_VERSION_PATCH;
    info.hw_rev = HW_REVISION;
    info.git_hash = FW_GIT_HASH;
    info.serial = config_get()->serial;
    info.proto_ver = PROTO_VERSION;
    info.reset_cause = r->reset_cause;
    info.reset_count = r->reset_count;
    info.last_fault_pc = r->hardfault_valid ? r->hf_pc : 0u;
    info.last_missing_hb = r->missing_hb;
    memcpy(out, &info, sizeof(info));
    *olen = (uint16_t)sizeof(info);
    return 0u;
}

static uint8_t h_get_status(const cmd_msg_t *m, uint8_t *out, uint16_t *olen)
{
    NEED_LEN(0u);
    pl_status_t st;
    monitor_fill_status(&st);
    memcpy(out, &st, sizeof(st));
    *olen = (uint16_t)sizeof(st);
    return 0u;
}

static uint8_t h_z_config(const cmd_msg_t *m)
{
    NEED_LEN(sizeof(pl_z_config_t));
    pl_z_config_t c;
    memcpy(&c, m->data, sizeof(c));
    if ((c.ch_mask & 0x3u) == 0u) {
        return NAK_BAD_PARAM;
    }
    TRY(z_validate_config(&c));
    for (uint8_t ch = 0; ch < Z_CHANNELS; ch++) {
        if (c.ch_mask & (1u << ch)) {
            TRY(z_set_config(ch, &c));
        }
    }
    return 0u;
}

static uint8_t h_z_sweep(const cmd_msg_t *m, uint8_t *out, uint16_t *olen)
{
    NEED_LEN(1u);
    uint8_t mask = m->data[0] & 0x3u;
    if (mask == 0u) {
        return NAK_BAD_PARAM;
    }
    TRY(app_state_request(REQ_SWEEP_START));
    uint16_t ids[Z_CHANNELS] = {0};
    err_t first_err = ERR_OK;
    uint8_t started = 0u;
    for (uint8_t ch = 0; ch < Z_CHANNELS; ch++) {
        if (mask & (1u << ch)) {
            err_t e = z_start_sweep(ch, &ids[ch]);
            if (e == ERR_OK) {
                started++;
            } else if (first_err == ERR_OK) {
                first_err = e;
            }
        }
    }
    if (started == 0u) {
        (void)app_state_request(REQ_SWEEP_DONE);   /* 一個都沒開始：退回原狀態 */
        return cmd_err_to_nak(first_err);
    }
    memcpy(out, ids, sizeof(ids));                 /* 沒啟動的通道 id = 0 */
    *olen = (uint16_t)sizeof(ids);
    return 0u;
}

static uint8_t h_z_temp(const cmd_msg_t *m, uint8_t *out, uint16_t *olen)
{
    NEED_LEN(0u);
    float t[Z_CHANNELS];
    for (uint8_t ch = 0; ch < Z_CHANNELS; ch++) {
        t[ch] = z_chip_temp(ch);
    }
    memcpy(out, t, sizeof(t));
    *olen = (uint16_t)sizeof(t);
    return 0u;
}

static uint8_t h_tec_set(const cmd_msg_t *m)
{
    NEED_LEN(sizeof(float));
    float sp;
    memcpy(&sp, m->data, sizeof(sp));
    if (!(sp >= TEC_SETPOINT_MIN_C && sp <= TEC_SETPOINT_MAX_C)) {
        return NAK_BAD_PARAM;
    }
    TRY(app_state_request(REQ_SETPOINT_CHANGED));  /* 掃頻中不允許改溫度 */
    TRY(tec_set_setpoint(sp));
    return 0u;
}

static uint8_t h_tec_enable(const cmd_msg_t *m)
{
    NEED_LEN(1u);
    if (m->data[0] != 0u) {
        TRY(app_state_request(REQ_TEC_ENABLE));
        tec_enable(true);
    } else {
        TRY(app_state_request(REQ_TEC_DISABLE));
        tec_enable(false);
    }
    return 0u;
}

static uint8_t h_tec_pid(const cmd_msg_t *m)
{
    NEED_LEN(sizeof(pl_tec_pid_t));
    pl_tec_pid_t p;
    memcpy(&p, m->data, sizeof(p));
    TRY(tec_set_pid(p.kp, p.ki, p.kd));
    config_t *c = config_get();
    c->pid_kp = p.kp;
    c->pid_ki = p.ki;
    c->pid_kd = p.kd;                              /* CONFIG_SAVE 後才寫入 Flash */
    return 0u;
}

static uint8_t h_calib_read(const cmd_msg_t *m, uint8_t *out, uint16_t *olen)
{
    NEED_LEN(sizeof(pl_calib_hdr_t));
    pl_calib_hdr_t h;
    memcpy(&h, m->data, sizeof(h));
    if (h.len > 128u || (uint32_t)h.offset + h.len > CONFIG_CALIB_MAX) {
        return NAK_BAD_PARAM;
    }
    memcpy(out, &config_get()->calib[h.offset], h.len);
    *olen = h.len;
    return 0u;
}

static uint8_t h_calib_write(const cmd_msg_t *m)
{
    if (m->len < sizeof(pl_calib_hdr_t)) {
        return NAK_BAD_LEN;
    }
    pl_calib_hdr_t h;
    memcpy(&h, m->data, sizeof(h));
    if (m->len != sizeof(h) + h.len || h.len > 128u || (uint32_t)h.offset + h.len > CONFIG_CALIB_MAX) {
        return NAK_BAD_PARAM;
    }
    config_t *c = config_get();
    memcpy(&c->calib[h.offset], &m->data[sizeof(h)], h.len);
    if (h.offset + h.len > c->calib_len) {
        c->calib_len = (uint16_t)(h.offset + h.len);
    }
    return 0u;
}

static uint8_t dispatch(const cmd_msg_t *m, uint8_t *out, uint16_t *olen, bool *reboot_boot)
{
    *olen = 0u;
    switch (m->id) {
    case CMD_GET_INFO:    return h_get_info(m, out, olen);
    case CMD_GET_STATUS:  return h_get_status(m, out, olen);
    case CMD_PING:        return 0u;
    case CMD_Z_CONFIG:    return h_z_config(m);
    case CMD_Z_SWEEP:     return h_z_sweep(m, out, olen);
    case CMD_Z_STOP:      NEED_LEN(1u); z_request_stop(m->data[0]); return 0u;
    case CMD_Z_TEMP:      return h_z_temp(m, out, olen);
    case CMD_TEC_SET:     return h_tec_set(m);
    case CMD_TEC_ENABLE:  return h_tec_enable(m);
    case CMD_TEC_PID:     return h_tec_pid(m);
    case CMD_CALIB_READ:  return h_calib_read(m, out, olen);
    case CMD_CALIB_WRITE: return h_calib_write(m);
    case CMD_CONFIG_SAVE: NEED_LEN(0u); TRY(config_save()); return 0u;
    case CMD_CLEAR_FAULT: NEED_LEN(0u); TRY(app_state_request(REQ_CLEAR_FAULT)); return 0u;
    case CMD_ENTER_BOOT: {
        NEED_LEN(0u);
        sys_state_t st = app_state_get();
        if (st != ST_IDLE && st != ST_FAULT) {
            return NAK_BAD_STATE;
        }
        *reboot_boot = true;
        return 0u;
    }
    default:
        return NAK_UNKNOWN_CMD;
    }
}

/* ---------- tCmd ---------- */
void cmd_task(void *arg)
{
    (void)arg;
    static cmd_msg_t m;
    static uint8_t   resp[1 + RESP_MAX];
    for (;;) {
        supervisor_heartbeat(HB_CMD);
        if (xQueueReceive(s_q, &m, pdMS_TO_TICKS(200)) != pdTRUE) {
            continue;
        }
        if (s_has_last && m.seq == s_last_seq && m.id == s_last_id) {
            (void)usb_link_send(s_last_type, m.seq, s_last_resp, s_last_len, USB_TX_TIMEOUT_MS);
            continue;
        }

        bool reboot_boot = false;
        uint16_t olen = 0u;
        uint8_t nak = dispatch(&m, &resp[1], &olen, &reboot_boot);
        uint8_t type;
        resp[0] = m.id;
        if (nak == 0u) {
            type = PT_ACK;
            olen = (uint16_t)(olen + 1u);
        } else {
            type = PT_NAK;
            resp[1] = nak;
            olen = 2u;
            LOG_W("cmd 0x%02x NAK %u", m.id, nak);
        }
        (void)usb_link_send(type, m.seq, resp, olen, USB_TX_TIMEOUT_MS);

        s_has_last = true;
        s_last_seq = m.seq;
        s_last_id = m.id;
        s_last_type = type;
        s_last_len = olen;
        memcpy(s_last_resp, resp, olen);

        if (reboot_boot) {
            vTaskDelay(pdMS_TO_TICKS(50));             /* 讓 ACK 送完 */
            fault_reboot_to_bootloader();
        }
    }
}
