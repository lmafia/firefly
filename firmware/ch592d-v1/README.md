# CH592D 萤火虫 / Firefly 固件 v1.2.2

面向 Kyle 的 11×11 mm `CH592D` 共阳 RGB 灯板。板子已经封胶，本版保持出厂单镜像布局，不加入自定义 OTA BootLoader。编译产物：

- 独立萤火虫微光（无 BLE，建议先烧来验证硬件）：`firmware/ch592d-v1/build/firefly_glow.hex`、`firmware/ch592d-v1/build/firefly_glow.bin`
- BLE RGB：`firmware/ch592d-v1/firefly.hex`、`firmware/ch592d-v1/firefly.bin`

网页也可直接下载上述文件，路径在 `./firmware/ch592d-v1/`，并保留 `./firmware/` 下的兼容副本。

## 硬件要点

| 项目 | 配置 |
| --- | --- |
| MCU | WCH CH592D，QFN-20，RISC-V，BLE 5.4 |
| 主晶振 | 外部 32 MHz（X32MO / X32MI） |
| 32 kHz | **无外部 32.768 kHz 晶振**。固件固定 `CLK_OSC32K = 1`，BLE/RTC 使用内部 32 kHz RC（LSI） |
| 电源 | 3.3 V LDO（ME6211）。**无 DC-DC 电感**，`VSW` 直接接到 `VDCID`/`VDCIA`。固件保持 `DCDC_ENABLE = FALSE`（LDO 模式） |
| RGB | 共阳，**低电平点亮** |
| 红 | **PB14**（pin 7，R3 120 Ω）。本 v2 板 R/B 物理对调，PB14 驱动红色 |
| 绿 | **PB13**（pin 8，R2 120 Ω） |
| 蓝 | **PB12**（pin 9，R1 220 Ω） |
| 按键 | **PB15**（pin 6），按下接地，内部上拉 |

PB12 / PB13 没有硬件 PWM，三路统一用 TMR0 软件 PWM（0–255）。

## 独立萤火虫微光固件

`firefly_glow` 不依赖 BLE。上电后红 → 绿 → 蓝各闪约 200 ms，然后进入暖黄绿萤火虫微光。

- 颜色约 `R=190, G=255, B=28`，偏暖的黄绿，而不是刺眼的纯绿
- 节奏是不对称萤火虫脉冲：较快亮起、短暂停留、缓慢熄灭，再留一小段暗歇
- 保持 LDO 模式，并打开内部 32 kHz RC

## BLE 上电行为

1. `main()` 一开始、BLE 和看门狗启动之前：如果 SW1 已经按下，并且连续按住满 3 秒，白灯闪 3 次后直接进入 USB ISP。中途松开则继续正常启动。低电量检测不会挡住这一步。
2. 红 → 绿 → 蓝各亮约 200 ms，用来确认固件已运行、且 R/G/B 脚位正确。
3. 进入默认**萤火虫微光**，并立刻开始 BLE 广播 `Firefly`。未连接时广播间隔 400 ms。
4. 短按 PB15：约 420 ms 内没有第二次短按，才切换 暖白 → 红 → 绿 → 蓝 → 彩虹 → 萤火虫微光 → 关灯。
5. 双击 PB15（两次短按间隔约 420 ms）：红灯快闪 2 次，等按键松开后再延时约 50 ms，然后关闭 BLE、关掉 RGB，并调用 `LowPower_Shutdown(0)` 进入下电模式。关机后 BLE 停止广播。再按 SW1 并松开，芯片复位，重新进入萤火虫微光和蓝牙广播。
6. 芯片供电电压低于 3.18 V 并持续约 6 秒后，进入低电量预警：大约每 4 秒红灯轻闪 80 ms，提醒充电。电压回到 3.23 V 以上才退出预警，避免灯载瞬降造成来回抖动。预警状态写在 16 字节状态包的 flags bit6（`0x40`）。
7. 芯片供电电压连续约 8 秒不高于 3.05 V 时，红灯慢闪 3 次，再进入同一种下电，避免电池被继续放到 1.0 V。
8. 长按约 1.5 s 后在 5 s 前松开：软开关。关灯后 BLE 仍保持广播，方便再次连接。
9. 持续按住 PB15 满 5.0 s：红、绿、蓝一起白闪 3 次（亮 120 ms / 灭 120 ms），先关掉看门狗，再进入芯片出厂 USB ISP。看到白闪后可以松开 SW1，不必再断开电池。
10. 灯灭，并且没有蓝牙连接，连续 10 分钟：自动进入同一种深度关机。灯亮、蓝牙已连接、或 SW1 被按下时，空闲计时清零。

灯亮时 TMR0 软件 PWM 必须一直跑，所以这时不进入 `LowPower_Sleep`。灯灭后固件停掉 PWM，才允许 BLE 协议栈在事件间隙睡眠。本板没有外部 32.768 kHz 晶振，`CLK_OSC32K=1`，HAL 会校准内部 32 kHz RC。单次睡眠最长 200 ms，避免超过看门狗窗口。

CH592 看门狗是 8 位计数器，时钟为 `Fsys/131072`。60 MHz 下最长大约 559 ms，做不到 1–2 秒。主循环和 200 ms 巡检任务都会喂狗。进入深度关机和跳转 USB ISP 之前都会先 `WWDG_ResetCfg(DISABLE)`。

下电前先关掉 USB、RTC、GPIO、BAT 全部唤醒源，再只打开 PB15 的 GPIO 唤醒。`R8_SLP_WAKE_CTRL` 复位后 `RB_GPIO_WAKE_MODE` 为 0，GPIO 唤醒按电平判断。PB15 在按键松开时是高电平；若只把中断配成上升沿、却不把唤醒改成边沿模式，松开后的高电平会立刻把芯片从下电里拉起来，随后软件复位，固件重新广播并呼吸，电池会在一夜里被放到很低。因此唤醒寄存器写成上升沿模式：`RB_GPIO_WAKE_MODE=1` 且 `RB_SLP_GPIO_EDGE_MODE=0`。

PB12/PB13/PB14 改为上拉输入，阴极停在 3V3，共阳 LED 不灌电流。这三脚不能按官方 PM 例程改成下拉，否则灯会亮。未用的 PA12–PA15 和 USB 脚 PB10/PB11 设为下拉输入，并关掉数字输入。USB 上拉和端口都关掉。PA10/PA11 接着 32 MHz 晶振，保持浮空，只关数字输入。PB15 保持上拉输入，作为唤醒脚。

PB15 同时也是 CH592D 的 BOOT 脚，低电平会让复位后的引导程序留在 USB ISP。下电唤醒是 GRWSM 复位，`LowPower_Shutdown()` 随后还会做一次会上电采样 BOOT 的软件复位。因此唤醒用的是松开时的上升沿，而不是按下时的下降沿：按下仍是唤醒动作，引导程序采样时 PB15 已经回到高电平，芯片会回到本固件，而不是停在下载模式。若 `LowPower_Shutdown(0)` 返回，说明下电没有停住，固件会清掉中断后再次进入下电，而不会复位回正在运行的程序。

## BLE 协议（与网页 100% 一致）

- 广播名：`Firefly`（放在 Scan Response）
- 广播包内包含完整 128-bit 服务 UUID，Chrome Web Bluetooth 可用 `filters: [{ services: [...] }]` 直接扫到
- Service：`19b10000-e8f2-537e-4f6c-d104768a1214`
- 控制 Characteristic：`19b10001-e8f2-537e-4f6c-d104768a1214`  
  Read + Write + Write Without Response + Notify
- 状态 Characteristic：`19b10002-e8f2-537e-4f6c-d104768a1214`  
  Read + Notify。连接后、每 5 秒、以及收到状态命令时上报 16 字节：协议版本、固件 `1.2.2`、供电电压 mV、电量状态、复位原因、运行秒数、空闲关机剩余秒数、电源标志。flags bit6（`0x40`）表示低电量预警已生效；旧解析器可忽略该位
- 系统命令 Characteristic：`19b10003-e8f2-537e-4f6c-d104768a1214`  
  Write / Write Without Response。必须是 `[0x46, 0x46, opcode]`，避免误写触发：
  - `0x01`：红闪 2 次，断开蓝牙，关闭看门狗，深度关机
  - `0x02`：白闪 3 次，断开蓝牙，关闭看门狗，进入 USB ISP
  - `0x03`：立即再发一包状态
- 控制载荷 8 字节：`[mode, r, g, b, brightness, breath_period_ds, breath_start, breath_end]`
  - `mode`：0 关灯，1 常亮，2 呼吸，3 彩虹，4 闪烁/烛光
  - `r,g,b,brightness`：0–255
  - `breath_period_ds`：呼吸周期，单位 0.1 s。`5` = 0.5 s，`28` = 2.8 s，`100` = 10.0 s
  - `breath_start` / `breath_end`：呼吸包络的起点和终点亮度，0–255。默认 `10` 和 `255`。起点可以高于终点
  - 仍接受旧的 5 字节写入；此时呼吸周期和起止亮度保持不变
- Read 和 Notify 始终返回 8 字节

呼吸模式在一个周期内从起点过渡到终点，再回到起点，并对包络做伽马校正，然后再乘以总亮度 `brightness`。默认萤火虫微光仍走 `mode = 2`，但包络改成较快亮起、停留、缓慢熄灭和暗歇，其它颜色的呼吸仍用原来的三角波，网页和魔法棒的控制协议不变。

按键改变状态后，若网页已订阅 Notify，会把同一 8 字节同步回去。

## 编译

需要 `riscv-none-elf-gcc` 或 `riscv64-unknown-elf-gcc`：

```bash
cd firmware/ch592d-v1
make
```

或在仓库根目录执行 `npm run firmware`。成功后生成 BLE 与萤火虫微光的 `.hex` / `.bin`，并复制到 `public/firmware/ch592d-v1/` 与兼容路径 `public/firmware/`。只编其中一个时可用 `make ble` 或 `make glow`。`make purple` 仍指向同一份独立微光固件。

本仓库已附带编译所需的 WCH CH592 EVT/SDK 片段（Apache-2.0），见 `firmware/ch592d-v1/sdk/`。

## 烧录（wchisp）

CH592D 的 **PB15 / PB14 默认是 SWD（TCK / TIO）**。出厂或 `CFG_DEBUG_EN=1` 时，这两脚不能当 GPIO。**红灯在 PB14，所以必须先关掉 SWD，红灯才会亮。** 按键 PB15 同样依赖这一步。关掉调试后，PB15 才是本板的 BOOT 脚和 SW1。

第一次烧录，或板上还没有带 5 秒进 ISP 的 BLE 固件时：

1. 让板子进入 ISP：按住 SW1（PB15，低电平），再上电或插入 USB。
2. 关闭 SWD，释放 PB14/PB15：

```bash
wchisp config info
wchisp config disable-debug
```

3. 建议先烧萤火虫微光固件验证硬件：

```bash
wchisp flash firmware/ch592d-v1/build/firefly_glow.hex
```

确认萤火虫微光正常后，再烧 BLE 固件：

```bash
wchisp flash firmware/ch592d-v1/firefly.hex
```

固件启动时也会写 `RB_DEBUG_EN`，在 ISP 仍打开调试口时尽量把 PB14/PB15 收回为 GPIO。量产或反复使用时，仍建议先执行 `wchisp config disable-debug`。

关闭调试后无法再用 WCH-Link 做 SWD。需要重新打开时：

```bash
wchisp config enable-debug
```

烧录完成后重新上电。独立微光固件应看到红绿蓝自检后进入萤火虫微光。BLE 固件自检后进入萤火虫微光，手机或 Chrome 可扫描到 `Firefly`。

以后更新 BLE 固件，不必再断开电池：

1. 用 USB 连上电脑，保持电池供电。
2. 任选一种方式进入 ISP：上电后按住 SW1 满 3 秒；运行中按住 SW1 满 5 秒；或在网页里点「一键进入 USB 烧录模式」。等到白灯闪 3 次。
3. 立刻执行 `~/.local/bin/wchisp flash ~/firefly/firmware/ch592d-v1/firefly.hex`。

### CH592D 如何进入出厂 BootLoader

目标芯片是 `CH592 [0x9222]`，BootLoader 版本 `BTVER 02.30`，需要 `CFG_BOOT_EN=1`。PB15 要能当 BOOT 脚，还需要 `CFG_DEBUG_EN=0`。

- CH592D 默认 BOOT 脚是 **PB15，低电平有效**。本板 SW1 就接在 PB15。CH592F 上常说的 PB22，在 CH592D 上对应的就是 PB15。
- 出厂 BootLoader 在 `0x00078000`。它只在**上电类复位**之后采样 BOOT 脚。普通软件复位不会进入 ISP。
- SDK 的 `SYS_ResetExecute()` 只做软件复位，**不会检查 PB15**，复位后仍回到应用程序。
- 沁恒给出的软件上电复位是：`FLASH_ROM_SW_RESET()`，写 `R16_INT32K_TUNE = 0xFFFF`，再置 `RB_SOFTWARE_RESET`。这样会重新跑 BootLoader，但采样时 PB15 仍必须为低。复位会把 GPIO 恢复成输入，固件没法替用户按住 SW1。所以如果看到 3 次白闪就松手，这条路径会错过 ISP。
- 直接跳到 `0x00078000` 也会再次检查 BOOT 脚。松手后同样会回到应用程序。

因此本固件在白闪之后不依赖继续按住 SW1：先停掉 BLE、定时器和 USB，把 `0x00078000` 里的 BootLoader 主体复制到 RAM，把 BOOT 键检测改成“已按下”，再跳进这份 RAM 里的 BootLoader。这样松手后 USB ISP 仍保持，电脑上可以直接 `wchisp flash`。

如果某次白闪后 `wchisp` 仍找不到设备，按住 SW1 重新上电，用硬件 BOOT 方式进入 ISP。
