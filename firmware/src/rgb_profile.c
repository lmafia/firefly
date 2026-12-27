#include "CONFIG.h"
#include "board.h"
#include "rgb_profile.h"

#define RGBPROFILE_CHAR_VALUE_POS    2

static rgbProfileCBs_t *rgbProfile_AppCBs = NULL;

static const uint8_t rgbProfileServUUID[ATT_UUID_SIZE] = {RGB_SERVICE_UUID128};
static const uint8_t rgbProfileCharUUID[ATT_UUID_SIZE] = {RGB_CHAR_UUID128};

static const gattAttrType_t rgbProfileService = {ATT_UUID_SIZE, rgbProfileServUUID};

static uint8_t rgbProfileCharProps = GATT_PROP_READ | GATT_PROP_WRITE |
                                     GATT_PROP_WRITE_NO_RSP | GATT_PROP_NOTIFY;
static uint8_t rgbProfileCharValue[RGB_PKT_LEN] = {
    RGB_MODE_BREATH, 160, 0, 255, 200,
    RGB_BREATH_PERIOD_DEF, RGB_BREATH_START_DEF, RGB_BREATH_END_DEF
};
static gattCharCfg_t rgbProfileCharCfg[PERIPHERAL_MAX_CONNECTION];
static uint8_t rgbProfileCharUserDesp[] = "RGB Control\0";

static gattAttribute_t rgbProfileAttrTbl[] = {
    {
        {ATT_BT_UUID_SIZE, primaryServiceUUID},
        GATT_PERMIT_READ,
        0,
        (uint8_t *)&rgbProfileService
    },
    {
        {ATT_BT_UUID_SIZE, characterUUID},
        GATT_PERMIT_READ,
        0,
        &rgbProfileCharProps
    },
    {
        {ATT_UUID_SIZE, rgbProfileCharUUID},
        GATT_PERMIT_READ | GATT_PERMIT_WRITE,
        0,
        rgbProfileCharValue
    },
    {
        {ATT_BT_UUID_SIZE, clientCharCfgUUID},
        GATT_PERMIT_READ | GATT_PERMIT_WRITE,
        0,
        (uint8_t *)rgbProfileCharCfg
    },
    {
        {ATT_BT_UUID_SIZE, charUserDescUUID},
        GATT_PERMIT_READ,
        0,
        rgbProfileCharUserDesp
    },
};

static bStatus_t rgbProfile_ReadAttrCB(uint16_t connHandle, gattAttribute_t *pAttr,
                                       uint8_t *pValue, uint16_t *pLen, uint16_t offset,
                                       uint16_t maxLen, uint8_t method);
static bStatus_t rgbProfile_WriteAttrCB(uint16_t connHandle, gattAttribute_t *pAttr,
                                        uint8_t *pValue, uint16_t len, uint16_t offset,
                                        uint8_t method);
static void rgbProfile_HandleConnStatusCB(uint16_t connHandle, uint8_t changeType);

static gattServiceCBs_t rgbProfileCBs = {
    rgbProfile_ReadAttrCB,
    rgbProfile_WriteAttrCB,
    NULL
};

bStatus_t RgbProfile_AddService(uint32_t services)
{
    uint8_t status = SUCCESS;

    GATTServApp_InitCharCfg(INVALID_CONNHANDLE, rgbProfileCharCfg);
    linkDB_Register(rgbProfile_HandleConnStatusCB);

    if(services & RGBPROFILE_SERVICE)
    {
        status = GATTServApp_RegisterService(rgbProfileAttrTbl,
                                             GATT_NUM_ATTRS(rgbProfileAttrTbl),
                                             GATT_MAX_ENCRYPT_KEY_SIZE,
                                             &rgbProfileCBs);
    }
    return status;
}

bStatus_t RgbProfile_RegisterAppCBs(rgbProfileCBs_t *appCallbacks)
{
    if(appCallbacks)
    {
        rgbProfile_AppCBs = appCallbacks;
        return SUCCESS;
    }
    return bleAlreadyInRequestedMode;
}

bStatus_t RgbProfile_SetParameter(uint8_t param, uint16_t len, void *value)
{
    if(param != RGBPROFILE_CHAR_CTRL)
    {
        return INVALIDPARAMETER;
    }
    if(len != RGB_PKT_LEN)
    {
        return bleInvalidRange;
    }
    tmos_memcpy(rgbProfileCharValue, value, RGB_PKT_LEN);
    return SUCCESS;
}

bStatus_t RgbProfile_GetParameter(uint8_t param, void *value)
{
    if(param != RGBPROFILE_CHAR_CTRL)
    {
        return INVALIDPARAMETER;
    }
    tmos_memcpy(value, rgbProfileCharValue, RGB_PKT_LEN);
    return SUCCESS;
}

bStatus_t RgbProfile_Notify(uint16_t connHandle, attHandleValueNoti_t *pNoti)
{
    uint16_t value = GATTServApp_ReadCharCfg(connHandle, rgbProfileCharCfg);

    if(value & GATT_CLIENT_CFG_NOTIFY)
    {
        pNoti->handle = rgbProfileAttrTbl[RGBPROFILE_CHAR_VALUE_POS].handle;
        return GATT_Notification(connHandle, pNoti, FALSE);
    }
    return bleIncorrectMode;
}

static bStatus_t rgbProfile_ReadAttrCB(uint16_t connHandle, gattAttribute_t *pAttr,
                                       uint8_t *pValue, uint16_t *pLen, uint16_t offset,
                                       uint16_t maxLen, uint8_t method)
{
    (void)connHandle;
    (void)method;

    if(offset > 0)
    {
        return ATT_ERR_ATTR_NOT_LONG;
    }

    if((pAttr->type.len == ATT_UUID_SIZE) &&
       tmos_memcmp(pAttr->type.uuid, rgbProfileCharUUID, ATT_UUID_SIZE))
    {
        *pLen = (maxLen < RGB_PKT_LEN) ? maxLen : RGB_PKT_LEN;
        tmos_memcpy(pValue, pAttr->pValue, *pLen);
        return SUCCESS;
    }

    if((pAttr->type.len == ATT_BT_UUID_SIZE) &&
       (BUILD_UINT16(pAttr->type.uuid[0], pAttr->type.uuid[1]) == GATT_CHAR_USER_DESC_UUID))
    {
        uint16_t len = 0;
        while(rgbProfileCharUserDesp[len] && (len < maxLen))
        {
            len++;
        }
        *pLen = len;
        tmos_memcpy(pValue, rgbProfileCharUserDesp, len);
        return SUCCESS;
    }

    *pLen = 0;
    return ATT_ERR_ATTR_NOT_FOUND;
}

static bStatus_t rgbProfile_WriteAttrCB(uint16_t connHandle, gattAttribute_t *pAttr,
                                        uint8_t *pValue, uint16_t len, uint16_t offset,
                                        uint8_t method)
{
    bStatus_t status = SUCCESS;
    uint8_t notifyApp = 0xFF;

    (void)method;

    if(gattPermitAuthorWrite(pAttr->permissions))
    {
        return ATT_ERR_INSUFFICIENT_AUTHOR;
    }

    if(offset > 0)
    {
        return ATT_ERR_ATTR_NOT_LONG;
    }

    if(pAttr->type.len == ATT_BT_UUID_SIZE)
    {
        uint16_t uuid = BUILD_UINT16(pAttr->type.uuid[0], pAttr->type.uuid[1]);
        if(uuid == GATT_CLIENT_CHAR_CFG_UUID)
        {
            status = GATTServApp_ProcessCCCWriteReq(connHandle, pAttr, pValue, len,
                                                    offset, GATT_CLIENT_CFG_NOTIFY);
        }
        else
        {
            status = ATT_ERR_ATTR_NOT_FOUND;
        }
    }
    else if((pAttr->type.len == ATT_UUID_SIZE) &&
            tmos_memcmp(pAttr->type.uuid, rgbProfileCharUUID, ATT_UUID_SIZE))
    {
        if((len != RGB_PKT_LEN) && (len != RGB_PKT_LEN_LEGACY))
        {
            status = ATT_ERR_INVALID_VALUE_SIZE;
        }
        else if(pValue[0] > RGB_MODE_MAX)
        {
            status = ATT_ERR_INVALID_VALUE;
        }
        else
        {
            /* 5-byte writes keep the current breath period and brightness range. */
            tmos_memcpy(pAttr->pValue, pValue, len);
            notifyApp = RGBPROFILE_CHAR_CTRL;
        }
    }
    else
    {
        status = ATT_ERR_ATTR_NOT_FOUND;
    }

    if((notifyApp != 0xFF) && rgbProfile_AppCBs && rgbProfile_AppCBs->pfnRgbProfileChange)
    {
        rgbProfile_AppCBs->pfnRgbProfileChange(notifyApp, pValue, len);
    }

    return status;
}

static void rgbProfile_HandleConnStatusCB(uint16_t connHandle, uint8_t changeType)
{
    if(connHandle != LOOPBACK_CONNHANDLE)
    {
        if((changeType == LINKDB_STATUS_UPDATE_REMOVED) ||
           ((changeType == LINKDB_STATUS_UPDATE_STATEFLAGS) && !linkDB_Up(connHandle)))
        {
            GATTServApp_InitCharCfg(connHandle, rgbProfileCharCfg);
        }
    }
}
