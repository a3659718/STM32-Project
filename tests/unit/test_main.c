/* 單元測試：只涵蓋不依賴 HAL / FreeRTOS 的純邏輯模組 */
#include "tlite.h"
#include <string.h>
#include <stdint.h>

#include "crc.h"
#include "frame.h"
#include "ad5933_calc.h"
#include "pid.h"
#include "tec_logic.h"
#include "dac8551_calc.h"

int tl_fail = 0;
int tl_checks = 0;

/* ---------------- CRC ---------------- */
static void test_crc(void)
{
    const uint8_t s[] = "123456789";
    CHECK_EQ(crc16_ccitt(s, 9), 0x29B1);
    CHECK_EQ(crc32_ieee(s, 9), 0xCBF43926u);
    /* 分段計算結果要相同 */
    uint16_t c16 = crc16_ccitt_update(0xFFFF, s, 4);
    c16 = crc16_ccitt_update(c16, s + 4, 5);
    CHECK_EQ(c16, 0x29B1);
    uint32_t c32 = crc32_ieee_update(0, s, 3);
    c32 = crc32_ieee_update(c32, s + 3, 6);
    CHECK_EQ(c32, 0xCBF43926u);
}

/* ---------------- Frame ---------------- */
typedef struct {
    int      n;
    uint8_t  type[8];
    uint16_t seq[8];
    uint16_t len[8];
    uint8_t  first[8];
} sink_t;

static void sink_cb(void *ctx, const frame_t *f)
{
    sink_t *s = (sink_t *)ctx;
    if (s->n < 8) {
        s->type[s->n] = f->type;
        s->seq[s->n] = f->seq;
        s->len[s->n] = f->len;
        s->first[s->n] = f->len ? f->payload[0] : 0;
    }
    s->n++;
}

static void test_frame_roundtrip(void)
{
    uint8_t buf[64];
    const uint8_t pl[] = { 0x20, 0x00, 0x00, 0x14, 0x42 };   /* TEC_SET 37.0 */
    size_t n = frame_encode(buf, sizeof(buf), PT_CMD, 7, pl, sizeof(pl));
    CHECK_EQ(n, FRAME_OVERHEAD + sizeof(pl));
    CHECK_EQ(buf[0], 0xA5);
    CHECK_EQ(buf[1], 0x5A);

    frame_parser_t p; sink_t s; memset(&s, 0, sizeof(s));
    frame_parser_init(&p);
    frame_parser_push(&p, buf, n, sink_cb, &s);
    CHECK_EQ(s.n, 1);
    CHECK_EQ(s.type[0], PT_CMD);
    CHECK_EQ(s.seq[0], 7);
    CHECK_EQ(s.len[0], sizeof(pl));
    CHECK_EQ(s.first[0], 0x20);

    /* 一次一個 byte 餵入 */
    memset(&s, 0, sizeof(s));
    frame_parser_init(&p);
    for (size_t i = 0; i < n; i++) {
        frame_parser_push(&p, &buf[i], 1, sink_cb, &s);
    }
    CHECK_EQ(s.n, 1);

    /* cap 不足 */
    CHECK_EQ(frame_encode(buf, 5, PT_CMD, 1, pl, sizeof(pl)), 0);
}

static void test_frame_resync(void)
{
    uint8_t a[32], b[32], stream[128];
    const uint8_t pa[] = { 0x01 };
    const uint8_t pb[] = { 0x02, 0x03 };
    size_t na = frame_encode(a, sizeof(a), PT_CMD, 1, pa, 1);
    size_t nb = frame_encode(b, sizeof(b), PT_CMD, 2, pb, 2);

    /* 雜訊 + 壞 CRC 的 a + 正確的 b + USB 補的 0x00 */
    size_t k = 0;
    const uint8_t junk[] = { 0x00, 0xFF, 0xA5, 0x13, 0x5A };
    memcpy(stream + k, junk, sizeof(junk)); k += sizeof(junk);
    memcpy(stream + k, a, na); stream[k + na - 1] ^= 0xFF; k += na;
    memcpy(stream + k, b, nb); k += nb;
    stream[k++] = 0x00;

    frame_parser_t p; sink_t s; memset(&s, 0, sizeof(s));
    frame_parser_init(&p);
    frame_parser_push(&p, stream, k, sink_cb, &s);
    CHECK_EQ(s.n, 1);
    CHECK_EQ(s.seq[0], 2);
    CHECK_EQ(p.crc_err, 1);

    /* 真封包藏在一個宣稱很長、但被截斷的假標頭後面 */
    uint8_t fake[] = { 0xA5, 0x5A, PROTO_VERSION, PT_CMD, 0, 0, 40, 0 };   /* len = 40，但後面沒有 */
    k = 0;
    memcpy(stream + k, fake, sizeof(fake)); k += sizeof(fake);
    memcpy(stream + k, b, nb); k += nb;
    memset(stream + k, 0x11, 60); k += 60;                                   /* 讓假封包「收滿」 */
    memset(&s, 0, sizeof(s));
    frame_parser_init(&p);
    frame_parser_push(&p, stream, k, sink_cb, &s);
    CHECK_EQ(s.n, 1);
    CHECK_EQ(s.seq[0], 2);

    /* 版本錯誤、長度超限 */
    uint8_t badv[] = { 0xA5, 0x5A, 0x09, PT_CMD, 0, 0, 0, 0, 0, 0 };
    uint8_t badl[] = { 0xA5, 0x5A, PROTO_VERSION, PT_CMD, 0, 0, 0xFF, 0xFF };
    memset(&s, 0, sizeof(s));
    frame_parser_init(&p);
    frame_parser_push(&p, badv, sizeof(badv), sink_cb, &s);
    frame_parser_push(&p, badl, sizeof(badl), sink_cb, &s);
    frame_parser_push(&p, a, na, sink_cb, &s);
    CHECK_EQ(s.n, 1);
    CHECK_EQ(s.seq[0], 1);
    CHECK(p.hdr_err >= 2);

    /* 兩個封包連在一起、零長度 payload */
    uint8_t z[16];
    size_t nz = frame_encode(z, sizeof(z), PT_ACK, 9, NULL, 0);
    k = 0;
    memcpy(stream + k, z, nz); k += nz;
    memcpy(stream + k, a, na); k += na;
    memset(&s, 0, sizeof(s));
    frame_parser_init(&p);
    frame_parser_push(&p, stream, k, sink_cb, &s);
    CHECK_EQ(s.n, 2);
    CHECK_EQ(s.len[0], 0);
    CHECK_EQ(s.seq[1], 1);
}

static void test_point_size(void)
{
    CHECK_EQ(sizeof(z_point_t), 24);
    CHECK_EQ(sizeof(pl_event_t), 20);
}

/* ---------------- AD5933 ---------------- */
static void test_ad5933_freq_code(void)
{
    uint32_t c;
    CHECK(ad5933_freq_code(30000.0, 16000000u, &c));
    CHECK_EQ(c, 0x0F5C29);           /* datasheet 範例截斷為 0x0F5C28，本實作四捨五入 */
    CHECK(ad5933_freq_code(30000.0, 16776000u, &c));
    CHECK_EQ(c, 0x0EA646);
    CHECK(ad5933_freq_code(100000.0, 16776000u, &c));
    CHECK_EQ(c, 0x30D4E8);
    CHECK(ad5933_freq_code(0.0, 16776000u, &c));
    CHECK_EQ(c, 0);
    CHECK(!ad5933_freq_code(5e6, 16776000u, &c));      /* 超過 24-bit */
    CHECK(!ad5933_freq_code(1000.0, 0u, &c));
}

static void test_ad5933_settle(void)
{
    uint16_t reg, eff;
    CHECK(ad5933_settle_reg(15, &reg, &eff));   CHECK_EQ(reg, 0x000F); CHECK_EQ(eff, 15);
    CHECK(ad5933_settle_reg(511, &reg, &eff));  CHECK_EQ(reg, 0x01FF); CHECK_EQ(eff, 511);
    CHECK(ad5933_settle_reg(600, &reg, &eff));  CHECK_EQ(reg, 0x032C); CHECK_EQ(eff, 600);  /* ×2 (D10-9=01) | 300 */
    CHECK(ad5933_settle_reg(601, &reg, &eff));  CHECK_EQ(eff, 602);   /* 向上取整，不會比要求少 */
    CHECK(ad5933_settle_reg(2044, &reg, &eff)); CHECK_EQ(reg, 0x07FF); CHECK_EQ(eff, 2044);
    CHECK(!ad5933_settle_reg(2045, &reg, &eff));
}

static void test_ad5933_ctrl_temp(void)
{
    CHECK_EQ(ad5933_ctrl_hi(AD5933_FN_INIT, 0, false), 0x11);
    CHECK_EQ(ad5933_ctrl_hi(AD5933_FN_START_SWEEP, 1, true), 0x22);
    CHECK_EQ(ad5933_ctrl_hi(AD5933_FN_POWER_DOWN, 3, false), 0xA7);
    CHECK_NEAR(ad5933_temp_from_raw(0x0320), 25.0, 1e-6);
    CHECK_NEAR(ad5933_temp_from_raw(0x3FE0), -1.0, 1e-6);
    CHECK_NEAR(ad5933_temp_from_raw(0xC320), 25.0, 1e-6);   /* 高 2 bit 不理會 */
}

static void test_ad5933_sweep(void)
{
    CHECK_NEAR(ad5933_sweep_freq(1000, 101000, 101, 0, false), 1000, 1e-9);
    CHECK_NEAR(ad5933_sweep_freq(1000, 101000, 101, 50, false), 51000, 1e-9);
    CHECK_NEAR(ad5933_sweep_freq(1000, 101000, 101, 100, false), 101000, 1e-9);
    CHECK_NEAR(ad5933_sweep_freq(1000, 100000, 3, 1, true), 10000, 1e-6);
    CHECK_NEAR(ad5933_window_cycles(1000.0f, 16776000u), 0.9766, 1e-3);
    CHECK_NEAR(ad5933_max_freq(2000000u), 12500.0, 1e-3);
    CHECK_NEAR(ad5933_max_freq(16776000u), 100000.0, 1e-3);
    CHECK_EQ(ad5933_point_flags(1000, -500, 32000, 60), 0);
    CHECK_EQ(ad5933_point_flags(32767, 0, 32000, 60), ZP_FLAG_SAT);
    CHECK_EQ(ad5933_point_flags(-32768, 0, 32000, 60), ZP_FLAG_SAT);
    CHECK_EQ(ad5933_point_flags(30, 40, 32000, 60), ZP_FLAG_LOW);
}

/* ---------------- 控制 ---------------- */
static void test_pid(void)
{
    pid_ctrl_t p;
    pid_init(&p, 0.5f, 0.0f, 0.0f, -1.0f, 1.0f);
    CHECK_NEAR(pid_step(&p, 30.0f, 29.0f, 0.1f), 0.5, 1e-6);
    CHECK_NEAR(pid_step(&p, 30.0f, 20.0f, 0.1f), 1.0, 1e-6);    /* 限幅 */

    /* anti-windup：長時間飽和時積分不累積 */
    pid_init(&p, 0.5f, 0.1f, 0.0f, -1.0f, 1.0f);
    for (int i = 0; i < 1000; i++) {
        (void)pid_step(&p, 40.0f, 25.0f, 0.1f);
    }
    CHECK_NEAR(p.integ, 0.0, 1e-6);
    /* 到達目標後輸出立即回落（沒有積分殘留） */
    CHECK_NEAR(pid_step(&p, 40.0f, 40.0f, 0.1f), 0.0, 1e-6);

    /* 關掉 anti-windup：積分會一路累積到限幅 */
    pid_init(&p, 0.5f, 0.1f, 0.0f, -1.0f, 1.0f);
    p.anti_windup = false;
    for (int i = 0; i < 1000; i++) {
        (void)pid_step(&p, 40.0f, 25.0f, 0.1f);
    }
    CHECK_NEAR(p.integ, 1.0, 1e-6);

    /* 微分作用在量測值：設定值跳動不產生尖峰 */
    pid_init(&p, 0.0f, 0.0f, 1.0f, -10.0f, 10.0f);
    (void)pid_step(&p, 25.0f, 25.0f, 0.1f);
    CHECK_NEAR(pid_step(&p, 35.0f, 25.0f, 0.1f), 0.0, 1e-6);
    CHECK_NEAR(pid_step(&p, 35.0f, 25.1f, 0.1f), -1.0, 1e-4);
}

static void test_ramp_stable(void)
{
    ramp_t r;
    ramp_reset(&r, 25.0f, 1.0f);
    CHECK_NEAR(ramp_step(&r, 37.0f, 0.1f), 25.1, 1e-5);
    for (int i = 0; i < 200; i++) {
        (void)ramp_step(&r, 37.0f, 0.1f);
    }
    CHECK_NEAR(r.value, 37.0, 1e-5);
    CHECK_NEAR(ramp_step(&r, 36.95f, 0.1f), 36.95, 1e-5);

    stable_t s;
    stable_init(&s, 0.05f, 30000);
    for (int i = 0; i < 299; i++) {
        (void)stable_update(&s, 0.01f, 100);
    }
    CHECK(!s.stable);
    CHECK(stable_update(&s, 0.01f, 100));
    CHECK(!stable_update(&s, 0.2f, 100));            /* 一偏離就重新計時 */
}

static void test_runaway(void)
{
    runaway_t r;
    runaway_init(&r, 0.5f, 20000, 0.05f, 0.5f);
    /* 全力加熱 20 s，溫度反而下降（TEC 反接） */
    int tripped_at = -1;
    float t = 25.0f;
    for (int i = 0; i < 400 && tripped_at < 0; i++) {
        t -= 0.01f;
        if (runaway_update(&r, 1.0f, t, 37.0f - t, 100)) {
            tripped_at = i;
        }
    }
    CHECK(tripped_at > 190 && tripped_at < 210);

    /* 正常加熱：溫度上升，不觸發 */
    runaway_init(&r, 0.5f, 20000, 0.05f, 0.5f);
    t = 25.0f;
    int any = 0;
    for (int i = 0; i < 1000; i++) {
        t += 0.01f;
        any |= runaway_update(&r, 1.0f, t, 45.0f - t, 100);
    }
    CHECK(!any);

    /* 穩態：輸出 0.8 維持高溫、溫度不動、誤差很小 → 不能誤判 */
    runaway_init(&r, 0.5f, 20000, 0.05f, 0.5f);
    any = 0;
    for (int i = 0; i < 1000; i++) {
        any |= runaway_update(&r, 0.8f, 45.0f, 0.01f, 100);
    }
    CHECK(!any);
}

static void test_ntc(void)
{
    steinhart_t k = { 1.009249522e-3f, 2.378405444e-4f, 2.019202697e-7f };
    CHECK_NEAR(ntc_ohm_to_c(10000.0f, &k), 24.681, 0.01);
    CHECK_NEAR(ntc_ohm_to_c(3600.0f, &k), 52.825, 0.02);
    CHECK_NEAR(ntc_ratio_to_ohm(0.5f, 10000.0f), 10000.0, 1e-2);
    CHECK_EQ(ntc_check(0.5f, 0.98f, 0.02f), NTC_OK);
    CHECK_EQ(ntc_check(0.99f, 0.98f, 0.02f), NTC_OPEN);
    CHECK_EQ(ntc_check(0.01f, 0.98f, 0.02f), NTC_SHORT);
}

static void test_dac(void)
{
    CHECK_EQ(dac8551_u_to_code(0.0f), 32768);
    CHECK_EQ(dac8551_u_to_code(1.0f), 65535);
    CHECK_EQ(dac8551_u_to_code(-1.0f), 1);
    CHECK_EQ(dac8551_u_to_code(5.0f), 65535);
}

int main(void)
{
    RUN(test_crc);
    RUN(test_frame_roundtrip);
    RUN(test_frame_resync);
    RUN(test_point_size);
    RUN(test_ad5933_freq_code);
    RUN(test_ad5933_settle);
    RUN(test_ad5933_ctrl_temp);
    RUN(test_ad5933_sweep);
    RUN(test_pid);
    RUN(test_ramp_stable);
    RUN(test_runaway);
    RUN(test_ntc);
    RUN(test_dac);
    printf("\n%d checks, %d failed\n", tl_checks, tl_fail);
    return tl_fail ? 1 : 0;
}
