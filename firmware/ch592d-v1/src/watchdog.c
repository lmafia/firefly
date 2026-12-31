#include "CONFIG.h"
#include "watchdog.h"

static uint8_t s_active = 0;

void Watchdog_Feed(void)
{
    if(s_active)
    {
        WWDG_SetCounter(0);
    }
}

void Watchdog_Start(void)
{
    WWDG_SetCounter(0);
    WWDG_ITCfg(DISABLE);
    WWDG_ResetCfg(ENABLE);
    s_active = 1;
}

void Watchdog_Stop(void)
{
    WWDG_ResetCfg(DISABLE);
    WWDG_ITCfg(DISABLE);
    s_active = 0;
}

uint8_t Watchdog_IsActive(void)
{
    return s_active;
}
