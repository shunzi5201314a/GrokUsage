# GrokUsage GitHub 开源规划与发布记录

> 状态（2026-12-25）：已公开发布 **v0.1.0**。
> 仓库：<https://github.com/shunzi5201314a/GrokUsage>
> Release：<https://github.com/shunzi5201314a/GrokUsage/releases/tag/v0.1.0>
>
> 发布决策：公开账号 `shunzi5201314a`；许可证 **MIT · GrokUsage contributors**；项目所有者确认公开仓库与 Release 沿用当前 Cursor 衍生图标，并保留当前真实用量截图。

## 1. 开源目标

把 GrokUsage 发布为一个轻量、可自行构建、默认保护用户隐私的 Windows 开源小工具：

- 原生 C++20 / Win32 / GDI+ 悬浮窗
- 显示 Weekly included usage、重置时间、本周期 tokens
- 完整模式 / 80×40 极简模式（圆形进度环、0.85 秒悬停展开）
- 不内置服务端、不收集遥测，用户数据只留在本机

首个公开版本为 `v0.1.0`（已发布）。

## 2. 公开发布前检查与已决策事项

### 2.1 Cursor 图标的再分发风险（已决策：保留当前图标）

**决策记录：** 项目所有者在发布前被明确提示该风险后，选择在公开仓库和 Release 中继续使用当前图标。图标含 Cursor 原图标派生素材，**不在 MIT 许可范围内**；在 `THIRD_PARTY_NOTICES.md` 中单独声明，不应被下游误认为可自由再许可的 MIT 素材。其他人再分发时请自行评估或替换。

当前图标的做法是：从本机 `D:\cursor\Cursor.exe` 提取原图标，在右下角叠加一只眼睛。用于自己电脑没问题，但 **Cursor 的图标是第三方品牌素材，不能直接当成项目自有 MIT 素材分发**。

原始建议方案（未采用，保留供后续改版参考）：

1. **推荐：换回自有图标**（例如最初设计的原创眼睛 + W，或重新设计一个不含 Cursor / xAI 商标的图标）
2. 保留 Cursor 本地图标作为不提交的个人皮肤；公开仓库的构建使用自有 fallback 图标
3. 先取得 Cursor 方明确许可，并在仓库里记下授权依据

如果选方案 1，需要同时替换：

- `resources/watcher.ico`
- `resources/watcher-256.png`
- `resources/cursor-original.ico`（不要公开提交）
- `docs/watcher_icon_preview.png`、`docs/watcher_icon_256.png`
- `docs/preview.png` / `docs/compact_preview.png` 中的旧图标

`Grok / GrokUsage` 名称涉及 xAI / Grok 商标；README 里应加一句 “Unofficial project, not affiliated with or endorsed by xAI, Cursor, or Microsoft.”，并且不要把项目说成官方产品。

### 2.2 真实账号数据截图与 fixture

- `docs/preview.png`、`docs/compact_preview.png` 是当前真实账号的用量截图（日期、百分比、token 数）。严格来说不是账号密码，但属于个人使用数据。本次发布按项目所有者的发布指令保留当前截图；若后续希望更严格匿名，建议换成 mock/demo 数据重新截图。
- `tests/fixtures/daily_usage_cycle.json` 是仪表盘聚合用量响应脱敏后的 fixture；顶层只有 `availability / startTime / endTime / totalContractedCost / totalTokens / totalIncludedTokens / series / other`，没有邮箱、userId、Cookie 或 token。建议保留前再检查一次，必要时换成纯合成数据。
- 绝不提交：`userdata/webview/`（已登录会话 Cookie）、`%LOCALAPPDATA%\GrokUsage\config.json`、`%TEMP%\grokusage-token-debug.json`、`%USERPROFILE%\.grok\auth.json` 以及任何 `Cursor` token / 缓存数据库。

公开前执行：

```powershell
git status --ignored
git add -n .
# 可选：gitleaks detect --source . --no-git
```

### 2.3 第三方许可

- `third_party/nlohmann/json.hpp`：已附 `LICENSE.MIT`，MIT，保留。
- `third_party/WebView2/`：WebView2 SDK 头文件、WebView2Loader.dll/lib 取自 Microsoft WebView2 SDK NuGet；当前仓库里没有单独的 SDK 许可文件。公开前加入 `THIRD_PARTY_NOTICES.md`，写清组件来源、版本、版权归属与 SDK 的再分发条款，并复核 `WebView2Loader.dll` 的再分发范围。
- 不要给第三方代码重新贴自己的 MIT 许可证；在 `THIRD_PARTY_NOTICES.md` 中单独列出。

### 2.4 非公开 API 声明

数据接口来自 Grok CLI / Grok 仪表盘内部使用的接口，不是有稳定性承诺的公开 API：
- 在 README 与 Release 说明中明确 “unofficial / internal APIs may change”
- 不承诺接口长期可用，不提供代登录、token 托管或账号共享能力
- 不接受或提交任何用户的登录凭证、cookie dump、token 日志

## 3. 许可证建议

- 主推：**MIT**。代码量小、依赖清晰，适合 Win32 小工具；需要增加根目录 `LICENSE`（版权人写你的名字或 GitHub 用户名，年份 2026）。
- 如果希望有明确专利授权条款：选 **Apache-2.0**，并加 `NOTICE`。
- 无论选哪个，许可证只覆盖你拥有的代码；第三方组件和品牌图标单独处理。
- 需要你确认两件事：**许可证选择**、**版权人署名**，确认后再加文件。

## 4. 仓库整理建议

### 提交进仓库

```text
GrokUsage/
├─ src/                      # C++ 源码
├─ third_party/              # 第三方头文件/DLL（附 NOTICE）
├─ tests/                    # 单元测试 + fixture；manual_*.py 作为人工回归脚本保留
├─ tools/make_watcher_icon.py
├─ resources/                # 自有 icon 与生成资源（公开版不要含 Cursor 原图标）
├─ docs/                     # 截图（最好用 demo 数据）、架构/开源规划
├─ CMakeLists.txt
├─ README.md
├─ LICENSE                   # 待用户确认
├─ THIRD_PARTY_NOTICES.md
├─ SECURITY.md
├─ CONTRIBUTING.md
├─ CHANGELOG.md
├─ .gitignore
└─ .github/
   ├─ workflows/windows-ci.yml
   ├─ ISSUE_TEMPLATE/bug_report.yml
   ├─ ISSUE_TEMPLATE/feature_request.yml
   └─ PULL_REQUEST_TEMPLATE.md
```

### 不提交 / 继续 ignore

- `build/`、`.vs/`、`*.pdb`、`*.ilk`、`*.obj`
- 根目录生成的 `GrokUsage.exe`、`WebView2Loader.dll` 副本
- `userdata/`（登录会话）、`scratch/`、`__pycache__/`
- 旧 `GrokWatch.exe`、任何个人截图/调试文件/凭证

当前 `.gitignore` 已覆盖 build、userdata、scratch；开源前再补 `/GrokUsage.exe`、`/WebView2Loader.dll`、`*.user`、`.env*`。

## 5. GitHub Actions CI 建议

工作流可在仓库整理阶段加为 `.github/workflows/windows-ci.yml`：

```yaml
name: Windows CI

on:
  push:
    branches: [main]
  pull_request:

jobs:
  build:
    runs-on: windows-latest
    steps:
      - uses: actions/checkout@v4
      - name: Configure
        run: cmake -S . -B build -A x64
      - name: Build
        run: cmake --build build --config Release --parallel 4
      - name: Test
        run: ctest --test-dir build -C Release --output-on-failure
      - name: Upload executable artifacts
        uses: actions/upload-artifact@v4
        with:
          name: GrokUsage-win-x64
          path: |
            build/GrokUsage.exe
            build/WebView2Loader.dll
```

注意：CMake 的输出属性会把 exe 放在项目根；CI 上传路径要以实际 configure 后的位置为准。`manual_*.py` 需要真实鼠标、桌面、debug 环境变量和窗口，只保留为人工回归，不在 CI 里运行。CI 不需要也不应该配置任何 Grok / Cursor 凭证。

公开仓库后建议开启：Actions 必需检查、Dependabot alerts、secret scanning、private vulnerability reporting。

## 6. GitHub 仓库设置

- 仓库名：`GrokUsage`
- 描述建议：`A native Windows floating usage widget for Grok — weekly quota, reset time, and cycle tokens.`
- Topics：`cpp`, `win32`, `gdiplus`, `webview2`, `windows`, `grok`, `desktop-widget`
- 默认分支：`main`；开启保护：PR + CI 必需（单人开发可先只在 Releases 前保护）
- Issues：开启；标签建议 `bug`, `enhancement`, `documentation`, `needs-triage`, `good first issue`
- 安全：开启 `Private vulnerability reporting`；`SECURITY.md` 说明不要公开贴 token、Cookie、auth.json、usage debug payload
- 可选：Discussions、Dependabot、CodeQL（C++ 支持有限，可先开 CMake / Actions 依赖更新）

## 7. 发布流程（首个版本 v0.1.0）

1. 完成 P0：图标、真实数据截图、许可、NOTICE（见上）
2. 整理 README：demo 截图、功能、系统要求、构建、首次登录、隐私、非官方声明、已知限制
3. 添加 `LICENSE`、`THIRD_PARTY_NOTICES.md`、`SECURITY.md`、`CONTRIBUTING.md`、`CHANGELOG.md`
4. 添加并验证 CI 工作流；在 `main` 上通过
5. `git init`（如需要）→ 首个 commit → 创建 GitHub repo → 推送 `main`
6. 打 tag `v0.1.0` → 创建 Release
7. Release 附件建议：
   - `GrokUsage-v0.1.0-win-x64.zip`：`GrokUsage.exe`、`WebView2Loader.dll`、`README.md`、`LICENSE`、`THIRD_PARTY_NOTICES.md`
   - `SHA256SUMS.txt`
8. 发布说明写清：Windows 10/11 x64、WebView2 Runtime、首次需要登录 Grok 仪表盘、`grok login` 用于周额度、非官方接口可能失效

## 8. 执行顺序（建议）

| 优先级 | 工作 | 产出 |
|---|---|---|
| P0 | 决定公开版图标方案；替换 Cursor 衍生图标与相关截图 | 无第三方商标的 icon / preview |
| P0 | 用 demo 数据重拍截图；复核 fixture 与仓库里无凭证 | 可公开的 README 素材 |
| P0 | 选许可证、写 LICENSE / THIRD_PARTY_NOTICES | 法律边界清晰 |
| P1 | 清理 `.gitignore`、加 SECURITY / CONTRIBUTING / PR 模板 | 仓库骨架 |
| P1 | 加 windows CI 并验证 CTest | 绿色 Actions |
| P1 | 创建 GitHub repo、push main | 对外可访问 |
| P2 | tag v0.1.0、Release zip、README 徽章 | 首个公开版本 |

## 9. 已确认的发布决策

- [x] 公开版图标：继续使用当前 Cursor 衍生图标（项目所有者确认，自担相关风险）
- [x] 许可证：MIT
- [x] 版权人署名：GrokUsage contributors
- [x] 截图：按项目所有者发布指令保留当前真实用量截图（无邮箱/账号 ID/凭证）
- [x] 已初始化 git、创建公开仓库并推送 `main`
- [x] 已创建 tag `v0.1.0` 并发布 Release
- [x] CI 工作流已加入（`.github/workflows/windows-ci.yml`）

发布产物：`GrokUsage-v0.1.0-win-x64.zip`、`SHA256SUMS.txt`。
