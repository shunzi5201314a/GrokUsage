# Changelog

All notable changes are documented here.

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
