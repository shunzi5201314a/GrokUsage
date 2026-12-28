# Changelog

All notable changes are documented here.

## [0.1.1] - 2026-12-28

### Changed

- 周额度与 Tokens 合并到同一个 grok.com 仪表盘登录会话：周额度改从仪表盘自身调用的 `usage-status` 接口读取（`weeklyIncludedUsage.usedCents / budgetCents`、`periodStart` / `resetsAt`、`weeklyIncludedUsageByProduct`），Tokens 继续使用同一会话的 `query-daily-usage`；不再依赖 Grok CLI，也不再读写 `~/.grok/auth.json`。
- 右键菜单移除「登录 / 重新登录 Grok CLI（周额度）」，只保留统一的「登录 / 重新登录 Grok 仪表盘」；两个数据源现在一次登录即可同时恢复。
- 清理 WinHTTP / CLI OAuth 相关代码（`grok_billing`、`grok_auth_store`、`http_client`）。

### Fixed

- 修复“已登录却提示需要登录”：旧版周额度依赖独立的 Grok CLI 凭证，网页会话有效时也可能因 CLI refresh token 失效（`invalid_grant`）而误报；现在周额度与 Tokens 共用同一仪表盘会话与同一登录状态。
- 修复极简模式悬停展开后“单击界面悬浮窗就移动”的问题：背景按下现在只记录为待拖动，鼠标移动超过系统拖动阈值后才缩回极简卡片并开始拖动；普通单击不会缩小、移动或改变展开状态。
- 只有仪表盘会话确实缺失或被拒绝（401/403、登录 HTML、隐藏页停在登录页）时才提示登录；网络错误、5xx、字段异常不再被误判为未登录。
- 新增 `usage-status` 周额度解析的单元测试（百分比、周期、分产品占比、0 预算、登录页/401/403、缺字段、非 JSON、503 等边界）。

## [0.1.0] - 2026-12-25

### Added

- Initial public release of GrokUsage.
- Native C++20 / Win32 / GDI+ floating widget for Windows.
- Weekly included usage percentage, reset date/time and countdown.
- Current-cycle total and included token display via the signed-in Grok dashboard.
- Official Grok CLI OAuth billing endpoint integration (weekly quota).
- Full mode and minimal mode:
  - minimal 80×40 card with circular progress ring and percentage inside;
  - reset date/time in the right 40px;
  - expands to the full view after 0.85 s of continuous hover;
  - compact-mode dragging stays at compact dimensions and uses the final drop position.
- Tray icon/menu, always-on-top, configurable refresh interval and optional HKCU startup entry.
- Per-monitor DPI support (tested at 100% and 125% scaling).
- Parser tests and manual UI regression scripts.
- Watcher eye in the bottom-right corner of the Cursor-derived application icon.
- MIT license for project code; third-party notices in `THIRD_PARTY_NOTICES.md`.
