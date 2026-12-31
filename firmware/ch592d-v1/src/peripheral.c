#include "CONFIG.h"
#include "board.h"
#include "led.h"
#include "rgb_profile.h"
#include "peripheral.h"
#include "isp.h"
#include "shutdown.h"
#include "watchdog.h"

#define LED_TICK_MS                 20
#define BUTTON_TICK_MS              20
#define SELFTEST_STEP_MS            200
#define LONG_PRESS_TICKS            75  /* 75 * 20 ms = 1.5 s */
#define ISP_HOLD_TICKS              250 /* 250 * 20 ms = 5.0 s */
#define BUTTON_DEBOUNCE_TICKS       2
#define DOUBLE_CLICK_TICKS          21 /* 21 * 20 ms = 420 ms */
#define ISP_FLASH_MS                120
#define SHUTDOWN_BLINK_MS           40
#define BATTERY_TICK_MS             2000
#define BATTERY_LOW_MV              3050
#define BATTERY_LOW_HITS            4
#define BATTERY_WARN_MV             3180
#define BATTERY_WARN_CLEAR_MV       3230
#define BATTERY_WARN_HITS           3
#define BATTERY_WARN_BLINK_PERIOD   200 /* 200 * 20 ms = 4 s */
#define BATTERY_WARN_BLINK_TICKS    4   /* 80 ms brief red reminder */

#define DEFAULT_ADVERTISING_INTERVAL         640 /* 640 * 0.625 ms = 400 ms */
#define HOUSEKEEP_MS                200
#define STATUS_NOTIFY_MS            5000
#define IDLE_SHUTDOWN_SEC           600
#define LOWBAT_BLINK_MS             350
#define DEFAULT_DISCOVERABLE_MODE            GAP_ADTYPE_FLAGS_GENERAL
#define DEFAULT_DESIRED_MIN_CONN_INTERVAL    12
#define DEFAULT_DESIRED_MAX_CONN_INTERVAL    40
#define DEFAULT_DESIRED_SLAVE_LATENCY        0
#define DEFAULT_DESIRED_CONN_TIMEOUT         200

typedef struct
{
    uint16_t connHandle;
} peripheralConnItem_t;

static uint8_t Peripheral_TaskID = INVALID_TASK_ID;

/* ADV: flags + complete 128-bit service UUID (Chrome Web Bluetooth filter).
 * Name lives in the scan response because both would exceed 31 bytes.
 */
static uint8_t advertData[] = {
    0x02,
    GAP_ADTYPE_FLAGS,
    DEFAULT_DISCOVERABLE_MODE | GAP_ADTYPE_FLAGS_BREDR_NOT_SUPPORTED,

    0x11,
    GAP_ADTYPE_128BIT_COMPLETE,
    RGB_SERVICE_UUID128
};

static uint8_t scanRspData[] = {
    0x08,
    GAP_ADTYPE_LOCAL_NAME_COMPLETE,
    'F', 'i', 'r', 'e', 'f', 'l', 'y',

    0x02,
    GAP_ADTYPE_POWER_LEVEL,
    0
};

static uint8_t attDeviceName[GAP_DEVICE_NAME_LEN] = BLE_LOCAL_NAME;

static peripheralConnItem_t peripheralConnList;
static uint16_t peripheralMTU = ATT_MTU_SIZE;

static uint8_t g_mode = RGB_MODE_BREATH;
static uint8_t g_r = FIREFLY_GLOW_R;
static uint8_t g_g = FIREFLY_GLOW_G;
static uint8_t g_b = FIREFLY_GLOW_B;
static uint8_t g_brightness = FIREFLY_GLOW_BRIGHT;
static uint8_t g_breath_period_ds = FIREFLY_GLOW_PERIOD_DS;
static uint8_t g_breath_start = FIREFLY_GLOW_START;
static uint8_t g_breath_end = FIREFLY_GLOW_END;
static uint16_t g_breath_phase = 0;
static uint8_t g_power_on = TRUE;
static uint8_t g_selftest = 1;
static uint16_t g_anim = 0;
static uint8_t g_preset = 5; /* firefly glow */
static uint8_t g_glow_jitter = 3;

static uint8_t g_btn_stable = 1;
static uint8_t g_btn_raw_last = 1;
static uint8_t g_btn_debounce = 0;
static uint8_t g_btn_down = 0;
static uint16_t g_btn_ticks = 0;
static uint8_t g_btn_long_fired = 0;
static uint8_t g_btn_isp_fired = 0;
static uint8_t g_click_armed = 0;
static uint8_t g_click_wait = 0;
static uint8_t g_shutdown_busy = 0;
static signed short g_adc_rough = 0;
static uint8_t g_lowbat_hits = 0;
static uint8_t g_warn_hits = 0;
static uint8_t g_lowbat_warn = 0;
static uint8_t g_reset_reason = 0;
static uint32_t g_uptime_ms = 0;
static uint16_t g_idle_sec = 0;
static uint16_t g_house_ms = 0;
static int16_t g_vdd_mv = 3300;
static uint8_t g_sys_opcode = 0;

static void Peripheral_ProcessTMOSMsg(tmos_event_hdr_t *pMsg);
static void peripheralStateNotificationCB(gapRole_States_t newState, gapRoleEvent_t *pEvent);
static void rgbProfileChangeCB(uint8_t paramID, uint8_t *pValue, uint16_t len);
static void peripheralInitConnItem(peripheralConnItem_t *list);
static void applyLedFrame(void);
static void publishState(uint8_t notify);
static void cyclePreset(void);
static void toggleSoftPower(void);
static void enterIspFromButton(void);
static void enterDeepShutdown(void);
static uint8_t scale8(uint8_t v, uint8_t bri);
static void hsvToRgb(uint8_t h, uint8_t *r, uint8_t *g, uint8_t *b);

static gapRolesCBs_t Peripheral_PeripheralCBs = {
    peripheralStateNotificationCB,
    NULL,
    NULL
};

static gapBondCBs_t Peripheral_BondMgrCBs = {
    NULL,
    NULL,
    NULL
};

static rgbProfileCBs_t Peripheral_RgbProfileCBs = {
    rgbProfileChangeCB
};

static uint8_t scale8(uint8_t v, uint8_t bri)
{
    return (uint8_t)(((uint16_t)v * (uint16_t)bri) / 255);
}

static uint8_t gamma8(uint8_t v)
{
    return (uint8_t)(((uint16_t)v * (uint16_t)v) / 255);
}

static uint8_t clampBreathPeriod(uint8_t period_ds)
{
    if(period_ds < RGB_BREATH_PERIOD_MIN)
    {
        return RGB_BREATH_PERIOD_MIN;
    }
    if(period_ds > RGB_BREATH_PERIOD_MAX)
    {
        return RGB_BREATH_PERIOD_MAX;
    }
    return period_ds;
}

static uint16_t breathPeriodTicks(void)
{
    /* LED tick is 20 ms, and one period unit is 100 ms, so 5 ticks per unit. */
    return (uint16_t)g_breath_period_ds * 5u;
}

static uint8_t fireflyGlowActive(void)
{
    return (g_mode == RGB_MODE_BREATH) &&
           (g_r == FIREFLY_GLOW_R) &&
           (g_g == FIREFLY_GLOW_G) &&
           (g_b == FIREFLY_GLOW_B);
}

static uint8_t lerpLevel(uint8_t start, uint8_t end, uint16_t pos, uint16_t span)
{
    int16_t delta = (int16_t)end - (int16_t)start;
    int16_t level;

    if(span == 0u)
    {
        return start;
    }
    level = (int16_t)start + (int16_t)(((int32_t)delta * (int32_t)pos) / (int32_t)span);
    if(level < 0)
    {
        level = 0;
    }
    if(level > 255)
    {
        level = 255;
    }
    return (uint8_t)level;
}

static uint8_t fireflyEnvelope(void)
{
    uint16_t period = breathPeriodTicks();
    uint16_t phase = g_breath_phase;
    uint16_t rise;
    uint16_t hold;
    uint16_t fade;
    uint16_t rest;
    uint16_t t;
    uint16_t u;
    uint16_t eased;
    uint8_t level;

    if(period < 8u)
    {
        period = 8u;
    }
    if(phase >= period)
    {
        phase = 0;
    }

    /* Asymmetric firefly pulse: quick warm rise, linger, slow fade, dim rest. */
    rise = (uint16_t)((period * 18u) / 100u);
    hold = (uint16_t)((period * 24u) / 100u);
    fade = (uint16_t)((period * 36u) / 100u);
    if(rise < 2u) rise = 2u;
    if(hold < 2u) hold = 2u;
    if(fade < 2u) fade = 2u;
    if((uint16_t)(rise + hold + fade) >= period)
    {
        fade = (uint16_t)(period - rise - hold - 1u);
    }
    rest = (uint16_t)(period - rise - hold - fade);
    if(rest > 2u)
    {
        uint16_t slip = (uint16_t)(g_glow_jitter % 3u);
        if(hold > (uint16_t)(2u + slip))
        {
            hold = (uint16_t)(hold - slip);
            rest = (uint16_t)(rest + slip);
        }
    }

    t = phase;
    if(t < rise)
    {
        /* Ease-out rise: lights up promptly, then settles into the glow. */
        u = (uint16_t)((t * 255u) / rise);
        eased = (uint16_t)(255u - (((255u - u) * (255u - u)) / 255u));
        level = lerpLevel(g_breath_start, g_breath_end, eased, 255u);
    }
    else if(t < (uint16_t)(rise + hold))
    {
        uint8_t shimmer = ((t & 3u) == 0u) ? 0u : 5u;
        level = (g_breath_end > shimmer) ? (uint8_t)(g_breath_end - shimmer) : g_breath_end;
        if(level < g_breath_start)
        {
            level = g_breath_start;
        }
    }
    else if(t < (uint16_t)(rise + hold + fade))
    {
        /* Ease-in fade: the glow hangs, then slowly goes dim. */
        t = (uint16_t)(t - rise - hold);
        u = (uint16_t)((t * 255u) / fade);
        eased = (uint16_t)((u * u) / 255u);
        level = lerpLevel(g_breath_end, g_breath_start, eased, 255u);
    }
    else
    {
        level = g_breath_start;
    }
    return gamma8(level);
}

static uint8_t breathEnvelope(void)
{
    uint16_t period = breathPeriodTicks();
    uint16_t half = period / 2u;
    uint16_t phase = g_breath_phase;
    uint16_t pos;
    int16_t delta;
    int16_t level;

    if(fireflyGlowActive())
    {
        return fireflyEnvelope();
    }

    if(period < 2u)
    {
        period = 2u;
        half = 1u;
    }
    if(phase >= period)
    {
        phase = 0;
    }

    /* Triangle: start -> end over the first half, end -> start over the second.
     * Works for start <= end and start > end.
     */
    pos = (phase < half) ? phase : (uint16_t)(period - phase);
    if(half == 0u)
    {
        level = g_breath_start;
    }
    else
    {
        delta = (int16_t)g_breath_end - (int16_t)g_breath_start;
        level = (int16_t)g_breath_start + (int16_t)(((int32_t)delta * (int32_t)pos) / (int32_t)half);
    }
    if(level < 0)
    {
        level = 0;
    }
    if(level > 255)
    {
        level = 255;
    }
    return gamma8((uint8_t)level);
}

static void hsvToRgb(uint8_t h, uint8_t *r, uint8_t *g, uint8_t *b)
{
    uint8_t region = h / 43;
    uint8_t rem = (uint8_t)((h - (region * 43)) * 6);
    uint8_t p = 0;
    uint8_t q = (uint8_t)(255 - rem);
    uint8_t t = rem;

    switch(region)
    {
        case 0:
            *r = 255; *g = t; *b = p;
            break;
        case 1:
            *r = q; *g = 255; *b = p;
            break;
        case 2:
            *r = p; *g = 255; *b = t;
            break;
        case 3:
            *r = p; *g = q; *b = 255;
            break;
        case 4:
            *r = t; *g = p; *b = 255;
            break;
        default:
            *r = 255; *g = p; *b = q;
            break;
    }
}

static uint8_t ledOutputOff(void)
{
    return (!g_selftest) && ((!g_power_on) || (g_mode == RGB_MODE_OFF) || (g_brightness == 0));
}

static uint8_t lowBatWarnBlinkActive(void)
{
    if(!g_lowbat_warn || g_selftest || g_shutdown_busy)
    {
        return 0;
    }
    return ((g_anim % BATTERY_WARN_BLINK_PERIOD) < BATTERY_WARN_BLINK_TICKS);
}

uint8_t Firefly_AllowSleep(void)
{
    /* PWM needs TMR0. Sleep only after the LED output is fully off. */
    return ledOutputOff() && !Led_PwmRunning() && !g_shutdown_busy;
}

static void noteActivity(void)
{
    g_idle_sec = 0;
}

static void applyLedFrame(void)
{
    uint8_t r = 0, g = 0, b = 0;
    uint8_t bri = g_brightness;
    uint8_t wave;

    if(lowBatWarnBlinkActive())
    {
        /* Subtle charge-needed reminder: brief red pulse, then restore. */
        Led_ResumePwm();
        Led_SetDuty(72, 0, 0);
        return;
    }

    if(g_selftest || !g_power_on || (g_mode == RGB_MODE_OFF) || (bri == 0))
    {
        if(!g_selftest)
        {
            Led_StopPwm();
        }
        return;
    }

    Led_ResumePwm();

    switch(g_mode)
    {
        case RGB_MODE_SOLID:
            r = g_r; g = g_g; b = g_b;
            break;

        case RGB_MODE_BREATH:
            /* Envelope interpolates breath_start..breath_end, then gamma.
             * Overall brightness is applied after the color scale, same as other modes.
             */
            wave = breathEnvelope();
            r = scale8(g_r, wave);
            g = scale8(g_g, wave);
            b = scale8(g_b, wave);
            break;

        case RGB_MODE_RAINBOW:
            hsvToRgb((uint8_t)(g_anim & 0xFF), &r, &g, &b);
            break;

        case RGB_MODE_STROBE:
            if(((g_anim / 4) & 1) == 0)
            {
                r = g_r; g = g_g; b = g_b;
            }
            /* candle-like jitter on odd frames */
            if((g_anim & 3) == 1)
            {
                bri = (uint8_t)(bri - (bri / 5));
            }
            break;

        default:
            break;
    }

    Led_SetDuty(scale8(r, bri), scale8(g, bri), scale8(b, bri));
}

static void publishState(uint8_t notify)
{
    uint8_t pkt[RGB_PKT_LEN];

    pkt[0] = g_power_on ? g_mode : RGB_MODE_OFF;
    pkt[1] = g_r;
    pkt[2] = g_g;
    pkt[3] = g_b;
    pkt[4] = g_brightness;
    pkt[5] = g_breath_period_ds;
    pkt[6] = g_breath_start;
    pkt[7] = g_breath_end;
    RgbProfile_SetParameter(RGBPROFILE_CHAR_CTRL, RGB_PKT_LEN, pkt);

    if(notify && (peripheralConnList.connHandle != GAP_CONNHANDLE_INIT))
    {
        tmos_set_event(Peripheral_TaskID, SBP_NOTIFY_EVT);
    }
}

static void cyclePreset(void)
{
    g_power_on = TRUE;
    noteActivity();
    g_preset = (uint8_t)((g_preset + 1) % 7);

    switch(g_preset)
    {
        case 0: /* warm white */
            g_mode = RGB_MODE_SOLID; g_r = 255; g_g = 180; g_b = 90; g_brightness = 200;
            break;
        case 1:
            g_mode = RGB_MODE_SOLID; g_r = 255; g_g = 0; g_b = 0; g_brightness = 220;
            break;
        case 2:
            g_mode = RGB_MODE_SOLID; g_r = 0; g_g = 255; g_b = 0; g_brightness = 220;
            break;
        case 3:
            g_mode = RGB_MODE_SOLID; g_r = 0; g_g = 0; g_b = 255; g_brightness = 220;
            break;
        case 4:
            g_mode = RGB_MODE_RAINBOW; g_brightness = 200;
            break;
        case 5:
            g_mode = RGB_MODE_BREATH;
            g_r = FIREFLY_GLOW_R; g_g = FIREFLY_GLOW_G; g_b = FIREFLY_GLOW_B;
            g_brightness = FIREFLY_GLOW_BRIGHT;
            g_breath_period_ds = FIREFLY_GLOW_PERIOD_DS;
            g_breath_start = FIREFLY_GLOW_START;
            g_breath_end = FIREFLY_GLOW_END;
            g_breath_phase = 0;
            break;
        default:
            g_mode = RGB_MODE_OFF;
            break;
    }
    publishState(TRUE);
}

static void toggleSoftPower(void)
{
    g_power_on = !g_power_on;
    noteActivity();
    if(!g_power_on)
    {
        Led_StopPwm();
    }
    publishState(TRUE);
}

static void flashWhiteForIsp(void)
{
    uint8_t i;

    /* Stop the PWM IRQ so the white flashes stay solid. Active LOW. */
    PFIC_DisableIRQ(TMR0_IRQn);
    Led_AllOff();
    for(i = 0; i < 3; i++)
    {
        Watchdog_Feed();
        GPIOB_ResetBits(PIN_LED_ALL);
        mDelaymS(ISP_FLASH_MS);
        Watchdog_Feed();
        GPIOB_SetBits(PIN_LED_ALL);
        mDelaymS(ISP_FLASH_MS);
    }
    Led_AllOff();
}

static void enterIspFromButton(void)
{
    flashWhiteForIsp();
    Isp_EnterBootloader();
}

static void blinkShutdownFeedback(void)
{
    uint8_t i;

    Led_StopPwm();
    for(i = 0; i < 2; i++)
    {
        GPIOB_ResetBits(PIN_LED_R);
        mDelaymS(SHUTDOWN_BLINK_MS);
        GPIOB_SetBits(PIN_LED_ALL);
        mDelaymS(SHUTDOWN_BLINK_MS);
    }
    Led_AllOff();
}

static void waitButtonReleased(void)
{
    uint8_t stable = 0;

    while(stable < 3)
    {
        if(GPIOB_ReadPortPin(PIN_BUTTON))
        {
            stable++;
        }
        else
        {
            stable = 0;
        }
        Watchdog_Feed();
        mDelaymS(20);
    }
    Watchdog_Feed();
    mDelaymS(50);
}

static void enterDeepShutdown(void)
{
    g_shutdown_busy = 1;
    blinkShutdownFeedback();
    waitButtonReleased();
    Power_EnterDeepShutdown(peripheralConnList.connHandle);
}

/* Internal VBAT ADC, -12 dB: mV = (ADC / 512 - 3) * 1050.
 * The high-accuracy window starts at 2.9 V, so 3.05 V is inside it.
 * ME6211 holds VDD near 3.3 V until the LiPo falls through dropout.
 * Four readings two seconds apart must all sit at or below 3.05 V.
 * A normal 3.3 V rail stays above that even with Vref tolerance.
 * PowerMonitor cannot be used here: its highest trip point is 2.5 V.
 */
static int16_t readVddMilliVolt(void)
{
    int32_t adc;

    ADC_InterBATSampInit();
    adc = (int32_t)ADC_ExcutSingleConver() + g_adc_rough;
    ADC_DisablePower();
    if(adc < 0)
    {
        adc = 0;
    }
    if(adc > 4095)
    {
        adc = 4095;
    }
    return (int16_t)((adc * 1050) / 512 - 3150);
}

static uint8_t batteryStatusFromMv(int16_t mv)
{
    if(mv <= BATTERY_LOW_MV)
    {
        return 2;
    }
    if(g_lowbat_warn || (mv < BATTERY_WARN_MV))
    {
        return 1;
    }
    return 0;
}

static void fillStatusPacket(uint8_t *pkt)
{
    uint16_t mv = (g_vdd_mv < 0) ? 0 : (uint16_t)g_vdd_mv;
    uint32_t uptime = g_uptime_ms / 1000;
    uint16_t idle_left = 0;
    uint8_t flags = 0;

    if(ledOutputOff() && (peripheralConnList.connHandle == GAP_CONNHANDLE_INIT) &&
       (g_idle_sec < IDLE_SHUTDOWN_SEC))
    {
        idle_left = (uint16_t)(IDLE_SHUTDOWN_SEC - g_idle_sec);
    }

    flags |= 0x01; /* HAL_SLEEP compiled in, gated while the LED PWM runs */
    if(Watchdog_IsActive())
    {
        flags |= 0x02;
    }
    if(!ledOutputOff())
    {
        flags |= 0x04;
    }
    if(peripheralConnList.connHandle != GAP_CONNHANDLE_INIT)
    {
        flags |= 0x08;
    }
    if(idle_left)
    {
        flags |= 0x10;
    }
    if(Firefly_AllowSleep())
    {
        flags |= 0x20;
    }
    if(g_lowbat_warn)
    {
        flags |= STATUS_FLAG_LOWBAT_WARN;
    }

    pkt[0] = STATUS_PROTO_VER;
    pkt[1] = FW_VERSION_MAJOR;
    pkt[2] = FW_VERSION_MINOR;
    pkt[3] = FW_VERSION_PATCH;
    pkt[4] = (uint8_t)(mv & 0xFF);
    pkt[5] = (uint8_t)(mv >> 8);
    pkt[6] = batteryStatusFromMv(g_vdd_mv);
    pkt[7] = g_reset_reason;
    pkt[8] = (uint8_t)(uptime & 0xFF);
    pkt[9] = (uint8_t)((uptime >> 8) & 0xFF);
    pkt[10] = (uint8_t)((uptime >> 16) & 0xFF);
    pkt[11] = (uint8_t)((uptime >> 24) & 0xFF);
    pkt[12] = (uint8_t)(idle_left & 0xFF);
    pkt[13] = (uint8_t)(idle_left >> 8);
    pkt[14] = flags;
    pkt[15] = 0;
}

static void publishStatus(uint8_t notify)
{
    uint8_t pkt[STATUS_PKT_LEN];

    fillStatusPacket(pkt);
    RgbProfile_SetParameter(RGBPROFILE_CHAR_STATUS, STATUS_PKT_LEN, pkt);
    if(notify && (peripheralConnList.connHandle != GAP_CONNHANDLE_INIT))
    {
        tmos_set_event(Peripheral_TaskID, SBP_STATUS_EVT);
    }
}

static void blinkLowBatteryWarning(void)
{
    uint8_t i;

    Led_StopPwm();
    for(i = 0; i < 3; i++)
    {
        Watchdog_Feed();
        GPIOB_ResetBits(PIN_LED_R);
        mDelaymS(LOWBAT_BLINK_MS);
        Watchdog_Feed();
        GPIOB_SetBits(PIN_LED_ALL);
        mDelaymS(LOWBAT_BLINK_MS);
    }
    Led_AllOff();
}

static void pollLowBattery(void)
{
    int16_t mv;

    if(g_selftest || g_shutdown_busy)
    {
        return;
    }

    mv = readVddMilliVolt();
    if(mv >= 2000)
    {
        g_vdd_mv = mv;
    }
    publishStatus(TRUE);

    /* Early warning: VDD33 < 3.18 V for ~6 s, clear only after 3.23 V. */
    if(!g_lowbat_warn)
    {
        if((mv >= 2000) && (mv < BATTERY_WARN_MV))
        {
            if(g_warn_hits < BATTERY_WARN_HITS)
            {
                g_warn_hits++;
            }
            if(g_warn_hits >= BATTERY_WARN_HITS)
            {
                g_lowbat_warn = 1;
            }
        }
        else
        {
            g_warn_hits = 0;
        }
    }
    else if(mv >= BATTERY_WARN_CLEAR_MV)
    {
        g_lowbat_warn = 0;
        g_warn_hits = 0;
    }

    if(mv < 2000 || mv > BATTERY_LOW_MV)
    {
        g_lowbat_hits = 0;
        return;
    }

    if(g_lowbat_hits < BATTERY_LOW_HITS)
    {
        g_lowbat_hits++;
    }
    if(g_lowbat_hits >= BATTERY_LOW_HITS)
    {
        g_shutdown_busy = 1;
        blinkLowBatteryWarning();
        Power_EnterDeepShutdown(peripheralConnList.connHandle);
    }
}

static void pollIdleShutdown(void)
{
    if(g_selftest || g_shutdown_busy)
    {
        return;
    }
    if(!ledOutputOff() || (peripheralConnList.connHandle != GAP_CONNHANDLE_INIT))
    {
        g_idle_sec = 0;
        return;
    }
    if(g_idle_sec < IDLE_SHUTDOWN_SEC)
    {
        g_idle_sec++;
    }
    if(g_idle_sec >= IDLE_SHUTDOWN_SEC)
    {
        g_shutdown_busy = 1;
        Power_EnterDeepShutdown(peripheralConnList.connHandle);
    }
}

static void runSystemCommand(void)
{
    uint8_t opcode = g_sys_opcode;
    g_sys_opcode = 0;

    if(opcode == SYS_CMD_STATUS)
    {
        g_vdd_mv = readVddMilliVolt();
        publishStatus(TRUE);
        return;
    }
    if(opcode == SYS_CMD_SHUTDOWN)
    {
        g_shutdown_busy = 1;
        blinkShutdownFeedback();
        Power_EnterDeepShutdown(peripheralConnList.connHandle);
        return;
    }
    if(opcode == SYS_CMD_ISP)
    {
        flashWhiteForIsp();
        if(peripheralConnList.connHandle != GAP_CONNHANDLE_INIT)
        {
            GAPRole_TerminateLink(peripheralConnList.connHandle);
            Watchdog_Feed();
            mDelaymS(30);
        }
        Isp_EnterBootloader();
    }
}

static void pollButton(void)
{
    uint8_t raw = GPIOB_ReadPortPin(PIN_BUTTON) ? 1 : 0;

    if(g_shutdown_busy)
    {
        return;
    }

    if(raw != g_btn_raw_last)
    {
        g_btn_raw_last = raw;
        g_btn_debounce = 0;
        return;
    }
    if(g_btn_debounce < BUTTON_DEBOUNCE_TICKS)
    {
        g_btn_debounce++;
        return;
    }
    if(raw == g_btn_stable)
    {
        if(g_btn_down)
        {
            noteActivity();
            if(g_btn_ticks < 0xFFFF)
            {
                g_btn_ticks++;
            }
            if(!g_btn_long_fired && (g_btn_ticks >= LONG_PRESS_TICKS))
            {
                g_btn_long_fired = 1;
                g_click_armed = 0;
                g_click_wait = 0;
                toggleSoftPower();
            }
            if(!g_btn_isp_fired && (g_btn_ticks >= ISP_HOLD_TICKS))
            {
                g_btn_isp_fired = 1;
                g_click_armed = 0;
                enterIspFromButton();
            }
        }
        else if(g_click_armed)
        {
            if(g_click_wait < 0xFF)
            {
                g_click_wait++;
            }
            if(g_click_wait >= DOUBLE_CLICK_TICKS)
            {
                g_click_armed = 0;
                g_click_wait = 0;
                cyclePreset();
            }
        }
        return;
    }

    g_btn_stable = raw;
    if(raw == 0)
    {
        noteActivity();
        g_btn_down = 1;
        g_btn_ticks = 0;
        g_btn_long_fired = 0;
        g_btn_isp_fired = 0;
    }
    else
    {
        if(g_btn_down && !g_btn_long_fired && (g_btn_ticks >= BUTTON_DEBOUNCE_TICKS))
        {
            if(g_click_armed && (g_click_wait < DOUBLE_CLICK_TICKS))
            {
                g_click_armed = 0;
                g_click_wait = 0;
                enterDeepShutdown();
            }
            else
            {
                g_click_armed = 1;
                g_click_wait = 0;
            }
        }
        g_btn_down = 0;
        g_btn_ticks = 0;
    }
}

static void runSelfTest(void)
{
    switch(g_selftest)
    {
        case 1:
            Led_ResumePwm();
            Led_SetDuty(255, 0, 0);
            g_selftest = 2;
            tmos_start_task(Peripheral_TaskID, SBP_SELFTEST_EVT, MS1_TO_SYSTEM_TIME(SELFTEST_STEP_MS));
            break;
        case 2:
            Led_SetDuty(0, 255, 0);
            g_selftest = 3;
            tmos_start_task(Peripheral_TaskID, SBP_SELFTEST_EVT, MS1_TO_SYSTEM_TIME(SELFTEST_STEP_MS));
            break;
        case 3:
            Led_SetDuty(0, 0, 255);
            g_selftest = 4;
            tmos_start_task(Peripheral_TaskID, SBP_SELFTEST_EVT, MS1_TO_SYSTEM_TIME(SELFTEST_STEP_MS));
            break;
        default:
            g_selftest = 0;
            Led_AllOff();
            applyLedFrame();
            break;
    }
}

void Peripheral_Init(void)
{
    Peripheral_TaskID = TMOS_ProcessEventRegister(Peripheral_ProcessEvent);

    {
        uint8_t initial_advertising_enable = TRUE;
        uint16_t desired_min_interval = DEFAULT_DESIRED_MIN_CONN_INTERVAL;
        uint16_t desired_max_interval = DEFAULT_DESIRED_MAX_CONN_INTERVAL;

        GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED, sizeof(uint8_t), &initial_advertising_enable);
        GAPRole_SetParameter(GAPROLE_SCAN_RSP_DATA, sizeof(scanRspData), scanRspData);
        GAPRole_SetParameter(GAPROLE_ADVERT_DATA, sizeof(advertData), advertData);
        GAPRole_SetParameter(GAPROLE_MIN_CONN_INTERVAL, sizeof(uint16_t), &desired_min_interval);
        GAPRole_SetParameter(GAPROLE_MAX_CONN_INTERVAL, sizeof(uint16_t), &desired_max_interval);
    }

    {
        uint16_t advInt = DEFAULT_ADVERTISING_INTERVAL;
        GAP_SetParamValue(TGAP_DISC_ADV_INT_MIN, advInt);
        GAP_SetParamValue(TGAP_DISC_ADV_INT_MAX, advInt);
        GAP_SetParamValue(TGAP_ADV_SCAN_REQ_NOTIFY, ENABLE);
    }

    {
        uint32_t passkey = 0;
        uint8_t pairMode = GAPBOND_PAIRING_MODE_NO_PAIRING;
        uint8_t mitm = FALSE;
        uint8_t bonding = FALSE;
        uint8_t ioCap = GAPBOND_IO_CAP_NO_INPUT_NO_OUTPUT;
        GAPBondMgr_SetParameter(GAPBOND_PERI_DEFAULT_PASSCODE, sizeof(uint32_t), &passkey);
        GAPBondMgr_SetParameter(GAPBOND_PERI_PAIRING_MODE, sizeof(uint8_t), &pairMode);
        GAPBondMgr_SetParameter(GAPBOND_PERI_MITM_PROTECTION, sizeof(uint8_t), &mitm);
        GAPBondMgr_SetParameter(GAPBOND_PERI_IO_CAPABILITIES, sizeof(uint8_t), &ioCap);
        GAPBondMgr_SetParameter(GAPBOND_PERI_BONDING_ENABLED, sizeof(uint8_t), &bonding);
    }

    GGS_AddService(GATT_ALL_SERVICES);
    GATTServApp_AddService(GATT_ALL_SERVICES);
    RgbProfile_AddService(RGBPROFILE_SERVICE);

    GGS_SetParameter(GGS_DEVICE_NAME_ATT, GAP_DEVICE_NAME_LEN, attDeviceName);
    g_reset_reason = (uint8_t)(R8_RESET_STATUS & RB_RESET_FLAG);
    publishState(FALSE);
    publishStatus(FALSE);
    peripheralInitConnItem(&peripheralConnList);
    RgbProfile_RegisterAppCBs(&Peripheral_RgbProfileCBs);

    GPIOB_ModeCfg(PIN_BUTTON, GPIO_ModeIN_PU);

    tmos_set_event(Peripheral_TaskID, SBP_START_DEVICE_EVT);
    tmos_start_task(Peripheral_TaskID, SBP_SELFTEST_EVT, MS1_TO_SYSTEM_TIME(20));
    tmos_start_task(Peripheral_TaskID, SBP_LED_TICK_EVT, MS1_TO_SYSTEM_TIME(LED_TICK_MS));
    tmos_start_task(Peripheral_TaskID, SBP_BUTTON_EVT, MS1_TO_SYSTEM_TIME(BUTTON_TICK_MS));

    ADC_InterBATSampInit();
    g_adc_rough = ADC_DataCalib_Rough();
    ADC_DisablePower();
    g_vdd_mv = readVddMilliVolt();
    publishStatus(FALSE);
    tmos_start_task(Peripheral_TaskID, SBP_BATTERY_EVT, MS1_TO_SYSTEM_TIME(BATTERY_TICK_MS));
    tmos_start_task(Peripheral_TaskID, SBP_HOUSEKEEP_EVT, MS1_TO_SYSTEM_TIME(HOUSEKEEP_MS));
    tmos_start_task(Peripheral_TaskID, SBP_STATUS_EVT, MS1_TO_SYSTEM_TIME(STATUS_NOTIFY_MS));
}

static void peripheralInitConnItem(peripheralConnItem_t *list)
{
    list->connHandle = GAP_CONNHANDLE_INIT;
}

uint16_t Peripheral_ProcessEvent(uint8_t task_id, uint16_t events)
{
    (void)task_id;

    if(events & SYS_EVENT_MSG)
    {
        uint8_t *pMsg;
        if((pMsg = tmos_msg_receive(Peripheral_TaskID)) != NULL)
        {
            Peripheral_ProcessTMOSMsg((tmos_event_hdr_t *)pMsg);
            tmos_msg_deallocate(pMsg);
        }
        return (events ^ SYS_EVENT_MSG);
    }

    if(events & SBP_START_DEVICE_EVT)
    {
        GAPRole_PeripheralStartDevice(Peripheral_TaskID, &Peripheral_BondMgrCBs, &Peripheral_PeripheralCBs);
        return (events ^ SBP_START_DEVICE_EVT);
    }

    if(events & SBP_SELFTEST_EVT)
    {
        runSelfTest();
        return (events ^ SBP_SELFTEST_EVT);
    }

    if(events & SBP_LED_TICK_EVT)
    {
        tmos_start_task(Peripheral_TaskID, SBP_LED_TICK_EVT, MS1_TO_SYSTEM_TIME(LED_TICK_MS));
        g_anim++;
        g_breath_phase++;
        if(g_breath_phase >= breathPeriodTicks())
        {
            g_breath_phase = 0;
            g_glow_jitter = (uint8_t)((g_glow_jitter * 17u + 29u) & 7u);
        }
        applyLedFrame();
        return (events ^ SBP_LED_TICK_EVT);
    }

    if(events & SBP_BUTTON_EVT)
    {
        tmos_start_task(Peripheral_TaskID, SBP_BUTTON_EVT, MS1_TO_SYSTEM_TIME(BUTTON_TICK_MS));
        if(!g_selftest)
        {
            pollButton();
        }
        return (events ^ SBP_BUTTON_EVT);
    }

    if(events & SBP_NOTIFY_EVT)
    {
        attHandleValueNoti_t noti;
        uint8_t pkt[RGB_PKT_LEN];

        if(peripheralConnList.connHandle != GAP_CONNHANDLE_INIT)
        {
            RgbProfile_GetParameter(RGBPROFILE_CHAR_CTRL, pkt);
            noti.len = RGB_PKT_LEN;
            noti.pValue = GATT_bm_alloc(peripheralConnList.connHandle, ATT_HANDLE_VALUE_NOTI, noti.len, NULL, 0);
            if(noti.pValue)
            {
                tmos_memcpy(noti.pValue, pkt, noti.len);
                if(RgbProfile_Notify(peripheralConnList.connHandle, &noti) != SUCCESS)
                {
                    GATT_bm_free((gattMsg_t *)&noti, ATT_HANDLE_VALUE_NOTI);
                }
            }
        }
        return (events ^ SBP_NOTIFY_EVT);
    }

    if(events & SBP_BATTERY_EVT)
    {
        tmos_start_task(Peripheral_TaskID, SBP_BATTERY_EVT, MS1_TO_SYSTEM_TIME(BATTERY_TICK_MS));
        pollLowBattery();
        return (events ^ SBP_BATTERY_EVT);
    }

    if(events & SBP_HOUSEKEEP_EVT)
    {
        tmos_start_task(Peripheral_TaskID, SBP_HOUSEKEEP_EVT, MS1_TO_SYSTEM_TIME(HOUSEKEEP_MS));
        Watchdog_Feed();
        g_uptime_ms += HOUSEKEEP_MS;
        g_house_ms = (uint16_t)(g_house_ms + HOUSEKEEP_MS);
        if(g_house_ms >= 1000)
        {
            g_house_ms = (uint16_t)(g_house_ms - 1000);
            pollIdleShutdown();
        }
        return (events ^ SBP_HOUSEKEEP_EVT);
    }

    if(events & SBP_STATUS_EVT)
    {
        attHandleValueNoti_t noti;
        uint8_t pkt[STATUS_PKT_LEN];

        tmos_start_task(Peripheral_TaskID, SBP_STATUS_EVT, MS1_TO_SYSTEM_TIME(STATUS_NOTIFY_MS));
        if(peripheralConnList.connHandle != GAP_CONNHANDLE_INIT)
        {
            fillStatusPacket(pkt);
            RgbProfile_SetParameter(RGBPROFILE_CHAR_STATUS, STATUS_PKT_LEN, pkt);
            noti.len = STATUS_PKT_LEN;
            noti.pValue = GATT_bm_alloc(peripheralConnList.connHandle, ATT_HANDLE_VALUE_NOTI, noti.len, NULL, 0);
            if(noti.pValue)
            {
                tmos_memcpy(noti.pValue, pkt, noti.len);
                if(RgbProfile_NotifyStatus(peripheralConnList.connHandle, &noti) != SUCCESS)
                {
                    GATT_bm_free((gattMsg_t *)&noti, ATT_HANDLE_VALUE_NOTI);
                }
            }
        }
        return (events ^ SBP_STATUS_EVT);
    }

    if(events & SBP_SYS_CMD_EVT)
    {
        runSystemCommand();
        return (events ^ SBP_SYS_CMD_EVT);
    }

    return 0;
}

static void Peripheral_ProcessTMOSMsg(tmos_event_hdr_t *pMsg)
{
    switch(pMsg->event)
    {
        case GATT_MSG_EVENT:
        {
            gattMsgEvent_t *pMsgEvent = (gattMsgEvent_t *)pMsg;
            if(pMsgEvent->method == ATT_MTU_UPDATED_EVENT)
            {
                peripheralMTU = pMsgEvent->msg.mtuEvt.MTU;
            }
            break;
        }
        default:
            break;
    }
}

static void peripheralStateNotificationCB(gapRole_States_t newState, gapRoleEvent_t *pEvent)
{
    switch(newState & GAPROLE_STATE_ADV_MASK)
    {
        case GAPROLE_STARTED:
        {
            uint8_t ownAddr[6];
            GAPRole_GetParameter(GAPROLE_BD_ADDR, ownAddr);
            GAP_ConfigDeviceAddr(ADDRTYPE_STATIC, ownAddr);
            break;
        }

        case GAPROLE_ADVERTISING:
            if(pEvent->gap.opcode == GAP_LINK_TERMINATED_EVENT)
            {
                peripheralConnList.connHandle = GAP_CONNHANDLE_INIT;
                peripheralMTU = ATT_MTU_SIZE;
            }
            break;

        case GAPROLE_CONNECTED:
            if(pEvent->gap.opcode == GAP_LINK_ESTABLISHED_EVENT)
            {
                gapEstLinkReqEvent_t *event = (gapEstLinkReqEvent_t *)pEvent;
                peripheralConnList.connHandle = event->connectionHandle;
                peripheralMTU = ATT_MTU_SIZE;
                noteActivity();
                publishState(TRUE);
                publishStatus(TRUE);
            }
            break;

        case GAPROLE_WAITING:
            if((pEvent->gap.opcode == GAP_LINK_TERMINATED_EVENT) ||
               (pEvent->gap.opcode == GAP_END_DISCOVERABLE_DONE_EVENT))
            {
                peripheralConnList.connHandle = GAP_CONNHANDLE_INIT;
                {
                    uint8_t advertising_enable = TRUE;
                    GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED, sizeof(uint8_t), &advertising_enable);
                }
            }
            break;

        default:
            break;
    }
}

static void rgbProfileChangeCB(uint8_t paramID, uint8_t *pValue, uint16_t len)
{
    if(paramID == RGBPROFILE_CHAR_COMMAND)
    {
        if((len >= SYS_CMD_LEN) && (pValue[0] == SYS_CMD_MAGIC0) && (pValue[1] == SYS_CMD_MAGIC1))
        {
            g_sys_opcode = pValue[2];
            tmos_set_event(Peripheral_TaskID, SBP_SYS_CMD_EVT);
        }
        return;
    }

    if((paramID != RGBPROFILE_CHAR_CTRL) ||
       ((len != RGB_PKT_LEN) && (len != RGB_PKT_LEN_LEGACY)))
    {
        return;
    }

    noteActivity();

    g_mode = pValue[0];
    g_r = pValue[1];
    g_g = pValue[2];
    g_b = pValue[3];
    g_brightness = pValue[4];
    if(len >= RGB_PKT_LEN)
    {
        g_breath_period_ds = clampBreathPeriod(pValue[5]);
        g_breath_start = pValue[6];
        g_breath_end = pValue[7];
        if(g_breath_phase >= breathPeriodTicks())
        {
            g_breath_phase = 0;
        }
    }
    g_power_on = (g_mode != RGB_MODE_OFF);
    g_selftest = 0;
    publishState(TRUE);
}
