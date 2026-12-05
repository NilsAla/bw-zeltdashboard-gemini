#include "display_hal.h"
#include "config.h"
#include "st7701_init.h"
#include "app_state.h"

#include <Arduino.h>
#include <Wire.h>
#include <Arduino_GFX_Library.h>
#include <TAMC_GT911.h>
#include <lvgl.h>
#include <esp_heap_caps.h>

namespace {

Arduino_DataBus *s_spi_bus = nullptr;
Arduino_ESP32RGBPanel *s_rgb_panel = nullptr;
Arduino_RGB_Display *s_gfx = nullptr;
TAMC_GT911 *s_touch = nullptr;

lv_disp_draw_buf_t s_draw_buf;
lv_color_t *s_buf1 = nullptr;
lv_disp_drv_t s_disp_drv;
lv_indev_drv_t s_indev_drv;

// Backlight & Night-phase state machine
bool s_is_day = true;
uint8_t s_target_pct = BL_DAY_PCT;
uint8_t s_current_pct = 0;
uint32_t s_last_touch_ms = 0;
uint32_t s_last_fade_ms = 0;
bool s_asleep = false;
bool s_swallow_until_release = false;
bool s_forced_bl = false;

static void writeBacklightPwm(uint8_t pct) {
    if (pct > 100) pct = 100;
    s_current_pct = pct;
    // Exact 0 duty cycle when pct == 0 -> zero light leak in dark phase
    uint32_t duty = (pct == 0) ? 0 : (uint32_t)((pct * 255U + 50U) / 100U);
    ledcWrite(BL_PWM_CHANNEL, duty);
}

static void lvglFlushCb(lv_disp_drv_t *disp, const lv_area_t *area, lv_color_t *color_p) {
    uint32_t w = (uint32_t)(area->x2 - area->x1 + 1);
    uint32_t h = (uint32_t)(area->y2 - area->y1 + 1);
    s_gfx->draw16bitRGBBitmap(area->x1, area->y1, (uint16_t *)&color_p->full, w, h);
    lv_disp_flush_ready(disp);
}

static void lvglTouchReadCb(lv_indev_drv_t * /*drv*/, lv_indev_data_t *data) {
    if (!s_touch) {
        data->state = LV_INDEV_STATE_REL;
        return;
    }

    s_touch->read();
    if (s_touch->isTouched && s_touch->touches > 0) {
        s_last_touch_ms = millis();

        // In 6h dark phase: first touch while display is off (0%) gently wakes to 15%
        // and swallows the touch so no hidden button is pressed accidentally.
        if (s_asleep) {
            s_asleep = false;
            s_target_pct = s_is_day ? BL_DAY_PCT : BL_NIGHT_WAKE_PCT;
            s_swallow_until_release = true;
            data->state = LV_INDEV_STATE_REL;
            return;
        }

        if (s_swallow_until_release) {
            data->state = LV_INDEV_STATE_REL;
            return;
        }

        int16_t tx = s_touch->points[0].x;
        int16_t ty = s_touch->points[0].y;
        if (tx < 0) tx = 0;
        if (tx >= SCREEN_WIDTH) tx = SCREEN_WIDTH - 1;
        if (ty < 0) ty = 0;
        if (ty >= SCREEN_HEIGHT) ty = SCREEN_HEIGHT - 1;

        data->point.x = tx;
        data->point.y = ty;
        data->state = LV_INDEV_STATE_PR;
    } else {
        s_swallow_until_release = false;
        data->state = LV_INDEV_STATE_REL;
    }
}

static uint8_t probeGt911Address() {
    Wire.begin(TOUCH_SDA, TOUCH_SCL);
    Wire.setClock(400000);
    delay(10);

    Wire.beginTransmission(GT911_ADDR1); // 0x5D (default on Guition 4848S040)
    if (Wire.endTransmission() == 0) {
        return GT911_ADDR1;
    }
    Wire.beginTransmission(GT911_ADDR2); // 0x14 fallback
    if (Wire.endTransmission() == 0) {
        return GT911_ADDR2;
    }
    return GT911_ADDR1;
}

} // namespace

namespace DisplayHal {

bool begin() {
    // 1. Backlight PWM on GPIO 38 @ 150 Hz (start dark until screen is initialized)
    ledcSetup(BL_PWM_CHANNEL, BL_PWM_FREQ_HZ, BL_PWM_RES_BITS);
    ledcAttachPin(BL_PIN, BL_PWM_CHANNEL);
    writeBacklightPwm(0);

    // 2. ST7701S 3-wire SWSPI + 16-bit RGB parallel bus
    s_spi_bus = new Arduino_SWSPI(
        GFX_NOT_DEFINED /* DC */,
        LCD_SPI_CS,
        LCD_SPI_SCK,
        LCD_SPI_MOSI,
        GFX_NOT_DEFINED /* MISO */
    );

    s_rgb_panel = new Arduino_ESP32RGBPanel(
        LCD_DE, LCD_VSYNC, LCD_HSYNC, LCD_PCLK,
        LCD_R0, LCD_R1, LCD_R2, LCD_R3, LCD_R4,
        LCD_G0, LCD_G1, LCD_G2, LCD_G3, LCD_G4, LCD_G5,
        LCD_B0, LCD_B1, LCD_B2, LCD_B3, LCD_B4,
        LCD_HSYNC_POL, LCD_HSYNC_FP, LCD_HSYNC_PW, LCD_HSYNC_BP,
        LCD_VSYNC_POL, LCD_VSYNC_FP, LCD_VSYNC_PW, LCD_VSYNC_BP,
        LCD_PCLK_ACT_NEG,
        LCD_PCLK_HZ,
        false /* useBigEndian */,
        0 /* de_idle_high */,
        0 /* pclk_idle_high */
    );

    s_gfx = new Arduino_RGB_Display(
        SCREEN_WIDTH,
        SCREEN_HEIGHT,
        s_rgb_panel,
        0 /* rotation */,
        true /* auto_flush */,
        s_spi_bus,
        GFX_NOT_DEFINED /* RST */,
        bw_st7701_init_operations,
        sizeof(bw_st7701_init_operations)
    );

    if (!s_gfx->begin()) {
        Serial.println("[HAL] Arduino_RGB_Display init failed!");
        return false;
    }

    // Fill base Blütenwerk dark green immediately to avoid white flash
    s_gfx->fillScreen(s_gfx->color565(0x03, 0x30, 0x28));

    // 3. Capacitive Touch (GT911 on SDA=19, SCL=45)
    uint8_t gtAddr = probeGt911Address();
    s_touch = new TAMC_GT911(TOUCH_SDA, TOUCH_SCL, TOUCH_INT, TOUCH_RST, SCREEN_WIDTH, SCREEN_HEIGHT);
    s_touch->begin(gtAddr);
    setTouchFlip(g_net_cfg.touch_flip);
    Serial.printf("[HAL] GT911 initialized at I2C 0x%02X\n", gtAddr);

    // 4. LVGL 8.3 initialization + fast internal SRAM render buffer (PSRAM fallback)
    lv_init();

    constexpr uint32_t BUF_LINES = 64;
    constexpr uint32_t BUF_PIXELS = SCREEN_WIDTH * BUF_LINES;
    s_buf1 = (lv_color_t *)heap_caps_malloc(
        BUF_PIXELS * sizeof(lv_color_t),
        MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT
    );
    if (!s_buf1) {
        s_buf1 = (lv_color_t *)heap_caps_malloc(
            BUF_PIXELS * sizeof(lv_color_t),
            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
        );
    }
    if (!s_buf1) {
        Serial.println("[HAL] LVGL draw buffer allocation failed!");
        return false;
    }

    lv_disp_draw_buf_init(&s_draw_buf, s_buf1, nullptr, BUF_PIXELS);

    lv_disp_drv_init(&s_disp_drv);
    s_disp_drv.hor_res = SCREEN_WIDTH;
    s_disp_drv.ver_res = SCREEN_HEIGHT;
    s_disp_drv.flush_cb = lvglFlushCb;
    s_disp_drv.draw_buf = &s_draw_buf;
    lv_disp_drv_register(&s_disp_drv);

    lv_indev_drv_init(&s_indev_drv);
    s_indev_drv.type = LV_INDEV_TYPE_POINTER;
    s_indev_drv.read_cb = lvglTouchReadCb;
    lv_indev_drv_register(&s_indev_drv);

    s_last_touch_ms = millis();
    s_last_fade_ms = millis();
    s_is_day = true;
    s_asleep = false;
    s_target_pct = BL_DAY_PCT;
    writeBacklightPwm(BL_DAY_PCT);

    return true;
}

void setTouchFlip(bool flip180) {
    if (!s_touch) return;
    // TAMC_GT911 ROTATION_INVERTED returns raw (x, y) matching rotation=0 on Guition 4848S040.
    // ROTATION_NORMAL mirrors both axes (180°).
    s_touch->setRotation(flip180 ? ROTATION_NORMAL : ROTATION_INVERTED);
}

void updateBacklight(bool isDayPhase) {
    if (s_forced_bl) return;

    uint32_t now = millis();
    bool phaseChanged = (isDayPhase != s_is_day);
    s_is_day = isDayPhase;

    if (s_is_day) {
        // 18h Lichtphase: always cleanly lit
        s_asleep = false;
        s_target_pct = BL_DAY_PCT;
    } else {
        // 6h Dunkelphase:
        // If we just transitioned from day to night, allow 20s grace or turn off after 20s inactivity
        if (phaseChanged && !s_asleep) {
            s_target_pct = BL_NIGHT_WAKE_PCT;
        }
        if ((now - s_last_touch_ms) >= BL_NIGHT_SLEEP_MS) {
            s_asleep = true;
            s_target_pct = 0; // 0 % — absolut null Störlicht!
        } else if (!s_asleep) {
            s_target_pct = BL_NIGHT_WAKE_PCT; // 15 % sanftes Nachtlicht nach Touch
        }
    }

    // Smooth non-blocking brightness ramp (~15ms per step)
    if (s_current_pct != s_target_pct && (now - s_last_fade_ms) >= 12) {
        s_last_fade_ms = now;
        if (s_target_pct == 0) {
            // Fast clean shutoff to 0%
            uint8_t next = (s_current_pct > 2) ? (s_current_pct - 2) : 0;
            writeBacklightPwm(next);
        } else if (s_current_pct < s_target_pct) {
            uint8_t step = (s_target_pct - s_current_pct > 5) ? 5 : 1;
            writeBacklightPwm(s_current_pct + step);
        } else {
            uint8_t step = (s_current_pct - s_target_pct > 5) ? 5 : 1;
            writeBacklightPwm(s_current_pct - step);
        }
    }
}

void forceBacklightPercent(uint8_t pct) {
    s_forced_bl = true;
    s_asleep = (pct == 0);
    s_target_pct = pct;
    writeBacklightPwm(pct);
}

uint8_t getCurrentBacklightPercent() {
    return s_current_pct;
}

bool isDisplayAsleep() {
    return s_asleep;
}

} // namespace DisplayHal
