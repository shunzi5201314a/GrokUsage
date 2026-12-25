# Security Policy

GrokUsage handles locally stored login state for the user's own Grok session.
Please do not post any of the following in public issues or discussions:

- `userdata/` WebView2 profile contents or cookies
- `%USERPROFILE%\.grok\auth.json`, access tokens, refresh tokens or JWT payloads
- `%TEMP%\grokusage-token-debug.json` / `grokusage-state-debug.json` without redaction
- Cursor/Cursor token databases or any `grep` output containing credentials

## Reporting

Use GitHub's **Private vulnerability reporting** for this repository if available.
If it is not enabled yet, contact the repository owner through GitHub without
attaching credentials or personal usage data.

Please include a minimal reproduction, affected version and the impact.

## Development notes

`GROKUSAGE_DEBUG=1` is opt-in and writes dashboard responses to `%TEMP%` for
troubleshooting. Do not enable it while screen sharing and do not attach the
resulting files to public reports without redacting usage details.
