# Tickora

![Tickora: your portfolio, explained. Analysis only, never trades.](docs/preview.png)

A free, open-source market app for retail investors. Import your portfolio, see how it is doing,
research stocks and news, and ask an AI to explain things, using a model on your own computer or your
own API key.

**Tickora only analyses. It never places orders, has no account, and sends no telemetry.**

Pages in the sidebar: **Today** (⌘1), **Portfolio** (⌘2), **Markets** (⌘3), **News** (⌘4) and **Ask Tickora** (⌘5),
plus **Settings** (⌘,). Search any stock or ask a question from the ⌘K field on every page; a stock opens on its own page.
The watchlist sits under the pages in the sidebar. The old F-keys (F1–F5, F9) still work.

## Download (macOS, Apple Silicon)

1. Get `Tickora-<version>-arm64.dmg` from the [Releases](../../releases) page
   (or from the latest run of the **Build** workflow, artifact `Tickora-macOS-arm64`).
2. Open the DMG and drag **Tickora** into **Applications**.
3. This test build is not signed by Apple, so the first launch is blocked:
   - Open Tickora once. When macOS says it cannot verify the developer, press **Done**.
   - Open **System Settings › Privacy & Security**, scroll to *"Tickora was blocked…"* and press **Open Anyway**.
   - Open Tickora again and press **Open**. You only do this once.
4. When Tickora first saves a key, macOS asks whether Tickora may use the keychain. Press **Always Allow**.
   (Each new test build is signed differently, so macOS may ask once more after an update.)

Requires macOS 12 or later. Intel Macs are not built yet.

## Set up (Settings, ⌘,)

Every connection works the same way: pick it, fill in at most a couple of details, press **Test**
(you get a plain answer such as *"Works: 42 models available"*), then **Save**. **Remove** deletes the stored key.

- **AI engine**: Tickora detects **Ollama** and **LM Studio** running on this Mac, or any other OpenAI-compatible
  local server. Or add your own key for OpenAI, Anthropic, Gemini, Groq, OpenRouter or DeepSeek. Pick one default
  model; models marked `tools ✓` can read your portfolio, quotes and news.
- **What the AI can see**: tick holdings, watchlist and transaction history. With a cloud AI, ticked data goes to
  that company when the AI uses it; with a local model it stays on your Mac.
- **Brokers** (holdings import only): Zerodha, Upstox, Groww, Angel One, Dhan. Zerodha and Upstox open the broker's
  own sign-in page; set your developer app's redirect URL to `http://127.0.0.1:5010/callback`. Indian broker
  sessions end daily; one click signs you back in. Or import a holdings/tradebook CSV.
- **Market data**: free delayed prices out of the box (Yahoo Finance public endpoints). Optional keys:
  Alpha Vantage, Finnhub, Polygon, Tiingo, FRED.
- **News**: presets for India, Global and Crypto, plus your own RSS/Atom feeds (with **Test**).
- **AI tools (MCP servers)**: add a server by web address or as a local program. Its tools are listed in plain words
  with on/off switches. Tools that trade or change things are blocked and cannot be switched on.
- **Privacy & appearance**: app PIN, keys in the macOS keychain, delete all data, light/dark look, text size,
  lakh/crore or million/billion numbers.

## Testing guide

A quick pass that touches every part. Use `tickora/samples/sample-holdings.csv` if you don't want to use a real account.

| Area | Try | Expect |
| --- | --- | --- |
| First launch | Open the app | Settings opens because no AI is chosen yet; footer shows `TELEMETRY: OFF` and `KEYS: SYSTEM KEYCHAIN` |
| Local AI | Start Ollama (`ollama pull qwen2.5:7b`) or LM Studio's server, press **Check** | "Works: N models available"; pick it as default |
| Cloud AI | **Add** a key for one provider, **Test**, **Save**; then **Remove** | Test names the model count; Remove deletes the key from the keychain |
| Import | Portfolio › **Import holdings** › the sample CSV | 5 holdings with live (delayed) prices, allocation donut, concentration note |
| Broker | Settings › Brokers › **Add broker** › Zerodha/Upstox/Groww/Angel One/Dhan › **Sign in** then **Sync** | Holdings appear under that broker; nothing can be ordered |
| Stock | F3, search "Infosys" | Price, chart with ranges, key numbers, profile and news |
| News | F4, switch the filter to *About my holdings* | Headlines mentioning your holdings |
| Ask AI | F5, press *How concentrated is my portfolio?* | The answer cites tool calls (portfolio, quotes); disclaimer is shown |
| MCP | Settings › AI tools › add e.g. `npx -y @modelcontextprotocol/server-filesystem ~/Documents` | Tools listed; write tools show **BLOCKED · CHANGES THINGS** |
| Privacy | Set an app PIN, restart; then **Delete all data** | PIN asked on start; Delete closes the app, and on reopen keys, holdings and settings are gone |

Report problems in this repository's Issues with the steps and what you saw. Do not paste API keys.

## Updates

Tickora updates itself. In **Settings › About**, press **Check for updates**, then **Install**. Tickora downloads the
new DMG from this repository's Releases, checks it against the release's SHA-256 file, checks that it really is
Tickora (bundle ID, version, intact signature), swaps it in and restarts. Your settings, keys and holdings stay.
By default it also checks quietly at start-up and shows **UPDATE … READY** in the footer; switch that off in
Settings. The check sends nothing about you or your portfolio. Keep Tickora in **Applications** so it can replace itself.

After an update, macOS may ask once more whether Tickora may use the keychain (test builds are not signed by Apple).

**Publishing a version:** set the version in `tickora/CMakeLists.txt` (`project(Tickora VERSION x.y.z)`), push, then
push a tag `vx.y.z`. CI builds the DMG and publishes the release; every Tickora with update checks on sees it.
A tag with a suffix (`vx.y.z-beta1`) becomes a test build, offered only to people who tick **Include test builds**.
The updater can only see releases while this repository is public.

## Design checks

UI changes follow the checks in `.claude/skills/tickora-ui-checks/SKILL.md`. Part of them run automatically:
`Tickora --size 1120x720 --load-csv tickora/samples/sample-holdings.csv --screenshots <dir>` saves every page,
writes `<dir>/audit.txt` and exits with an error if anything scrolls sideways, a button's text doesn't fit, a
control can't take keyboard focus, or text is thinner or smaller than allowed. CI runs this on Linux and macOS.

## Build from source

Needs CMake ≥ 3.21, Ninja and Qt 6.5+ (Widgets, Network, Charts, Concurrent).

```sh
cmake -S tickora -B build -G Ninja -DCMAKE_PREFIX_PATH=/path/to/Qt/6.8.3/macos
cmake --build build
QT_QPA_PLATFORM=offscreen ./build/tickora_tests     # unit tests
open build/Tickora.app                              # macOS
```

The **Build** GitHub Actions workflow builds, tests and packages the DMG; pushing a tag `v*` attaches it to a release.

## Not in this version

CDSL/NSDL statement (PDF) import, MCP servers that need an OAuth sign-in, Intel Mac and Windows builds,
and the "Advanced" features from the plan.

## Data and responsibility

Prices are delayed and come from public sources that may change or have their own terms; check them before relying on them.
Tickora's AI explains and analyses; it is not investment advice. For personal advice, consult a SEBI-registered investment adviser.

## License

GNU AGPL-3.0, see `LICENSE`. Tickora is built from FinceptTerminal by Fincept Corporation and is not affiliated
with it; see `NOTICE.md`.
