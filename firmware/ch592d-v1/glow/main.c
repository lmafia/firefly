#include "CH59x_common.h"

/* Standalone firefly glow, no BLE.
 * Common-anode, active LOW:
 *   RED PB14, GREEN PB13, BLUE PB12.
 * Warm yellow-green tuned for XL-1615RGBC-RF: R=190, G=255, B=28.
 */
#define PIN_LED_R     GPIO_Pin_14
#define PIN_LED_G     GPIO_Pin_13
#define PIN_LED_B     GPIO_Pin_12
#define PIN_LED_ALL   (PIN_LED_R | PIN_LED_G | PIN_LED_B)

#define GLOW_R        190
#define GLOW_G        255
#define GLOW_B        28
#define GLOW_START    4
#define GLOW_END      255

#define GLOW_STEPS    180  /* 180 * 20 ms = 3.6 s per pulse */
#define GLOW_TICK_MS  20

static volatile uint8_t s_duty_r;
static volatile uint8_t s_duty_g;
static volatile uint8_t s_duty_b;
static volatile uint8_t s_pwm_cnt;

static uint8_t scale8(uint8_t v, uint8_t bri)
{
    return (uint8_t)(((uint16_t)v * (uint16_t)bri) / 255);
}

static uint8_t gamma8(uint8_t v)
{
    return (uint8_t)(((uint16_t)v * (uint16_t)v) / 255);
}

static uint8_t lerpLevel(uint8_t start, uint8_t end, uint16_t pos, uint16_t span)
{
    int16_t delta = (int16_t)end - (int16_t)start;
    int16_t level;

    if(span == 0)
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

static uint8_t fireflyLevel(uint16_t phase, uint8_t jitter)
{
    uint16_t rise = (GLOW_STEPS * 18) / 100;
    uint16_t hold = (GLOW_STEPS * 24) / 100;
    uint16_t fade = (GLOW_STEPS * 36) / 100;
    uint16_t rest;
    uint16_t t = phase;
    uint16_t u;
    uint16_t eased;
    uint8_t level;

    if(rise < 2) rise = 2;
    if(hold < 2) hold = 2;
    if(fade < 2) fade = 2;
    rest = (uint16_t)(GLOW_STEPS - rise - hold - fade);
    if(rest > 2)
    {
        uint16_t slip = (uint16_t)(jitter % 3);
        if(hold > (uint16_t)(2 + slip))
        {
            hold = (uint16_t)(hold - slip);
        }
    }

    if(t < rise)
    {
        u = (uint16_t)((t * 255) / rise);
        eased = (uint16_t)(255 - (((255 - u) * (255 - u)) / 255));
        level = lerpLevel(GLOW_START, GLOW_END, eased, 255);
    }
    else if(t < (uint16_t)(rise + hold))
    {
        uint8_t shimmer = ((t & 3) == 0) ? 0 : 5;
        level = (uint8_t)(GLOW_END - shimmer);
    }
    else if(t < (uint16_t)(rise + hold + fade))
    {
        t = (uint16_t)(t - rise - hold);
        u = (uint16_t)((t * 255) / fade);
        eased = (uint16_t)((u * u) / 255);
        level = lerpLevel(GLOW_END, GLOW_START, eased, 255);
    }
    else
    {
        level = GLOW_START;
    }
    return gamma8(level);
}

static void led_set(uint8_t r, uint8_t g, uint8_t b)
{
    s_duty_r = r;
    s_duty_g = g;
    s_duty_b = b;
}

static void use_internal_32k(void)
{
    sys_safe_access_enable();
    R8_CK32K_CONFIG &= ~(RB_CLK_OSC32K_XT | RB_CLK_XT32K_PON);
    sys_safe_access_disable();
    sys_safe_access_enable();
    R8_CK32K_CONFIG |= RB_CLK_INT32K_PON;
    sys_safe_access_disable();
}

__INTERRUPT
__HIGH_CODE
void TMR0_IRQHandler(void)
{
    if(TMR0_GetITFlag(TMR0_3_IT_CYC_END))
    {
        uint8_t cnt;

        TMR0_ClearITFlag(TMR0_3_IT_CYC_END);
        cnt = ++s_pwm_cnt;

        if(cnt < s_duty_r) GPIOB_ResetBits(PIN_LED_R); else GPIOB_SetBits(PIN_LED_R);
        if(cnt < s_duty_g) GPIOB_ResetBits(PIN_LED_G); else GPIOB_SetBits(PIN_LED_G);
        if(cnt < s_duty_b) GPIOB_ResetBits(PIN_LED_B); else GPIOB_SetBits(PIN_LED_B);
    }
}

int main(void)
{
    uint16_t phase = 0;
    uint8_t jitter = 3;

    /* No DC-DC inductor on this board: stay in LDO mode. */
    PWR_DCDCCfg(DISABLE);
    SetSysClock(CLK_SOURCE_PLL_60MHz);
    use_internal_32k();

    /* PB14 is SWD TIO while CFG_DEBUG_EN=1. Free it for the red LED. */
    R16_PIN_ALTERNATE |= RB_DEBUG_EN;

    GPIOB_SetBits(PIN_LED_ALL);
    GPIOB_ModeCfg(PIN_LED_ALL, GPIO_ModeOut_PP_20mA);
    led_set(0, 0, 0);

    TMR0_TimerInit(FREQ_SYS / 32000);
    TMR0_ITCfg(ENABLE, TMR0_3_IT_CYC_END);
    PFIC_EnableIRQ(TMR0_IRQn);

    /* Short RGB blink so Kyle can confirm pin mapping before the firefly glow. */
    led_set(255, 0, 0); DelayMs(200);
    led_set(0, 255, 0); DelayMs(200);
    led_set(0, 0, 255); DelayMs(200);
    led_set(0, 0, 0);

    while(1)
    {
        uint8_t wave = fireflyLevel(phase, jitter);

        led_set(scale8(GLOW_R, wave), scale8(GLOW_G, wave), scale8(GLOW_B, wave));

        phase++;
        if(phase >= GLOW_STEPS)
        {
            phase = 0;
            jitter = (uint8_t)((jitter * 17 + 29) & 7);
        }
        DelayMs(GLOW_TICK_MS);
    }
}
