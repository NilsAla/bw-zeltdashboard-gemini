#pragma once
#include <stdint.h>

// =============================================================================
// Firmware Metadata
// =============================================================================
#define FW_VERSION        "1.2.0"
#define FW_NAME           "grow-panel-gemini"
#define AP_SSID           "grow-panel-gemini"
#define MDNS_HOSTNAME     "grow-panel-gemini"

// =============================================================================
// Hardware Pinout — Guition ESP32-S3-4848S040 (480x480 IPS, ST7701S + GT911)
// =============================================================================
#define SCREEN_WIDTH      480
#define SCREEN_HEIGHT     480

// ST7701S 3-wire SWSPI init pins (shared SCK=48, MOSI=47 with microSD)
#define LCD_SPI_CS        39
#define LCD_SPI_SCK       48
#define LCD_SPI_MOSI      47
#define SD_SPI_CS         42      // Deselect HIGH before display init to avoid bus conflict

// 16-bit RGB parallel bus
#define LCD_DE            18
#define LCD_VSYNC         17
#define LCD_HSYNC         16
#define LCD_PCLK          21

#define LCD_R0            11
#define LCD_R1            12
#define LCD_R2            13
#define LCD_R3            14
#define LCD_R4            0

#define LCD_G0            8
#define LCD_G1            20
#define LCD_G2            3
#define LCD_G3            46
#define LCD_G4            9
#define LCD_G5            10

#define LCD_B0            4
#define LCD_B1            5
#define LCD_B2            6
#define LCD_B3            7
#define LCD_B4            15

// RGB panel timings (verified for Guition ESP32-S3-4848S040)
#define LCD_HSYNC_POL     1
#define LCD_HSYNC_FP      10
#define LCD_HSYNC_PW      8
#define LCD_HSYNC_BP      50

#define LCD_VSYNC_POL     1
#define LCD_VSYNC_FP      10
#define LCD_VSYNC_PW      8
#define LCD_VSYNC_BP      20

#define LCD_PCLK_ACT_NEG  0
#define LCD_PCLK_HZ       12000000

// Capacitive Touch (TAMC_GT911 over I2C; INT/RST not wired on 4848S040)
#define TOUCH_SDA         19
#define TOUCH_SCL         45
#define TOUCH_INT         255
#define TOUCH_RST         255

// Backlight PWM (GPIO 38, 150 Hz, 12-bit -> div = 40MHz / (150 * 4096) = 65.1 <= 1023!)
#define BL_PIN            38
#define BL_PWM_CHANNEL    0
#define BL_PWM_FREQ_HZ    150
#define BL_PWM_RES_BITS   12
#define BL_PWM_MAX_DUTY   ((1U << BL_PWM_RES_BITS) - 1U)
#define BL_DAY_PCT        100     // Tagphase (18h Licht): 100 %
#define BL_NIGHT_WAKE_PCT 15      // Dunkelphase (6h Nacht) bei Touch: sanft 15 %
#define BL_NIGHT_SLEEP_MS 20000UL // Nach 20 s Inaktivität in Dunkelphase: 0 % (null Störlicht)

// =============================================================================
// Blütenwerk Münster e.V. Corporate Design Palette
// =============================================================================
#define BW_HEX_BG         0x033028  // Base Dunkelgrün
#define BW_HEX_SURFACE    0x042620  // Zelt-Rahmen Innenfläche
#define BW_HEX_CARD       0x063D33  // Cards
#define BW_HEX_CARD_ALT   0x095244  // Buttons / Pressed
#define BW_HEX_BORDER     0x0E6353  // Dezente Trennlinien
#define BW_HEX_LIME       0xBBFF00  // Hellgrün / Sorte A / Primär
#define BW_HEX_VIOLET     0xAF81C2  // Violett / Sorte B / Drain / Klima-Schlechtbereich
#define BW_HEX_CYAN       0x5EEAD4  // RLF-Linie im Klimadiagramm
#define BW_HEX_TEXT       0xF8F7F4  // Warmweiß Text / VPD-Linie
#define BW_HEX_TEXT_DIM   0x9BB5AE  // Sekundärtext
#define BW_HEX_WARN       0xFB923C  // Alarm / Salzstau / pH-Alarm / Kanister abgelaufen
#define BW_HEX_DAY_BAND   0x0B5648  // Chart-Sollbereich (18h Lichtphase)
#define BW_HEX_NIGHT_BAND 0x02211C  // Chart-Sollbereich (6h Dunkelphase)
#define BW_HEX_BAD_DAY    0x542E66  // Chart-Schlechtbereich Lila (Lichtphase)
#define BW_HEX_BAD_NIGHT  0x351C42  // Chart-Schlechtbereich Lila (Dunkelphase)

// =============================================================================
// Pflanzen & Sorten-Katalog (bis zu 8 Sorten, frei pro Topf wählbar)
// =============================================================================
#define MAX_STRAINS       8
#define STRAIN_NAME_LEN   32
#define PLANT_NAME_LEN    24

static constexpr uint32_t STRAIN_HEX_COLORS[MAX_STRAINS] = {
    0xBBFF00, // 0: Blütenwerk Lime
    0xAF81C2, // 1: Blütenwerk Violett
    0x5EEAD4, // 2: Mint Cyan
    0xFDE047, // 3: Sonnengelb
    0x60A5FA, // 4: Himmelblau
    0xF472B6, // 5: Beere
    0x4ADE80, // 6: Smaragd
    0xE2E8F0, // 7: Perlweiß
};

// =============================================================================
// Klima-Sollbereiche (Vegetation · 18h Licht / 6h Dunkel · LED · Kokos)
// Skalen im KLIMA-Diagramm orientieren sich symmetrisch an diesen Zielkorridoren
// =============================================================================
#define CLIMATE_TEMP_GOOD_MIN  20.0f  // °C (< 20° = zu kalt)
#define CLIMATE_TEMP_GOOD_MAX  28.0f  // °C (> 28° = zu warm)
#define CLIMATE_TEMP_TGT_DAY   26     // MarsPro Default Ziel Tag (°C)
#define CLIMATE_TEMP_TGT_NIGHT 22     // MarsPro Default Ziel Nacht (°C)
#define CLIMATE_TEMP_DEADBAND  2      // MarsPro Default Hysterese (°C)

#define CLIMATE_RH_GOOD_MIN    50.0f  // %  (< 50% = zu trocken)
#define CLIMATE_RH_GOOD_MAX    70.0f  // %  (> 70% = zu feucht)
#define CLIMATE_RH_TGT_DAY     65     // MarsPro Default Ziel Tag (%)
#define CLIMATE_RH_TGT_NIGHT   60     // MarsPro Default Ziel Nacht (%)
#define CLIMATE_RH_DEADBAND    5      // MarsPro Default Hysterese (%)

#define CLIMATE_VPD_GOOD_MIN   0.80f  // kPa (< 0.8 = zu tief)
#define CLIMATE_VPD_GOOD_MAX   1.40f  // kPa (> 1.4 = zu hoch)

// =============================================================================
// Athena Pro Pulver-Dünger (nur Pulver — kein Flüssigdünger, kein Cleanse!)
// Basis: Leitungswasser EC 0,5 mS/cm, Kokos/Perlite, Ziel-pH immer 5,8
// =============================================================================
#define WATER_BASE_EC     0.50f
#define TARGET_PH         5.80f
#define DRAIN_PH_MIN      5.50f
#define DRAIN_PH_MAX      6.50f
#define SALT_DELTA_ALARM  1.00f   // Salzstau-Alarm ab Δ EC >= +1.0
#define SALT_DELTA_IDEAL  0.30f   // Optimal bis Δ EC <= +0.3

#define SAUCER_TIMER_SEC    (30UL * 60UL)       // 30 Min Untersetzer-Timer
#define CANISTER_TIMER_SEC  (72UL * 3600UL)     // 72h (3 Tage) Kanister-Countdown
#define PH_CAL_INTERVAL_D   14
#define EC_CAL_INTERVAL_D   30

struct NutrientMix {
    char code;             // 'A', 'B', 'C'
    const char *label;     // Button label
    float core_g_per_l;    // Pro Core (g/L)
    float grow_g_per_l;    // Pro Grow (g/L)
    float target_ec;       // Ziel-Input-EC inkl. Basis 0,5
};

static constexpr NutrientMix NUTRIENT_MIXES[3] = {
    { 'A', "W1 / Spülen", 0.238f, 0.396f, 1.10f },
    { 'B', "Woche 2–3",   0.396f, 0.660f, 1.50f },
    { 'C', "Woche 4+",    0.555f, 0.925f, 1.90f },
};
