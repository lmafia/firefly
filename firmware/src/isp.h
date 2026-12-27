#ifndef ISP_H
#define ISP_H

/* Enter the CH592 factory USB ISP bootloader.
 * Does not return. Safe to call after SW1 has been released:
 * the bootloader image is started from RAM and its BOOT-pin test is
 * forced true, so PB15 does not need to stay low.
 */
void Isp_EnterBootloader(void);

#endif
