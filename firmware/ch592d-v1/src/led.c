#include "board.h"
#include "led.h"

/* 8-bit software PWM. PB12/PB13 have no hardware PWM; PB14 does (PWM10),
 * but all three channels share one timer so brightness stays matched.
 * Tick = 32 kHz, period = 256 ticks => ~125 Hz, 0-255 duty.
 */
static volatile uint8_t s_duty_r;
static volatile uint8_t s_duty_g;
static volatile uint8_t s_duty_b;
static volatile uint8_t s_pwm_cnt;
static uint8_t s_pwm_running;

void Led_SetDuty(uint8_t r, uint8_t g, uint8_t b)
{
    s_duty_r = r;
    s_duty_g = g;
    s_duty_b = b;
}

void Led_AllOff(void)
{
    Led_SetDuty(0, 0, 0);
    GPIOB_SetBits(PIN_LED_ALL);
}

void Led_StopPwm(void)
{
    PFIC_DisableIRQ(TMR0_IRQn);
    TMR0_ITCfg(DISABLE, TMR0_3_IT_CYC_END);
    TMR0_Disable();
    s_pwm_running = 0;
    Led_AllOff();
}

void Led_ResumePwm(void)
{
    if(s_pwm_running)
    {
        return;
    }
    TMR0_TimerInit(FREQ_SYS / 32000);
    TMR0_ITCfg(ENABLE, TMR0_3_IT_CYC_END);
    PFIC_EnableIRQ(TMR0_IRQn);
    s_pwm_running = 1;
}

uint8_t Led_PwmRunning(void)
{
    return s_pwm_running;
}

void Led_Init(void)
{
    /* Free PB14/PB15 from SWD when ISP left CFG_DEBUG_EN=1.
     * RB_DEBUG_EN=1 disables the debug interface at runtime.
     */
    R16_PIN_ALTERNATE |= RB_DEBUG_EN;

    GPIOB_SetBits(PIN_LED_ALL);
    GPIOB_ModeCfg(PIN_LED_ALL, GPIO_ModeOut_PP_20mA);
    Led_AllOff();

    s_pwm_running = 0;
    Led_ResumePwm();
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

        if(cnt < s_duty_r)
        {
            GPIOB_ResetBits(PIN_LED_R);
        }
        else
        {
            GPIOB_SetBits(PIN_LED_R);
        }

        if(cnt < s_duty_g)
        {
            GPIOB_ResetBits(PIN_LED_G);
        }
        else
        {
            GPIOB_SetBits(PIN_LED_G);
        }

        if(cnt < s_duty_b)
        {
            GPIOB_ResetBits(PIN_LED_B);
        }
        else
        {
            GPIOB_SetBits(PIN_LED_B);
        }
    }
}
