# 萤火虫 / Firefly

Kyle 的 11×11 mm CH592D BLE RGB 灯板项目，当前固件版本 **v1.2.2**。板子已经封胶，这一版保持单镜像 Flash，不做自定义 OTA。

包含：

1. **独立萤火虫微光固件**：`firmware/ch592d-v1/build/firefly_glow.hex` 与 `.bin`，无 BLE，用来先验证硬件
2. **CH592D BLE 固件**：`firmware/ch592d-v1/firefly.hex` 与 `firmware/ch592d-v1/firefly.bin`，上电默认萤火虫微光并广播 `Firefly`
3. **中文 Web Bluetooth 控制器**：本仓库根目录的 Vite 网页，构建结果在 `docs/`
4. **M5Stack StickS3 魔法棒**：`wand-sticks3/`，作为 BLE Central 遥控 Firefly

## 网页

```bash
npm install
npm run dev
```

浏览器打开提示的本地地址。Web Bluetooth 需要 Chrome / Edge，以及 HTTPS 或 localhost。

静态构建使用相对路径，可直接放在 `http://localhost:8080`，也可放到 GitHub Pages 子目录，例如 `https://<user>.github.io/firefly/`。

把仓库推到 GitHub 后，在 Settings → Pages 里选择 `main` 分支的 `/docs` 目录即可发布，不必再跑一遍构建。

```bash
npm run build
node scripts/check-protocol.mjs
```

构建会把页面写到 `dist/`，并同步到 `docs/`。页面是暗夜氛围风控制器：顶部 3D 萤火虫的尾灯、触角尖和周围光晕会跟随颜色、亮度、灯效和呼吸周期实时变化，并包含场景预设、状态电压、操作提示，以及远程深度关机和进入 USB 烧录。

## 固件

```bash
npm run firmware
```

详细烧录步骤见 [firmware/README.md](firmware/README.md) 与 [firmware/ch592d-v1/README.md](firmware/ch592d-v1/README.md)。

- 上电后按住 SW1 满 3 秒，或运行中按住满 5 秒：白闪 3 次后进入 USB ISP
- 双击按键：彻底关机。灯灭且没有蓝牙连接连续 10 分钟，也会自动深度关机
- 供电电压低于 3.18 V 并持续约 6 秒后，进入低电量预警：红灯大约每 4 秒轻闪一次，状态包 flags bit6（`0x40`）置位
- 供电电压连续约 8 秒不高于 3.05 V 时，红灯慢闪 3 次后关机
- 未连接时广播间隔 400 ms。灯灭后才允许 BLE 空闲睡眠，灯亮时保持软件 PWM

## StickS3 魔法棒

`wand-sticks3/` 是给 M5Stack StickS3 用的萤火虫遥控器。长按 `BtnB` 约 0.75 秒，可在切灯模式和画符模式之间切换。切灯模式里，单击 `BtnB` 切换萤光 / 暖金 / 冰蓝 / 烈红 / 翠绿 / 彩虹 / 深睡，按住 `BtnA` 蓄力后甩腕施法。画符模式里，按住 `BtnA` 画出横线、十字、圆、上尖角、下尖角或下劈，分别对应萤光、暖金、彩虹、烈红、冰蓝和熄灭；单击 `BtnB` 开关晃动联动。双击 `BtnB` 切换低音 / 静音 / 正常，双击 `BtnA` 切换口袋锁，单击 `BtnA` 切换慢 / 中 / 快呼吸。空闲后会变暗、熄屏，15 分钟后关机。顶部状态栏会读取 Firefly 的 16 字节状态包，并在早期低电量预警时把电压标红。编译说明见 [wand-sticks3/README.md](wand-sticks3/README.md)。

## 协议

- 设备名：`Firefly`
- Service：`19b10000-e8f2-537e-4f6c-d104768a1214`
- 控制 Characteristic：`19b10001-e8f2-537e-4f6c-d104768a1214`
- 状态 Characteristic：`19b10002-e8f2-537e-4f6c-d104768a1214`，Read + Notify，16 字节
- 系统命令 Characteristic：`19b10003-e8f2-537e-4f6c-d104768a1214`，Write，`[0x46, 0x46, opcode]`
  - `0x01` 深度关机
  - `0x02` 进入 USB ISP
  - `0x03` 立即上报状态
- 控制载荷 8 字节：`[mode, r, g, b, brightness, breath_period_ds, breath_start, breath_end]`
- 仍兼容旧的 5 字节写入；Read / Notify 返回 8 字节
