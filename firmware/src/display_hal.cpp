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
uint8_t s_gt911_addr = GT911_ADDR1;

lv_disp_draw_buf_t s_draw_buf;
lv_color_t *s_buf1 = nullptr;
lv_disp_drv_t s_disp_drv;
lv_indev_drv_t s_indev_drv;

// Cached GT911 touch state (prevents phantom release glitches when bufferStatus == 0)
bool s_cached_pressed = false;
int16_t s_cached_x = 0;
int16_t s_cached_y = 0;
uint32_t s_last_gt911_frame_ms = 0;

// Backlight & Night-phase state machine
bool s_is_day = true;
uint8_t s_target_pct = BL_DAY_PCT;
uint8_t s_current_pct = 0;
uint32_t s_last_touch_ms = 0;
uint32_t s_last_fade_ms = 0;
bool s_asleep = false;
bool s_swallow_until_release = false;
bool s_forced_bl = false;
bool s_bl_pwm_ok = false;
uint32_t s_bl_max_duty = BL_PWM_MAX_DUTY;

static void writeBacklightPwm(uint8_t pct) {
    if (pct > 100) pct = 100;
    s_current_pct = pct;
    if (!s_bl_pwm_ok) {
        digitalWrite(BL_PIN, pct > 0 ? HIGH : LOW);
        return;
    }
    // ESP32 Arduino LEDC promotes max_duty (4095) -> 4096 (100% solid DC HIGH, zero coil whine)
    // and 0 -> 0% solid LOW (absolut null Störlicht in 6h-Dunkelphase).
    uint32_t duty = (pct == 0) ? 0 : (uint32_t)(((uint64_t)pct * s_bl_max_duty + 50ULL) / 100ULL);
    ledcWrite(BL_PWM_CHANNEL, duty);
}

static void lvglFlushCb(lv_disp_drv_t *disp, const lv_area_t *area, lv_color_t *color_p) {
    uint32_t w = (uint32_t)(area->x2 - area->x1 + 1);
    uint32_t h = (uint32_t)(area->y2 - area->y1 + 1);
    s_gfx->draw16bitRGBBitmap(area->x1, area->y1, (uint16_t *)&color_p->full, w, h);
    lv_disp_flush_ready(disp);
}

// Peek GT911 status register 0x814E without clearing it prematurely
static bool gt911HasNewFrame(uint8_t &statusOut) {
    Wire.beginTransmission(s_gt911_addr);
    Wire.write(highByte(GT911_POINT_INFO));
    Wire.write(lowByte(GT911_POINT_INFO));
    if (Wire.endTransmission() != 0) {
        return false;
    }
    if (Wire.requestFrom(s_gt911_addr, (uint8_t)1) != 1) {
        return false;
    }
    statusOut = Wire.read();
    return (statusOut & 0x80) != 0;
}

static void lvglTouchReadCb(lv_indev_drv_t * /*drv*/, lv_indev_data_t *data) {
    if (!s_touch) {
        data->state = LV_INDEV_STATE_REL;
        return;
    }

    uint32_t now = millis();
    uint8_t statusByte = 0;

    if (gt911HasNewFrame(statusByte)) {
        // Fresh scan frame available: let TAMC_GT911 read points & clear 0x814E
        s_touch->read();
        s_last_gt911_frame_ms = now;

        if (s_touch->isTouched && s_touch->touches > 0) {
            int16_t tx = s_touch->points[0].x;
            int16_t ty = s_touch->points[0].y;
            if (tx < 0) tx = 0;
            if (tx >= SCREEN_WIDTH) tx = SCREEN_WIDTH - 1;
            if (ty < 0) ty = 0;
            if (ty >= SCREEN_HEIGHT) ty = SCREEN_HEIGHT - 1;
            s_cached_pressed = true;
            s_cached_x = tx;
            s_cached_y = ty;
        } else {
            s_cached_pressed = false;
        }
    } else if (s_cached_pressed && (now - s_last_gt911_frame_ms) > 120UL) {
        // Safety guard: release if GT911 went silent for >120 ms
        s_cached_pressed = false;
    }

    if (s_cached_pressed) {
        s_last_touch_ms = now;

        // In 6h dark phase: first touch while display is off (0%) gently wakes to 15%
        // and swallows the press until release so no hidden button is pressed accidentally.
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

        data->point.x = s_cached_x;
        data->point.y = s_cached_y;
        data->state = LV_INDEV_STATE_PR;
    } else {
        s_swallow_until_release = false;
        data->state = LV_INDEV_STATE_REL;
    }
}

static uint8_t probeGt911Address() {
    Wire.begin(TOUCH_SDA, TOUCH_SCL);
    Wire.setClock(200000);
    delay(15);

    Wire.beginTransmission(GT911_ADDR1); // 0x5D (Guition 4848S040 default)
    if (Wire.endTransmission() == 0) {
        return GT911_ADDR1;
    }
    Wire.beginTransmission(GT911_ADDR2); // 0x14 fallback
    if (Wire.endTransmission() == 0) {
        return GT911_ADDR2;
    }
    return GT911_ADDR1;
}

static void logGt911ProductId() {
    Wire.beginTransmission(s_gt911_addr);
    Wire.write(highByte(GT911_PRODUCT_ID));
    Wire.write(lowByte(GT911_PRODUCT_ID));
    if (Wire.endTransmission() == 0 && Wire.requestFrom(s_gt911_addr, (uint8_t)4) == 4) {
        char id[5] = {};
        for (int i = 0; i < 4; ++i) id[i] = (char)Wire.read();
        Serial.printf("[HAL] GT911 online @ 0x%02X (Product ID: %s)\n", s_gt911_addr, id);
    } else {
        Serial.printf("[HAL] GT911 probe @ 0x%02X (no ID response)\n", s_gt911_addr);
    }
}

} // namespace

namespace DisplayHal {

bool begin() {
    // 1. Backlight PWM on GPIO 38 @ 150 Hz (12-bit: 40MHz / (150 * 4096) = 65.1 <= 1023)
    pinMode(BL_PIN, OUTPUT);
    digitalWrite(BL_PIN, LOW);
    uint32_t actualFreq = ledcSetup(BL_PWM_CHANNEL, BL_PWM_FREQ_HZ, BL_PWM_RES_BITS);
    if (actualFreq > 0) {
        s_bl_pwm_ok = true;
        s_bl_max_duty = BL_PWM_MAX_DUTY;
        ledcAttachPin(BL_PIN, BL_PWM_CHANNEL);
        Serial.printf("[HAL] Backlight LEDC ready: %lu Hz (%u-bit) on GPIO %u\n",
                      (unsigned long)actualFreq, BL_PWM_RES_BITS, BL_PIN);
    } else {
        // Fallback: 1000 Hz @ 10-bit (or digital GPIO if LEDC unavailable)
        actualFreq = ledcSetup(BL_PWM_CHANNEL, 1000, 10);
        if (actualFreq > 0) {
            s_bl_pwm_ok = true;
            s_bl_max_duty = 1023;
            ledcAttachPin(BL_PIN, BL_PWM_CHANNEL);
            Serial.printf("[HAL] Backlight LEDC fallback: %lu Hz (10-bit)\n", (unsigned long)actualFreq);
        } else {
            s_bl_pwm_ok = false;
            Serial.println("[HAL] Backlight LEDC unavailable -> digital GPIO fallback");
        }
    }
    writeBacklightPwm(0);

    // 2. Deselect microSD CS (GPIO 42) before ST7701S SWSPI init (shared SCK=48, MOSI=47)
    pinMode(SD_SPI_CS, OUTPUT);
    digitalWrite(SD_SPI_CS, HIGH);

    // 3. ST7701S 3-wire 9-bit SWSPI + 16-bit RGB parallel bus (Guition ESP32-S3-4848S040)
    s_spi_bus = new Arduino_SWSPI(
        GFX_NOT_DEFINED /* DC -> 9-bit 3-wire SPI */,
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
        g_net_cfg.touch_flip ? 2 : 0 /* rotation 0° or 180° */,
        true /* auto_flush: partial PSRAM Cache_WriteBack_Addr */,
        s_spi_bus,
        GFX_NOT_DEFINED /* RST */,
        bw_st7701_init_operations,
        sizeof(bw_st7701_init_operations)
    );

    if (!s_gfx->begin()) {
        Serial.println("[HAL] Arduino_RGB_Display init failed (check OPI PSRAM)!");
        return false;
    }

    // Pre-fill framebuffer with Blütenwerk dark green before backlight turns on
    s_gfx->fillScreen(s_gfx->color565(0x03, 0x30, 0x28));

    // 4. Capacitive Touch (TAMC_GT911 on SDA=19, SCL=45)
    s_gt911_addr = probeGt911Address();
    s_touch = new TAMC_GT911(TOUCH_SDA, TOUCH_SCL, TOUCH_INT, TOUCH_RST, SCREEN_WIDTH, SCREEN_HEIGHT);
    s_touch->begin(s_gt911_addr);
    Wire.setClock(200000); // Stable clock on GPIO 45 (strapping pin)
    setRotation180(g_net_cfg.touch_flip);
    logGt911ProductId();

    // 5. LVGL 8.3 initialization + 480x40 partial buffer in fast internal SRAM (PSRAM fallback)
    lv_init();

    constexpr uint32_t BUF_LINES = 40;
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

    return true;
}

void enableBacklightAfterBoot() {
    // Allow 2 RGB frames (~50ms @ 42Hz) to latch clean splash before illuminating panel
    delay(50);
    s_forced_bl = false;
    s_asleep = false;
    s_target_pct = BL_DAY_PCT;
    writeBacklightPwm(BL_DAY_PCT);
}

void setRotation180(bool flip180) {
    if (s_gfx) {
        s_gfx->setRotation(flip180 ? 2 : 0);
    }
    if (s_touch) {
        // TAMC_GT911 ROTATION_INVERTED returns unmirrored raw (x, y) matching rotation=0
        // on Guition ESP32-S3-4848S040; ROTATION_NORMAL mirrors both axes (180°).
        s_touch->setRotation(flip180 ? ROTATION_NORMAL : ROTATION_INVERTED);
    }
}

void updateBacklight(bool isDayPhase) {
    if (s_forced_bl) return;

    uint32_t now = millis();
    bool phaseChanged = (isDayPhase != s_is_day);
    s_is_day = isDayPhase;

    if (s_is_day) {
        s_asleep = false;
        s_target_pct = BL_DAY_PCT;
    } else {
        if (phaseChanged && !s_asleep) {
            s_target_pct = BL_NIGHT_WAKE_PCT;
        }
        if ((now - s_last_touch_ms) >= BL_NIGHT_SLEEP_MS) {
            s_asleep = true;
            s_target_pct = 0; // 0% — absolut null Störlicht!
        } else if (!s_asleep) {
            s_target_pct = BL_NIGHT_WAKE_PCT; // 15% sanftes Aufwecken bei Touch
        }
    }

    if (s_current_pct != s_target_pct && (now - s_last_fade_ms) >= 12) {
        s_last_fade_ms = now;
        if (s_target_pct == 0) {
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

void resumeBacklightAuto() {
    s_forced_bl = false;
    s_last_touch_ms = millis();
    s_asleep = false;
}

uint8_t getCurrentBacklightPercent() {
    return s_current_pct;
}

bool isDisplayAsleep() {
    return s_asleep;
}

} // namespace DisplayHal
