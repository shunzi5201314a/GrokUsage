# GrokUsage

[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
[![Windows CI](https://github.com/shunzi5201314a/GrokUsage/actions/workflows/windows-ci.yml/badge.svg)](https://github.com/shunzi5201314a/GrokUsage/actions/workflows/windows-ci.yml)

一个用 **C++20 / Win32 / GDI+ / WebView2** 实现的 Windows 悬浮窗，直接显示 `grok.com/dashboard/usage` 当前数据：

- **Weekly included usage**：当前共享周池已用百分比
- **Resets**：本次重置时间（本地时区）+ 每秒倒计时
- **本周期已用 Tokens**：本重置周期 `Total` token 总量（大字 + 精确数字），以及其中 `Included` 的数量
- **两种显示模式**：完整模式 / 极简模式（悬停 0.85 秒展开），在右键菜单「显示模式」里切换

## 下载

从 [GitHub Releases](https://github.com/shunzi5201314a/GrokUsage/releases) 下载 `GrokUsage-v0.1.1-win-x64.zip`。压缩包内包含 `GrokUsage.exe`、`WebView2Loader.dll`、`README.md`、`LICENSE` 和 `THIRD_PARTY_NOTICES.md`。解压后在 Windows 10/11 x64 上直接运行 `GrokUsage.exe`。

界面预览（真实账号数据，2026-12-25 15:33 CST 截图）：

![GrokUsage 悬浮窗](docs/preview.png)

极简模式（**80×40**，左半是圆形进度环、百分比数字在环内；右半显示重置时间。连续停留 0.85 秒才展开上面的完整界面，移出自动收回）：

![GrokUsage 极简模式](docs/compact_preview.png)

## Watcher 应用图标

![Cursor 原图标 + Watcher 眼睛](docs/watcher_icon_preview.png)

直接以本机 `D:\cursor\Cursor.exe` 的原版图标为底图（Cursor 3.36.4），**只加一只青蓝观察眼**：

- 不重绘 Cursor 标志、不加 W、不加 `WATCHER` 字标、不改配色。
- 眼睛放在图标**右下角**的深色留白处，作为一枚小青蓝观察眼徽记；白色折面、圆角背景和透明轮廓保持原样，只在眼睛很小的覆盖范围内叠加抗锯齿边缘与轻微眼眶阴影。
- `D:\cursor\Cursor.exe` 本身只读，未被修改（SHA-256 校验前后一致）。
- 主文件：[resources/watcher.ico](resources/watcher.ico)（约 50 KB）
- 包含原始图标的 9 个尺寸：`16 / 20 / 24 / 32 / 40 / 48 / 64 / 128 / 256`（32 位 RGBA，PNG 压缩 ICO）
- 已嵌入 `GrokUsage.exe` 的 Win32 图标资源（ID `101`），用于资源管理器文件图标、窗口类图标和系统托盘图标
- 未修改的原始 9 帧备份：[resources/cursor-original.ico](resources/cursor-original.ico)
- 透明 256px 预览：[docs/watcher_icon_256.png](docs/watcher_icon_256.png)
- 生成脚本：[tools/make_watcher_icon.py](tools/make_watcher_icon.py)（读取原始帧备份，仅在右下角叠加眼睛；Pillow + numpy）

## 开源与许可证

项目以 **MIT License** 开源，仓库地址：<https://github.com/shunzi5201314a/GrokUsage>。
开源规划与发布记录见 [docs/OPEN_SOURCE_PLAN.md](docs/OPEN_SOURCE_PLAN.md)。

- 项目源码使用 MIT（见 [LICENSE](LICENSE)）。
- 第三方组件（nlohmann/json、Microsoft WebView2 SDK）遵循各自许可，见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
- **当前应用图标**基于 Cursor 原图标加眼睛，属于第三方品牌素材，**不在 MIT 授权范围内**；项目所有者已确认公开仓库及 Release 沿用当前图标，相关权利归原权利人所有，与本项目无隶属或背书关系。
- 真实账号用量截图随仓库公开；如不希望暴露用量，可自行删除 `docs/` 中对应截图。
- 安全与漏洞报告方式见 [SECURITY.md](SECURITY.md)，贡献指南见 [CONTRIBUTING.md](CONTRIBUTING.md)。

## 当前已验证的真实数据

2026-12-28 10:52（Asia/Shanghai）合并数据源后的实测快照（周额度与 Tokens 来自**同一个**已登录的 grok.com 仪表盘会话）：

| 项目 | 值 | 来源 |
|---|---|---|
| Weekly included usage | `39.66%`（界面四舍五入显示 `40%`） | 仪表盘 `usage-status` 的 `weeklyIncludedUsage.usedCents / budgetCents`，与仪表盘页面同源 |
| Resets | `2026-12-30 15:54`（本地时间） | 同一响应的 `weeklyIncludedUsage.resetsAt` = `2026-12-30T07:54:48.383Z` |
| 本周期已用 Tokens（Total） | `457,906,542` | 仪表盘日用量接口 `query-daily-usage` 的 `totalTokens` |
| 其中 Included Tokens | `445,035,507` | 同响应 `totalIncludedTokens` |

> 数据实时变化；上表是一次实测快照，悬浮窗每 60 秒自动刷新。

### 口径核对（重要）

- 周额度重置周期由 `usage-status` 返回为 `[2026-12-23T07:54:48.383Z, 2026-12-30T07:54:48.383Z)`（毫秒级），悬浮窗把**完全相同**的起止时间传给仪表盘的日用量查询接口。
- 周额度百分比 = `usedCents * 100 / budgetCents`。实测 10:46 UTC+8 时接口返回 `usedCents=6366`、`budgetCents=16159`（39.39%），同一时刻页面 DOM 显示 `Weekly included usage 39%`、`Grok Build 37%`、`Grok Bot 2%`，接口原始 `weeklyIncludedUsageByProduct` 为 `cursor 6098`、`grok-bot 268`、`grok-app-builder 0`。
- 不能用 UTC 自然日取整：以 2026-12-25 校验为例，按 `Dec 23 00:00 → Dec 30` 会得到 `592,857,106`，比真实周期多 2 亿多（包含重置前 07:54 之前的用量）。精确周期查询得到 `375,192,513`，其中 `Included 362,321,478`。
- 作为交叉核对，按仪表盘默认的月范围查询得到 `1,956,273,961 / Included 1,906,765,057`，与页面 DOM 上显示的值 **逐位一致**。
- 悬浮窗大字 `本周期已用 Tokens` 显示的是 **Total**（包含所有 usageType：included / on_demand / free 等）；右侧 `Included` 是 Total 的子集，**不是**额外再加一次。
- 重置后旧的 tokens 会自动清除；如果刷新失败但本周期已有旧值，会保留并明确标注 `旧数据` / `需重新登录`。

## 使用

直接双击运行：

```text
GrokUsage.exe
```

- 当前工作区里的 WebView2 登录会话已经建立，**在本机直接运行即可**读取真实数据，无需重复登录。
- 窗口可拖动；默认置顶、无任务栏按钮、带系统托盘图标。
- 支持每显示器 DPI：在 100% / 125% / 150% 等缩放显示器上，按钮绘制、悬停和点击命中区域使用同一套物理像素坐标；从高 DPI 副屏启动或跨屏拖动时会按当前显示器 DPI 重算尺寸。
- 标题栏四个按钮（从左到右）：
  - ↻ 立即刷新
  - ⋯ 打开菜单（与右键菜单相同）
  - — 隐藏悬浮窗
  - × 退出程序
- **左键单击托盘图标**：显示 / 隐藏悬浮窗。
- **右键悬浮窗或托盘图标**：菜单包含
  - 立即刷新
  - 显示模式 → 完整模式 / 极简模式（悬停 0.85 秒展开）
  - 窗口置顶（勾选切换）
  - 开机自动启动（勾选切换，写 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`，默认关闭）
  - 自动刷新间隔：30 秒 / 60 秒 / 5 分钟
  - 登录 / 重新登录 Grok 仪表盘（周额度和 Tokens 共用这一个登录会话）
  - 在浏览器中打开 Usage 页面
  - 隐藏悬浮窗 / 显示悬浮窗 / 退出
- 隐藏后程序仍在托盘运行；要完全退出请用菜单里的「退出」。

### 显示模式

**右键菜单 →「显示模式」** 可随时切换，默认保持完整模式，选择会写入配置：

- **完整模式**：当前界面，380×312（逻辑像素），始终显示百分比、重置时间、倒计时、tokens 与顶部按钮。
- **极简模式**：**80×40（逻辑像素）**，左右各 40px。左半用**圆形进度环**展示周用量进度，百分比数字（如 `36%`）放在圆环中心，环的颜色随用量阈值变化；右半只显示重置时间，两行分别是 `MM-DD` 和 `HH:MM`（如 `12-30` / `15:54`）。不显示标题、按钮、进度条、倒计时或 tokens。
  - 鼠标进入极简卡片后需**连续停留 0.85 秒**才自动展开为完整界面；中途移出会重置计时，只是路过或快速划过不会误展开。
  - 展开后可正常点击顶部按钮、刷新、打开菜单；鼠标移出完整界面 → 自动收回极简卡片。
  - **拖动**：极简模式下，无论从静止的极简卡片还是悬停展开的完整界面开始拖动，都必须实际移动鼠标超过系统拖动阈值（约 4px）才会进入拖动；**只是单击背景不会移动或缩小悬浮窗**，悬停展开的完整界面会保持原位。进入拖动后立即缩回到**极简尺寸**，并以极简卡片本身作为拖动轮廓（落在指针下方）；松手位置就是最终停放位置，不会再跳到另一个位置。松手后卡片会保持停在该位置，鼠标离开后再次移入并停留 0.85 秒才恢复悬停展开。
  - 完整模式拖动时保持完整界面尺寸不变。
  - 悬停展开时若菜单已打开，不会因鼠标移到菜单上而收起。
  - 在极简模式下点「隐藏」或单击托盘隐藏后，再次显示仍是极简卡片；需要长期完整显示时切回「完整模式」。

## 登录与会话

周额度（百分比、重置时间、分产品占比）和本周期 Tokens 都来自同一个已登录的 grok.com 仪表盘会话，**只需要登录一次**：

- 程序内嵌 **WebView2**（使用 Windows 自带的 Edge WebView2 Runtime），登录状态保存在独立目录 `userdata\webview\EBWebView`。
- 它**不读取、不复制、不修改**你日常 Edge / Chrome 的配置或 Cookie。
- 需要重新登录时：右键菜单 →「登录 / 重新登录 Grok 仪表盘」→ 在弹出窗口完成 Google / X 登录（如果 X 要求“授权应用”，需要你本人确认一次）。登录成功回到 `grok.com/dashboard/usage` 后悬浮窗会自动刷新。
- `userdata\webview` 内含登录会话，**请勿分享或上传该目录**。删除 `userdata\webview` 相当于退出登录（下次需要重新登录）；程序不会去删它。
- 周额度改由仪表盘自己的 `usage-status` 接口获取（与仪表盘页面显示的百分比同源），Tokens 使用同一会话调用 `query-daily-usage`。**不再需要官方 Grok CLI，也不读写 `%USERPROFILE%\.grok\auth.json`**；因此不会再出现“网页已登录、周额度却提示要登录 CLI”的分裂状态。
- 只有仪表盘会话确实过期或缺失（401/403、登录 HTML、隐藏页停在登录页）时才会提示登录；网络错误、5xx 或响应字段异常只提示暂不可用，不会被误判为退出登录。

## 数据接口（均为当前仪表盘实际使用的接口）

### 1. 周额度与重置时间

在已登录的隐藏 WebView2 页面里同源调用（Cookie 自动携带）：

```
GET https://grok.com/dashboard/api/dashboard/v2/usage-status?scope=user
Accept: application/json
```

读取 `weeklyIncludedUsage.{usedCents,budgetCents,periodStart,resetsAt}`：百分比 = `usedCents * 100 / budgetCents`，重置时间取 `resetsAt`；`weeklyIncludedUsageByProduct[]` 提供分产品 `cents`，按同一预算换算后在悬浮窗底部显示（例如 `Build 38% · Bot 2% · App Builder 0%`）。响应中的 `monthlyUsage`、`weeklyIncludedStatus` 等字段本程序不使用。

### 2. 本重置周期 tokens

在同一个隐藏 WebView2 页面里同源调用（Cookie 自动携带）：

```
POST https://grok.com/dashboard/api/dashboard/v2/query-daily-usage
Content-Type: application/json

{
  "scope": "user",
  "startTime": "2026-12-23T07:54:48.383Z",   // 取自第 1 步的 periodStart
  "endTime":   "2026-12-30T07:54:48.383Z",   // 取自第 1 步的 resetsAt
  "groupBy": ["usageType"],
  "filters": {},
  "topN": 20
}
```

读取响应的 `totalTokens` 与 `totalIncludedTokens`（`availability == "available"` 才接受）。代码块里的 `//` 注释仅用于说明，实际请求体不含注释。

### 3. 响应解析的防错

- 401/403、被重定向成登录 HTML、`availability != "available"`、缺少 `weeklyIncludedUsage`/`usedCents`/`budgetCents`、周期无效、缺少 `totalTokens`、`included > total`、非 JSON、HTTP 非 200：都不会被当成 0 显示，而是显示提示并保留/标注旧数据。
- 只有接口返回合法的 `0` 时才显示 0（新周期 `usedCents=0, budgetCents=0` 视为 0%）。
- 只有仪表盘会话确实被拒绝/缺失（401/403、登录 HTML、隐藏页停留在登录页）时才提示「需要登录 Grok 仪表盘」；网络错误、5xx、字段异常只提示暂不可用。

> 注：上述仪表盘接口是官方产品内部使用的非公开 API，没有稳定性承诺，未来改版可能需要更新解析。解析逻辑已隔离在 `src/dashboard_usage_parse.cpp`。

## 构建

环境：Windows 10/11 x64、Visual Studio 2026（MSVC C++20）、Windows SDK 10.0.26100 或更新、CMake 3.20+、已安装 Edge WebView2 Runtime（Windows 11 通常自带）。本机验证环境为 VS 18.12 / CMake 4.2.1 / Windows SDK 10.0.26100。

依赖已内置，无需联网拉包：

- `third_party/WebView2/`：WebView2 SDK 1.0.1264.42（头文件 `WebView2.h`、`WebView2Loader.dll/.lib`，x64）
- `third_party/nlohmann/json.hpp`：nlohmann/json v3.11.3（MIT，许可证见同目录 `LICENSE.MIT`）

```powershell
cd <GrokUsage 项目目录>
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release --parallel 4
ctest --test-dir build -C Release --output-on-failure
```

- 构建产物 `GrokUsage.exe` 直接输出到项目根目录（CMake 目标属性指定），后构建步骤会把 `WebView2Loader.dll` 复制到同目录。
- 运行时需要 `GrokUsage.exe` 和 `WebView2Loader.dll` 在同一目录；若移动程序请一起移动。
- 程序使用静态 MSVC 运行库（`/MT`），不需要额外安装 VC++ Redistributable。
- 内存占用的大头是 Edge WebView2 的隔离浏览器运行时（本机实测登录目录约 590 MB，主要用于 Chromium 缓存/运行时数据，不是 UI 进程内存）；不需要 tokens 面板时可只保留主进程。 
- 通用快捷键：菜单「立即刷新」会同时刷新周额度和本周 tokens。

## 测试

```text
GrokUsageTests 已由 CTest 执行（1/1 passed）
```

测试不在 `GrokUsageTests` 中访问真实网络：

- ISO-8601（UTC `Z` / `+08:00`）↔ Unix ms 互转
- token 缩写、千分位、倒计时格式化
- 使用真实响应脱敏后的回归 fixture `tests/fixtures/daily_usage_cycle.json`：断言 `375192513` / `362321478`
- 月总量 `1956273961` / `1906765057` 的字段解析
- 周额度 `usage-status`：`usedCents/budgetCents` 百分比、周期起止、分产品占比、字符串化 int64、预算为 0、401/403/HTML 登录页、缺字段、`availability=unavailable`、非 JSON、HTTP 503 等边界
- Tokens：新周期 0 值、字符串化 int64、401/403/HTML 登录页、缺字段、`included > total`、`availability=unavailable`、非 JSON、HTTP 503 等边界

另外做过真实运行验证：

- **2026-12-28 合并数据源后只使用已登录的 WebView2 会话实测**（无需 Grok CLI）：`weekly_percent=39.66`，`tokens_total=457906542`，`tokens_included=445035507`，`need_login=false`
- `GrokUsage.exe` 从已登录的 WebView2 配置端到端读取：`weekly=31%`，`tokens_total=375192513`，`tokens_included=362321478`
- 手动刷新后数值前进（实测 `375462666` / `362591631`，说明不是静态缓存）
- 隐藏/显示切换、置顶切换、托盘图标存在、开机启动写入并删除注册表项（测试完保持关闭），均通过
- 在 **125% 缩放的副屏（DPI=120，窗口 475×390 物理像素）** 上用真实 Win32 鼠标消息测试四个顶部按钮：刷新按钮使更新时间前进、隐藏按钮生效、托盘左键恢复显示、菜单按钮弹出真实 `#32768` 菜单并可取消、关闭按钮正常退出进程；卡片背景仍返回 `HTCAPTION` 可拖动。脚本见 `tests/manual_ui_smoke.py`（需在 `GROKUSAGE_DEBUG=1` 启动的测试实例上运行，末尾会点击关闭按钮）。
- 极简模式在 100% 与 DPI=120 下测试：80×40 逻辑像素 → **80×40 / 100×50** 物理像素；左侧圆形进度环内百分比清晰、右侧两行显示 `MM-DD` / `HH:MM`。真实鼠标进入后 **0.5 秒仍不展开**，连续停留过 **0.85 秒门限**后展开完整界面（回归测得约 1.01 秒，含测试移动与 80ms 轮询开销），顶部按钮恢复可点击，移出自动收回；切回完整模式及 `compact_mode` 持久化均通过。脚本见 `tests/manual_compact_smoke.py`（会在测试中短暂移动并恢复真实鼠标，运行后应用保持完整模式）。
- 极简模式拖动回归：悬停展开后**单击背景不缩小、不移动、不改变展开状态**；按住背景并移动超过拖动阈值后才变为极简卡片 80×40（125% 下 100×50）并跟随鼠标（全程维持极简尺寸）→ 松手后停在最终位置不跳动、配置保存的坐标等于卡片最终左上角；鼠标仍在卡片内时不会立刻重新展开，移出再移入并停留 0.85 秒才恢复展开。完整模式背景仍返回 `HTCAPTION` 使用原生完整尺寸拖动。脚本见 `tests/manual_drag_smoke.py`。
- 放大后 OCR 校验了最终窗口文字：`375,462,666 tokens`、`Included 362.59M`、`Resets 2026-12-30 15:54`
- 极简卡片截图为实际 **80×40** 像素：左侧圆形进度环的外径约35px，中心20px处显示百分比，环不越过中间分隔线；右侧日期/时间两行位于 x=46–75，均在各自40px半区内，没有标题、按钮或 tokens。
- 图标校验：`resources/watcher.ico` 可由 Pillow 正常打开，包含 9 个 RGBA 帧（16–256）；逐帧对比 Cursor 原始备份，RGB 差异仅在**右下角眼睛徽记**（256px 下为 `(178,187)–(248,229)`），所有尺寸的 alpha 通道逐像素完全一致（透明圆角轮廓未改变）；用 `ExtractAssociatedIcon` 从最终 exe 提取的 32×32 图标与生成 ICO 的 32px 帧逐像素一致；`D:\cursor\Cursor.exe` 校验前后 SHA-256 均为 `390E3CFDF58E2DE2374B682FB0B8E48ADB862B77002FD2846341D90F2F0316CF`，确认未被修改。

## 文件结构

```text
GrokUsage/
├─ GrokUsage.exe                 # 最终可执行程序（x64）
├─ WebView2Loader.dll            # 必需，和 exe 同目录
├─ CMakeLists.txt
├─ README.md
├─ docs/preview.png              # 完整模式真实运行截图
├─ docs/compact_preview.png      # 极简模式真实运行截图
├─ docs/watcher_icon_256.png      # Cursor 原图标 + 眼睛（透明 256px）
├─ docs/watcher_icon_preview.png  # 原图标/加眼图标/实际尺寸预览
├─ resources/
│  ├─ watcher.ico                 # Cursor 原图标 + 眼睛（9 帧，嵌入 exe）
│  ├─ cursor-original.ico         # 未修改的 Cursor.exe 原图标 9 帧备份
│  ├─ watcher-256.png             # 256 预览
│  └─ watcher.rc.in               # CMake 配置的图标资源脚本模板
├─ src/
│  ├─ main.cpp                   # 托盘 + 定时刷新 + 状态协调
│  ├─ widget_window.{hpp,cpp}    # 原生 Win32 窗口 + GDI+ 绘制 + 菜单
│  ├─ web_session.{hpp,cpp}      # WebView2 隐藏页 + 登录弹窗 + 同源 JS fetch
│  ├─ dashboard_usage.{hpp,cpp}  # 同一 WebView2 会话查询周额度与本周 tokens
│  ├─ dashboard_usage_parse.{hpp,cpp} # 纯函数响应解析（周额度 + tokens）
│  ├─ settings.{hpp,cpp}         # 配置持久化 + HKCU Run
│  ├─ app_state.hpp / common.hpp
│  ├─ app_resource.h             # IDI_WATCHER_ICON = 101
├─ tests/
│  ├─ test_core.cpp
│  ├─ manual_ui_smoke.py          # 真实窗口按钮/DPI 回归（手动运行）
│  ├─ manual_compact_smoke.py     # 极简/悬停/完整模式回归（手动运行）
│  ├─ manual_drag_smoke.py        # 极简模式拖动尺寸/最终落点回归（手动运行）
│  └─ fixtures/daily_usage_cycle.json
├─ third_party/                  # nlohmann/json + WebView2 SDK
├─ tools/make_watcher_icon.py    # 在 Cursor 原图标右下角叠眼睛的生成源码
├─ userdata/webview/             # 已登录的隔离 WebView2 配置（勿分享，可不随源码分发）
├─ docs/
│  └─ OPEN_SOURCE_PLAN.md         # GitHub 开源规划与发布前检查清单
└─ build/                        # CMake 生成物（可删）
```

## 配置与隐私

- 配置：`%LOCALAPPDATA%\GrokUsage\config.json`（窗口位置、置顶、刷新间隔、开机启动状态、`compact_mode` 显示模式）。
- 窗口位置/设置改变时自动保存；首次启动在屏幕右下角。
- 不发送任何遥测；程序自身的业务请求只访问 `grok.com`（WebView2 加载该页面所需的资源由 grok.com 页面决定），不包含升级检查。
- 程序没有后台服务、没有安装驱动、不写系统目录，不需要管理员权限（写入的只有：程序目录下的 `userdata\webview` WebView2 数据、`%LOCALAPPDATA%\GrokUsage\config.json`，以及用户手动勾选开机启动时的 `HKCU\...\Run\GrokUsage`）。
- 开发诊断（默认关闭）：设置环境变量 `GROKUSAGE_DEBUG=1` 会在 `%TEMP%` 写入 `grokusage-state-debug.json`（只含百分比/token 计数/状态，不含令牌或 Cookie）和 `grokusage-token-debug.json`（接口响应用于排查）。不需要时不要开启。
- 换机器/重新分发：只分发源码和构建产物即可；不要带上 `userdata\webview`，新用户第一次用菜单登录一次。

## 许可证

GrokUsage 自有源代码以 [MIT License](LICENSE) 发布，Copyright (c) 2026 GrokUsage contributors。
第三方组件、Cursor 衍生图标与相关商标不包含在该 MIT 授权中，详见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
