# scripts

本目录脚本说明。图标 RGB565 烘焙与拉取见下文。

## 图标 bake / 拉取（`pull_rgb565_from_device.py`）

设备端用 M5GFX 把 LittleFS 里的 PNG 烘焙成 `.rgb565`，再拉回仓库 `data/`，下次 `uploadfs` 即可带上 bake 产物，运行时优先 `pushImage`，免反复解 PNG。

### 前提

1. 固件已烧录，设备能进 **Config**（`u`）且网页可访问
2. 待烘焙的 PNG 已在设备 LittleFS（通常先 `uploadfs`）
3. 设备已连 WiFi，记下局域网 IP（Config 页会显示）

### 推荐流程

```bash
# 1. 若刚改了 data/ 下的 PNG，先上传文件系统
pio run -e m5stack-cardputer -t uploadfs

# 2. 设备上烘焙，并拉回同名 .rgb565 到本地 data/
python3 scripts/pull_rgb565_from_device.py <设备IP> --bake

# 只处理尚未 bake 的新文件（本地已有有效 .rgb565 跳过；设备亦跳过已有）
python3 scripts/pull_rgb565_from_device.py <设备IP> --bake --new
```

示例：

```bash
python3 scripts/pull_rgb565_from_device.py 192.168.0.64 --bake
python3 scripts/pull_rgb565_from_device.py 192.168.0.64 --bake --new
```

只拉已有 bake、不重新烘焙：

```bash
python3 scripts/pull_rgb565_from_device.py 192.168.0.64
```

只拉本地还没有的 `.rgb565`：

```bash
python3 scripts/pull_rgb565_from_device.py 192.168.0.64 --new
```

只触发设备烘焙（不下载）：

```bash
curl -X POST http://<设备IP>/bake-rgb565
curl -X POST "http://<设备IP>/bake-rgb565?new=1"   # 跳过设备上已 bake 的
```

改过已有 PNG、需要强制重 bake 时：不要加 `--new`，用 `--bake` 全量烘焙。

### 脚本行为

| 步骤 | 说明 |
|------|------|
| `--bake` | `POST /bake-rgb565`（设备端递归烘焙 `/icon` 等 PNG，超时约 180s） |
| `--new` | 只处理新文件：本地已有合法 `.rgb565` 跳过拉取；与 `--bake` 联用时请求 `?new=1`，设备跳过已有有效 bake |
| 拉取 | 按本地 `data/icon/**/*.png` 与根目录 `logo_*.png` 推导同名 `.rgb565` 并下载 |
| 校验 | 文件须以 `R565` 魔数开头；旧格式会标为 miss，需重新 bake |

成功输出类似：

```text
POST /bake-rgb565 ...
{"ok":true,"baked":N}
ok   icon/device/default.rgb565 (... bytes)
...
done: saved=... miss=... skip=...
```

`miss` 常见原因：设备上还没有对应 PNG（需先 `uploadfs`）、bake 失败、或路径不一致。`skip` 仅在 `--new` 时出现。

### 之后

把拉回的 `.rgb565` 一并提交进仓库；用户烧录 LittleFS 后无需再现场烘焙。

更完整的背景与性能说明见：`docs/dev/images.md`。

## LS027 USB 实时预览（`ls027_preview.py`）

当前固件已移除 LS027 的 USB 预览接收端，`scripts/ls027_preview.py` 暂时无法向设备推送画面。
