#include "CONFIG.h"
#include "board.h"
#include "rgb_profile.h"

#define RGBPROFILE_CTRL_VALUE_POS      2
#define RGBPROFILE_STATUS_VALUE_POS    6

static rgbProfileCBs_t *rgbProfile_AppCBs = NULL;

static const uint8_t rgbProfileServUUID[ATT_UUID_SIZE] = {RGB_SERVICE_UUID128};
static const uint8_t rgbProfileCharUUID[ATT_UUID_SIZE] = {RGB_CHAR_UUID128};
static const uint8_t rgbProfileStatusUUID[ATT_UUID_SIZE] = {RGB_STATUS_UUID128};
static const uint8_t rgbProfileCommandUUID[ATT_UUID_SIZE] = {RGB_COMMAND_UUID128};

static const gattAttrType_t rgbProfileService = {ATT_UUID_SIZE, rgbProfileServUUID};

static uint8_t rgbProfileCharProps = GATT_PROP_READ | GATT_PROP_WRITE |
                                     GATT_PROP_WRITE_NO_RSP | GATT_PROP_NOTIFY;
static uint8_t rgbProfileCharValue[RGB_PKT_LEN] = {
    RGB_MODE_BREATH, FIREFLY_GLOW_R, FIREFLY_GLOW_G, FIREFLY_GLOW_B, FIREFLY_GLOW_BRIGHT,
    FIREFLY_GLOW_PERIOD_DS, FIREFLY_GLOW_START, FIREFLY_GLOW_END
};
static gattCharCfg_t rgbProfileCharCfg[PERIPHERAL_MAX_CONNECTION];
static uint8_t rgbProfileCharUserDesp[] = "RGB Control\0";

static uint8_t rgbProfileStatusProps = GATT_PROP_READ | GATT_PROP_NOTIFY;
static uint8_t rgbProfileStatusValue[STATUS_PKT_LEN] = {
    STATUS_PROTO_VER, FW_VERSION_MAJOR, FW_VERSION_MINOR, FW_VERSION_PATCH
};
static gattCharCfg_t rgbProfileStatusCfg[PERIPHERAL_MAX_CONNECTION];
static uint8_t rgbProfileStatusDesp[] = "Firefly Status\0";

static uint8_t rgbProfileCommandProps = GATT_PROP_WRITE | GATT_PROP_WRITE_NO_RSP;
static uint8_t rgbProfileCommandValue[SYS_CMD_LEN] = {0};
static uint8_t rgbProfileCommandDesp[] = "Firefly Command\0";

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
    {
        {ATT_BT_UUID_SIZE, characterUUID},
        GATT_PERMIT_READ,
        0,
        &rgbProfileStatusProps
    },
    {
        {ATT_UUID_SIZE, rgbProfileStatusUUID},
        GATT_PERMIT_READ,
        0,
        rgbProfileStatusValue
    },
    {
        {ATT_BT_UUID_SIZE, clientCharCfgUUID},
        GATT_PERMIT_READ | GATT_PERMIT_WRITE,
        0,
        (uint8_t *)rgbProfileStatusCfg
    },
    {
        {ATT_BT_UUID_SIZE, charUserDescUUID},
        GATT_PERMIT_READ,
        0,
        rgbProfileStatusDesp
    },
    {
        {ATT_BT_UUID_SIZE, characterUUID},
        GATT_PERMIT_READ,
        0,
        &rgbProfileCommandProps
    },
    {
        {ATT_UUID_SIZE, rgbProfileCommandUUID},
        GATT_PERMIT_WRITE,
        0,
        rgbProfileCommandValue
    },
    {
        {ATT_BT_UUID_SIZE, charUserDescUUID},
        GATT_PERMIT_READ,
        0,
        rgbProfileCommandDesp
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

static uint8_t uuidEquals(const gattAttribute_t *pAttr, const uint8_t *uuid)
{
    return (pAttr->type.len == ATT_UUID_SIZE) && tmos_memcmp(pAttr->type.uuid, uuid, ATT_UUID_SIZE);
}

static bStatus_t readBytes(uint8_t *dst, uint16_t *pLen, uint16_t maxLen,
                           const uint8_t *src, uint16_t srcLen)
{
    *pLen = (maxLen < srcLen) ? maxLen : srcLen;
    tmos_memcpy(dst, src, *pLen);
    return SUCCESS;
}

static bStatus_t readUserDesc(uint8_t *pValue, uint16_t *pLen, uint16_t maxLen, uint8_t *desc)
{
    uint16_t len = 0;
    while(desc[len] && (len < maxLen))
    {
        len++;
    }
    *pLen = len;
    tmos_memcpy(pValue, desc, len);
    return SUCCESS;
}

bStatus_t RgbProfile_AddService(uint32_t services)
{
    uint8_t status = SUCCESS;

    GATTServApp_InitCharCfg(INVALID_CONNHANDLE, rgbProfileCharCfg);
    GATTServApp_InitCharCfg(INVALID_CONNHANDLE, rgbProfileStatusCfg);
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
    if(param == RGBPROFILE_CHAR_CTRL)
    {
        if(len != RGB_PKT_LEN)
        {
            return bleInvalidRange;
        }
        tmos_memcpy(rgbProfileCharValue, value, RGB_PKT_LEN);
        return SUCCESS;
    }
    if(param == RGBPROFILE_CHAR_STATUS)
    {
        if(len != STATUS_PKT_LEN)
        {
            return bleInvalidRange;
        }
        tmos_memcpy(rgbProfileStatusValue, value, STATUS_PKT_LEN);
        return SUCCESS;
    }
    return INVALIDPARAMETER;
}

bStatus_t RgbProfile_GetParameter(uint8_t param, void *value)
{
    if(param == RGBPROFILE_CHAR_CTRL)
    {
        tmos_memcpy(value, rgbProfileCharValue, RGB_PKT_LEN);
        return SUCCESS;
    }
    if(param == RGBPROFILE_CHAR_STATUS)
    {
        tmos_memcpy(value, rgbProfileStatusValue, STATUS_PKT_LEN);
        return SUCCESS;
    }
    return INVALIDPARAMETER;
}

static bStatus_t notifyCfg(uint16_t connHandle, gattCharCfg_t *cfg, uint16_t handle,
                           attHandleValueNoti_t *pNoti)
{
    uint16_t value = GATTServApp_ReadCharCfg(connHandle, cfg);

    if(value & GATT_CLIENT_CFG_NOTIFY)
    {
        pNoti->handle = handle;
        return GATT_Notification(connHandle, pNoti, FALSE);
    }
    return bleIncorrectMode;
}

bStatus_t RgbProfile_Notify(uint16_t connHandle, attHandleValueNoti_t *pNoti)
{
    return notifyCfg(connHandle, rgbProfileCharCfg,
                     rgbProfileAttrTbl[RGBPROFILE_CTRL_VALUE_POS].handle, pNoti);
}

bStatus_t RgbProfile_NotifyStatus(uint16_t connHandle, attHandleValueNoti_t *pNoti)
{
    return notifyCfg(connHandle, rgbProfileStatusCfg,
                     rgbProfileAttrTbl[RGBPROFILE_STATUS_VALUE_POS].handle, pNoti);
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

    if(uuidEquals(pAttr, rgbProfileCharUUID))
    {
        return readBytes(pValue, pLen, maxLen, pAttr->pValue, RGB_PKT_LEN);
    }
    if(uuidEquals(pAttr, rgbProfileStatusUUID))
    {
        return readBytes(pValue, pLen, maxLen, pAttr->pValue, STATUS_PKT_LEN);
    }

    if((pAttr->type.len == ATT_BT_UUID_SIZE) &&
       (BUILD_UINT16(pAttr->type.uuid[0], pAttr->type.uuid[1]) == GATT_CHAR_USER_DESC_UUID))
    {
        if(pAttr->pValue == rgbProfileCharUserDesp)
        {
            return readUserDesc(pValue, pLen, maxLen, rgbProfileCharUserDesp);
        }
        if(pAttr->pValue == rgbProfileStatusDesp)
        {
            return readUserDesc(pValue, pLen, maxLen, rgbProfileStatusDesp);
        }
        if(pAttr->pValue == rgbProfileCommandDesp)
        {
            return readUserDesc(pValue, pLen, maxLen, rgbProfileCommandDesp);
        }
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
    else if(uuidEquals(pAttr, rgbProfileCharUUID))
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
            tmos_memcpy(pAttr->pValue, pValue, len);
            notifyApp = RGBPROFILE_CHAR_CTRL;
        }
    }
    else if(uuidEquals(pAttr, rgbProfileCommandUUID))
    {
        if(len < SYS_CMD_LEN)
        {
            status = ATT_ERR_INVALID_VALUE_SIZE;
        }
        else if((pValue[0] != SYS_CMD_MAGIC0) || (pValue[1] != SYS_CMD_MAGIC1) ||
                (pValue[2] < SYS_CMD_SHUTDOWN) || (pValue[2] > SYS_CMD_STATUS))
        {
            status = ATT_ERR_INVALID_VALUE;
        }
        else
        {
            tmos_memcpy(rgbProfileCommandValue, pValue, SYS_CMD_LEN);
            notifyApp = RGBPROFILE_CHAR_COMMAND;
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
            GATTServApp_InitCharCfg(connHandle, rgbProfileStatusCfg);
        }
    }
}
