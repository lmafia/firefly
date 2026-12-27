#include "CONFIG.h"
#include "board.h"
#include "led.h"
#include "shutdown.h"
#include "watchdog.h"

/* CH592D QFN20 GPIO that exist on this package:
 *   PA10/PA11  32 MHz crystal
 *   PA12-PA15  unused
 *   PB10/PB11  USB D-/D+
 *   PB12/PB13/PB14  RGB cathodes, active LOW, common anode on 3V3
 *   PB15  SW1 and the default BOOT pin, active LOW
 *
 * Official EVT PM example pulls every pin down before LowPower_Shutdown().
 * That is safe on the evaluation board. On this board a pull-down on
 * PB12/PB13/PB14 lights the common-anode LEDs and draws milliamps, so those
 * three pins are held at 3V3 instead.
 *
 * Wake polarity:
 *   R8_SLP_WAKE_CTRL reset leaves RB_GPIO_WAKE_MODE=0, which is LEVEL wake.
 *   GPIOB_ITModeCfg(RiseEdge) sets the pin polarity HIGH. PB15 is high while
 *   SW1 is released, so a level wake is already true and the chip leaves
 *   shutdown immediately. LowPower_Shutdown() then software-resets, the app
 *   boots again, and BLE plus the purple breath run until the battery is empty.
 *   Rising-edge wake is required because PB15 is also BOOT: a falling-edge
 *   wake leaves the pin low, and the power-on-class reset samples BOOT and
 *   stays in USB ISP. Edge mode must be selected explicitly:
 *     RB_GPIO_WAKE_MODE=1 and RB_SLP_GPIO_EDGE_MODE=0  => rising edge only.
 */

#define PIN_USB            (GPIO_Pin_10 | GPIO_Pin_11)
#define PIN_UNUSED_PA      (GPIO_Pin_12 | GPIO_Pin_13 | GPIO_Pin_14 | GPIO_Pin_15)
#define PIN_CRYSTAL        (GPIO_Pin_10 | GPIO_Pin_11)

/* SDK header has no RB_SLP_ALL_WAKE. These are the four wake-source bits. */
#define WAKE_SOURCES_ALL   (RB_SLP_USB_WAKE | RB_SLP_RTC_WAKE | RB_SLP_GPIO_WAKE | RB_SLP_BAT_WAKE)

static void shutdown_disable_wake_sources(void)
{
    /* Clear USB, RTC, GPIO and BAT first. BAT wake is enabled out of reset. */
    PWR_PeriphWakeUpCfg(DISABLE, WAKE_SOURCES_ALL | RB_GPIO_WAKE_MODE | RB_WAKE_EV_MODE, Long_Delay);
    PWR_PeriphWakeUpCfg(DISABLE, RB_SLP_EDGE_WAKE, Long_Delay);

    sys_safe_access_enable();
    R8_RTC_MODE_CTRL &= (uint8_t)~RB_RTC_TRIG_EN;
    sys_safe_access_disable();
    PFIC_DisableIRQ(RTC_IRQn);
    PFIC_ClearPendingIRQ(RTC_IRQn);
}

static void shutdown_clear_gpio_irqs(void)
{
    R16_PA_INT_EN = 0;
    R16_PB_INT_EN = 0;
    R16_PA_INT_IF = 0xFFFF;
    R16_PB_INT_IF = 0xFFFF;
    PFIC_DisableIRQ(GPIO_A_IRQn);
    PFIC_DisableIRQ(GPIO_B_IRQn);
    PFIC_ClearPendingIRQ(GPIO_A_IRQn);
    PFIC_ClearPendingIRQ(GPIO_B_IRQn);
}

static void shutdown_stop_radios_and_clocks(void)
{
    PFIC_DisableIRQ(TMR0_IRQn);
    PFIC_DisableIRQ(BLEB_IRQn);
    PFIC_DisableIRQ(BLEL_IRQn);
    PFIC_DisableIRQ(USB_IRQn);
    PFIC_DisableIRQ(SysTick_IRQn);
    PFIC_ClearPendingIRQ(TMR0_IRQn);
    PFIC_ClearPendingIRQ(BLEB_IRQn);
    PFIC_ClearPendingIRQ(BLEL_IRQn);
    PFIC_ClearPendingIRQ(USB_IRQn);
    PFIC_ClearPendingIRQ(SysTick_IRQn);
    SysTick->CTLR = 0;

    TMR0_ITCfg(DISABLE, TMR0_3_IT_CYC_END);
    TMR0_Disable();

    ADC_DisablePower();
    ADC_DisableTSPower();
    R8_TKEY_CFG &= (uint8_t)~RB_TKEY_PWR_ON;

    R8_USB_INT_EN = 0;
    R8_USB_INT_FG = 0xFF;
    USB_Disable();
    USB_DisablePin();
    /* Drop the USB device pull-up and the port pulldowns, then leave the
     * pads as ordinary GPIO. R32_USB_CONTROL=0 already clears RB_UC_DEV_PU_EN.
     */
    R8_UDEV_CTRL = RB_UD_PD_DIS;

    PowerMonitor(DISABLE, LPLevel_2V5);

    PWR_PeriphClkCfg(DISABLE, BIT_SLP_CLK_TMR0 | BIT_SLP_CLK_TMR1 | BIT_SLP_CLK_TMR2 |
                                  BIT_SLP_CLK_TMR3 | BIT_SLP_CLK_UART0 | BIT_SLP_CLK_UART1 |
                                  BIT_SLP_CLK_UART2 | BIT_SLP_CLK_UART3 | BIT_SLP_CLK_SPI0 |
                                  BIT_SLP_CLK_PWMX | BIT_SLP_CLK_USB | BIT_SLP_CLK_BLE);
}

static void shutdown_park_pins(void)
{
    /* Keep SWD off so PB14/PB15 stay GPIO. */
    R16_PIN_ALTERNATE |= RB_DEBUG_EN;
    R16_PIN_ALTERNATE &= (uint16_t)~(RB_PIN_UART1 | RB_PIN_SPI0 | RB_PIN_TMR1 | RB_PIN_TMR2);

    /* Common-anode RGB: pull the cathodes to 3V3. Do not pull them down. */
    GPIOB_ModeCfg(PIN_LED_ALL, GPIO_ModeIN_PU);

    /* Unused pads and USB pads: defined level, digital input off. */
    GPIOA_ModeCfg(PIN_UNUSED_PA, GPIO_ModeIN_PD);
    GPIOB_ModeCfg(PIN_USB, GPIO_ModeIN_PD);

    /* Crystal pins stay analog. No pull-up and no pull-down. */
    GPIOA_ModeCfg(PIN_CRYSTAL, GPIO_ModeIN_Floating);

    R32_PIN_CONFIG2 |= (PIN_CRYSTAL | PIN_UNUSED_PA);
    R32_PIN_CONFIG2 |= (PIN_LED_ALL | PIN_USB);

    /* SW1 must keep its digital input and pull-up so a press can wake the chip. */
    R32_PIN_CONFIG2 &= ~PIN_BUTTON;
    GPIOB_ModeCfg(PIN_BUTTON, GPIO_ModeIN_PU);
}

static void shutdown_arm_button_wake(void)
{
    shutdown_clear_gpio_irqs();

    GPIOB_ModeCfg(PIN_BUTTON, GPIO_ModeIN_PU);
    R32_PIN_CONFIG2 &= ~PIN_BUTTON;

    /* Pin interrupt polarity HIGH, edge detect. Wake controller is set to
     * rising edge below, so the released HIGH level is not itself a wake.
     */
    GPIOB_ITModeCfg(PIN_BUTTON, GPIO_ITMode_RiseEdge);
    GPIOB_ITEdgeTypeCfg(PIN_BUTTON, DISABLE);
    GPIOB_ClearITFlagBit(PIN_BUTTON);
    R16_PB_INT_EN = PIN_BUTTON;
    PFIC_ClearPendingIRQ(GPIO_B_IRQn);
    PFIC_EnableIRQ(GPIO_B_IRQn);

    sys_safe_access_enable();
    R8_SLP_WAKE_CTRL |= RB_GPIO_WAKE_MODE;
    sys_safe_access_disable();
    sys_safe_access_enable();
    R32_SLEEP_CTRL3 &= ~RB_SLP_GPIO_EDGE_MODE;
    sys_safe_access_disable();

    /* Only GPIO wake. RTC, USB and BAT stay off, so a BLE timer cannot
     * pull the chip out of shutdown.
     */
    PWR_PeriphWakeUpCfg(ENABLE, RB_SLP_GPIO_WAKE, Long_Delay);
}

__INTERRUPT
__HIGH_CODE
void GPIOB_IRQHandler(void)
{
    GPIOB_ClearITFlagBit(PIN_BUTTON);
}

void Power_EnterDeepShutdown(uint16_t connHandle)
{
    uint8_t advertising_enable = FALSE;

    /* Stop advertising and drop the link while the BLE stack can still run. */
    GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED, sizeof(uint8_t), &advertising_enable);
    if(connHandle != GAP_CONNHANDLE_INIT)
    {
        GAPRole_TerminateLink(connHandle);
    }
    mDelaymS(30);

    /* Shutdown wake is a reset. A watchdog timeout during that window would
     * look like a crash and could fight the GPIO wake setup.
     */
    Watchdog_Stop();

    Led_StopPwm();
    shutdown_stop_radios_and_clocks();
    shutdown_disable_wake_sources();
    shutdown_park_pins();

    /* Leave global IRQs in the same state as the official PM example.
     * SYS_DisableAllIrq() before __WFI() can make a pending request return
     * immediately, and LowPower_Shutdown() then software-resets into the app.
     */
    for(;;)
    {
        while(GPIOB_ReadPortPin(PIN_BUTTON) == 0)
        {
        }

        shutdown_arm_button_wake();
        LowPower_Shutdown(0);

        /* A real shutdown wake resets the chip and does not return here.
         * If execution returns, shutdown did not stick. Re-arm and try again
         * instead of resetting into the running application.
         */
    }
}
