#include "board.h"
#include "isp.h"
#include "watchdog.h"

/* CH592 factory BootLoader, BTVER 02.30 / v2.3.0.
 *
 * Verified against the WCH CH592 SDK, datasheet, and WCH support answers:
 * - BootLoader lives at 0x00078000, size 0x6000. CFG_BOOT_EN must be 1.
 * - CH592D default BOOT pin is PB15, active LOW. SW1 on this board is PB15.
 * - The pin is sampled only after a power-on-class reset. SYS_ResetExecute()
 *   is a normal software reset: it does not re-sample PB15 and does not stay
 *   in the bootloader.
 * - WCH's software "power-on reset" (FLASH_ROM_SW_RESET, R16_INT32K_TUNE=0xFFFF,
 *   then RB_SOFTWARE_RESET) does re-enter the bootloader, but PB15 must still
 *   be LOW when the bootloader samples it. Reset floats the pin, so firmware
 *   cannot hold it, and releasing SW1 after the white flashes misses ISP.
 * - A raw jump to 0x00078000 runs the same startup, which checks the BOOT pin
 *   again. Releasing SW1 returns to the application.
 *
 * Release-safe sequence used here, matching the published CH592 ISP jump for
 * this bootloader generation:
 * 1. Stop BLE, TMR0, USB, and SysTick, then restore the reset clock.
 * 2. Copy the bootloader body from 0x00078094 to RAM 0x20003800.
 * 3. Patch the BOOT-button result at 0x200039A2 to li a0,1 so ISP stays up
 *    even if SW1 is already released.
 * 4. Clear the bootloader BSS and jump to 0x20004E8A.
 *
 * Official WCH startup enters main in user mode (mstatus=0x88). mret from
 * user mode cannot start the bootloader, so the jump runs from SW_Handler,
 * which executes in machine mode, and uses jr rather than mret.
 */
#define ISP_FLASH_ADDR          0x00078000u
#define ISP_RAM_ADDR            0x20003800u
#define ISP_COPY_OFFSET         0x94u
#define ISP_COPY_SIZE           0x2500u
#define ISP_PATCH_ADDR          0x200039A2u
#define ISP_BSS_ADDR            0x20005CB8u
#define ISP_BSS_SIZE            0x0564u
#define ISP_GP                  0x200064B0u
#define ISP_ENTRY               0x20004E8Au
#define ISP_PATCH_LI_A0_1       0x4505u

static uint8_t isp_image_readable(void)
{
    const volatile uint32_t *flash = (const volatile uint32_t *)ISP_FLASH_ADDR;
    uint32_t w0 = flash[0];
    uint32_t w1 = flash[1];

    if((w0 == 0xFFFFFFFFu && w1 == 0xFFFFFFFFu) || (w0 == 0 && w1 == 0))
    {
        return 0;
    }
    return 1;
}

static void isp_stop_peripherals(void)
{
    PFIC_DisableIRQ(TMR0_IRQn);
    PFIC_DisableIRQ(BLEB_IRQn);
    PFIC_DisableIRQ(BLEL_IRQn);
    PFIC_DisableIRQ(USB_IRQn);
    PFIC_DisableIRQ(SysTick_IRQn);
    SysTick->CTLR = 0;

    TMR0_ITCfg(DISABLE, TMR0_3_IT_CYC_END);
    GPIOB_SetBits(PIN_LED_ALL);

    R8_USB_INT_EN = 0;
    R8_USB_CTRL = RB_UC_RESET_SIE | RB_UC_CLR_ALL;
    mDelayuS(20);
    R8_USB_CTRL = 0;
    R8_UDEV_CTRL = 0;
    R16_PIN_ANALOG_IE &= (uint16_t)~(RB_PIN_USB_IE | RB_PIN_USB_DP_PU);

    /* Bootloader brings USB up from the reset clock, not the BLE 60 MHz PLL. */
    SetSysClock(CLK_SOURCE_HSE_6_4MHz);
}

static void isp_official_poweron_reset(void)
{
    /* Last resort. This only stays in ISP if PB15 is still LOW. */
    FLASH_ROM_SW_RESET();
    sys_safe_access_enable();
    R16_INT32K_TUNE = 0xFFFF;
    sys_safe_access_disable();
    sys_safe_access_enable();
    R8_RST_WDOG_CTRL |= RB_SOFTWARE_RESET;
    sys_safe_access_disable();
    while(1)
    {
    }
}

/* Must stay in flash: the copy below overwrites application RAM from 0x20003800. */
static void isp_jump_from_ram(void)
{
    volatile uint32_t *dst = (volatile uint32_t *)ISP_RAM_ADDR;
    const volatile uint32_t *src = (const volatile uint32_t *)(ISP_FLASH_ADDR + ISP_COPY_OFFSET);
    volatile uint32_t *bss = (volatile uint32_t *)ISP_BSS_ADDR;
    uint32_t i;
    uint16_t patch_before;

    for(i = 0; i < (ISP_COPY_SIZE / 4); i++)
    {
        dst[i] = src[i];
    }

    patch_before = *(volatile uint16_t *)ISP_PATCH_ADDR;
    if((patch_before == 0xFFFFu) || ((patch_before & 0x3u) == 0x3u))
    {
        isp_official_poweron_reset();
    }
    *(volatile uint16_t *)ISP_PATCH_ADDR = ISP_PATCH_LI_A0_1;

    for(i = 0; i < (ISP_BSS_SIZE / 4); i++)
    {
        bss[i] = 0;
    }

    asm volatile(
        "la gp, %0\n"
        "jr %1\n"
        :
        : "i"(ISP_GP), "r"(ISP_ENTRY)
        : "memory");
    while(1)
    {
    }
}

__INTERRUPT
void SW_Handler(void)
{
    uint32_t irq_save;

    SYS_DisableAllIrq(&irq_save);
    isp_stop_peripherals();
    SYS_DisableAllIrq(&irq_save);

    if(!isp_image_readable() || ((R8_GLOB_CFG_INFO & RB_CFG_BOOT_EN) == 0))
    {
        isp_official_poweron_reset();
    }

    isp_jump_from_ram();
}

void Isp_EnterBootloader(void)
{
    /* Watchdog must be off before USB ISP. A reset here would drop the
     * bootloader and, on a potted board, leave no easy recovery path.
     */
    Watchdog_Stop();

    /* SW_Handler runs in machine mode. Main runs in user mode after the
     * official startup mret, where a direct bootloader jump is not reliable.
     */
    PFIC_EnableIRQ(SWI_IRQn);
    PFIC_SetPendingIRQ(SWI_IRQn);
    while(1)
    {
    }
}

void EarlyBoot_HoldForIsp(void)
{
    uint16_t held_ms = 0;

    R16_PIN_ALTERNATE |= RB_DEBUG_EN;
    GPIOB_ModeCfg(PIN_BUTTON, GPIO_ModeIN_PU);
    GPIOB_SetBits(PIN_LED_ALL);
    GPIOB_ModeCfg(PIN_LED_ALL, GPIO_ModeOut_PP_5mA);

    if(GPIOB_ReadPortPin(PIN_BUTTON))
    {
        return;
    }

    while(held_ms < 3000)
    {
        if(GPIOB_ReadPortPin(PIN_BUTTON))
        {
            return;
        }
        mDelaymS(20);
        held_ms = (uint16_t)(held_ms + 20);
    }

    GPIOB_ResetBits(PIN_LED_ALL);
    mDelaymS(120);
    GPIOB_SetBits(PIN_LED_ALL);
    mDelaymS(120);
    GPIOB_ResetBits(PIN_LED_ALL);
    mDelaymS(120);
    GPIOB_SetBits(PIN_LED_ALL);
    mDelaymS(120);
    GPIOB_ResetBits(PIN_LED_ALL);
    mDelaymS(120);
    GPIOB_SetBits(PIN_LED_ALL);

    Isp_EnterBootloader();
}
