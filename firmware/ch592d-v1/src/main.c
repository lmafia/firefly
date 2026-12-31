#include "CONFIG.h"
#include "HAL.h"
#include "board.h"
#include "led.h"
#include "peripheral.h"
#include "isp.h"
#include "watchdog.h"

__attribute__((aligned(4))) uint32_t MEM_BUF[BLE_MEMHEAP_SIZE / 4];

__HIGH_CODE
__attribute__((noinline))
void Main_Circulation(void)
{
    while(1)
    {
        Watchdog_Feed();
        TMOS_SystemProcess();
    }
}

int main(void)
{
    /* Board has no DC-DC inductor: VSW is tied to VDCID/VDCIA. Keep LDO mode. */
#if(defined(DCDC_ENABLE)) && (DCDC_ENABLE == TRUE)
    PWR_DCDCCfg(ENABLE);
#else
    PWR_DCDCCfg(DISABLE);
#endif

    SetSysClock(CLK_SOURCE_PLL_60MHz);

    /* Potted-board recovery: hold SW1 for 3 s at power-up, before BLE or WDOG. */
    EarlyBoot_HoldForIsp();

    /* Internal 32 kHz RC (LSI). Board has no 32.768 kHz crystal. */
    CH59x_BLEInit();
    HAL_Init();
    GAPRole_PeripheralInit();
    Led_Init();
    Peripheral_Init();
    Watchdog_Start();
    Main_Circulation();
}
