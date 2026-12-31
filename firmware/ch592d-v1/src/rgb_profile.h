#ifndef RGB_PROFILE_H
#define RGB_PROFILE_H

#include "CONFIG.h"

#define RGBPROFILE_CHAR_CTRL      0
#define RGBPROFILE_CHAR_STATUS    1
#define RGBPROFILE_CHAR_COMMAND   2

typedef void (*rgbProfileChange_t)(uint8_t paramID, uint8_t *pValue, uint16_t len);

typedef struct
{
    rgbProfileChange_t pfnRgbProfileChange;
} rgbProfileCBs_t;

bStatus_t RgbProfile_AddService(uint32_t services);
bStatus_t RgbProfile_RegisterAppCBs(rgbProfileCBs_t *appCallbacks);
bStatus_t RgbProfile_SetParameter(uint8_t param, uint16_t len, void *value);
bStatus_t RgbProfile_GetParameter(uint8_t param, void *value);
bStatus_t RgbProfile_Notify(uint16_t connHandle, attHandleValueNoti_t *pNoti);
bStatus_t RgbProfile_NotifyStatus(uint16_t connHandle, attHandleValueNoti_t *pNoti);

#define RGBPROFILE_SERVICE    0x00000001

#endif
