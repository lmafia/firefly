# 萤火虫 / Firefly

Kyle 的 11×11 mm CH592D BLE RGB 灯板项目，包含：

1. **独立紫呼吸固件**：`firmware/build/purple_breath.hex` 与 `.bin`，无 BLE，用来先验证硬件
2. **CH592D BLE 固件**：`firmware/firefly.hex` 与 `firmware/firefly.bin`，上电默认紫色呼吸并广播 `Firefly`
3. **中文 Web Bluetooth 控制器**：本仓库根目录的 Vite 网页，构建结果在 `docs/`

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
```

构建会把页面写到 `dist/`，并同步到 `docs/`。

## 固件

```bash
npm run firmware
```

详细烧录步骤见 [firmware/README.md](firmware/README.md)。BLE 固件运行后，双击按键：彻底关机（停蓝牙、最低功耗，再按唤醒）。按住 SW1 满 5 秒，白闪 3 次后可松开，即可再次用 `wchisp` 烧录。芯片供电电压连续约 8 秒不高于 3.05 V 时，也会进入同一种下电。

## 协议

- 设备名：`Firefly`
- Service：`19b10000-e8f2-537e-4f6c-d104768a1214`
- Characteristic：`19b10001-e8f2-537e-4f6c-d104768a1214`
- 8 字节：`[mode, r, g, b, brightness, breath_period_ds, breath_start, breath_end]`
- 仍兼容旧的 5 字节写入；Read / Notify 返回 8 字节
