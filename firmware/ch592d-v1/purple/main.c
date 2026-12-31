#include "CH59x_common.h"

/* Standalone purple breathing, no BLE.
 * Common-anode, active LOW:
 *   RED PB14, GREEN PB13 (kept OFF/HIGH), BLUE PB12.
 * Red uses 120 ohm and blue 220 ohm, so red duty is held a bit lower.
 */
#define PIN_LED_R     GPIO_Pin_14
#define PIN_LED_G     GPIO_Pin_13
#define PIN_LED_B     GPIO_Pin_12
#define PIN_LED_ALL   (PIN_LED_R | PIN_LED_G | PIN_LED_B)

#define PURPLE_R      160
#define PURPLE_G      0
#define PURPLE_B      255

#define BREATH_STEPS  140  /* 140 * 20 ms = 2.8 s per breath */
#define BREATH_TICK_MS 20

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
    uint8_t phase = 0;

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

    /* Short RGB blink so Kyle can confirm pin mapping before purple breath. */
    led_set(255, 0, 0); DelayMs(200);
    led_set(0, 255, 0); DelayMs(200);
    led_set(0, 0, 255); DelayMs(200);
    led_set(0, 0, 0);

    while(1)
    {
        uint8_t tri = (phase < (BREATH_STEPS / 2)) ? phase : (uint8_t)(BREATH_STEPS - phase);
        uint8_t linear = (uint8_t)(12 + ((uint16_t)tri * 243) / (BREATH_STEPS / 2));
        uint8_t wave = gamma8(linear);

        led_set(scale8(PURPLE_R, wave), PURPLE_G, scale8(PURPLE_B, wave));

        phase++;
        if(phase >= BREATH_STEPS)
        {
            phase = 0;
        }
        DelayMs(BREATH_TICK_MS);
    }
}
