---
name: tickora-ui-checks
description: Design and polish checks for Tickora's UI (Qt desktop app, its icon, preview image and any web page). Use before committing any change to tickora/src/ui, tickora/src/core/Theme.cpp, the icon or docs/preview.png, and whenever asked to review how Tickora looks.
---

# Tickora UI checks

Tickora is a Qt 6 Widgets app with one stylesheet (`tickora/src/core/Theme.cpp`) and a small kit of
painted components (`tickora/src/ui/kit/`). The look comes from the approved "Tickora next generation"
design: macOS dark appearance (and a light variant), the system font (SF Pro on macOS) with tabular
figures, rounded cards, a blue accent, green up / red down. Cards stay dense and technical: charts,
tables, matrices and tiles carry the meaning, labels stay short, and the UI has no explainer paragraphs.
Definitions live in tooltips on metric labels.
Run every check below on a change before you call it done. Some are automatic; the rest you check by eye
on the screenshots.

## 1. Run the automatic audit

```sh
cmake --build build
for size in 1120x720 1280x800 1440x900; do
  QT_QPA_PLATFORM=offscreen ./build/Tickora --size $size \
    --load-csv tickora/samples/sample-holdings.csv --screenshots /tmp/shots-$size
  echo "$size: exit $?"; cat /tmp/shots-$size/audit.txt
done
QT_QPA_PLATFORM=offscreen ./build/tickora_tests
```

The screenshots cover every page (today, portfolio, markets, news, ask, stock, settings) and the two
setup sheets (setup.png, import.png).

The audit (`tickora/src/ui/UiAudit.cpp`) exits 1 and lists every problem. It checks:
- **Nothing scrolls sideways:** no visible horizontal scroll bar; page content no wider than the window.
  Pages have horizontal scrolling switched off, so content that is too wide is cut off; the audit reports that too.
- **Button text never wraps or clips:** every button is at least as wide as its text.
- **Focus ring:** every button can take keyboard focus.
- **No thin or tiny text:** nothing under 11px, no weight below Regular (400).

`1120x720` is the smallest window the app allows. It must pass. Fix the layout, don't hide the problem:
pages switch to two columns below 1180px wide (Today, Portfolio), the index tiles go three by two, the
Portfolio table drops Qty and Avg cost, and Ask hides its inspector.

## 2. Check by eye on the screenshots

Open every PNG at 1120x720 and 1440x900, and once with the light theme (`appearance/theme=light`).

| Check | What it means in Tickora |
| --- | --- |
| Same hue per colour | Every shade of a colour keeps that colour's exact hue. Greys carry one cool tint (hue 240°). Accent shades are hue 211°, up-green 129°, down-red 3° (light theme: same hues, darker). Compute new shades with HLS from the base colour, or use `theme::alpha()`, which keeps the hue; never pick a "close enough" hex. Categorical chart colours (`kit::category`) are the only exception. |
| No hard-coded colours | Use `theme::color(Role)`/`theme::hex`/`theme::alpha`, never a hex string in a page, so light mode works. |
| Focus ring never removed | Never set `Qt::NoFocus` on anything a person can act on, and never `outline: none`. Every focusable control has a `:focus` style that differs from `:hover`; on an accent-filled button the ring uses the text colour. |
| Urgency in words | Red is never the only signal. Failures say "Failed:", "Not saved:", "Problem:", "Session ended · sign in again"; numbers carry a sign (+/−, with a true minus sign via `kit::minusSign`). Risk flags are written out ("Top 2 over 50%"). |
| Sentence case | Titles, buttons and statuses are in sentence case ("Add key…", "Not set up"); only acronyms (AI, API, NSE, MCP) stay in capitals. |
| Slashed zeros and tabular figures | The UI font sets the `zero` and `tnum` OpenType features (Qt 6.7+, `theme::uiFont`), so 0 and O never look alike and columns of numbers line up. Keep both when changing fonts. |
| Highlights stick out past text | A background highlight on text (inline code in AI answers) reaches past the glyphs on both sides: pad with no-break spaces (`tickora/src/ui/AnswerFormat.cpp`), not thin spaces, which collapse. |
| Hanging quote marks | A paragraph that starts with a quote mark hangs the mark in the margin (negative text indent), so the text edge stays straight. Don't start UI copy with a quote mark. |
| Ease gradients | Any gradient (chart area fills, icon, preview card) uses an eased curve, never a linear one: interpolate with an ease-in-out function or add stops along an eased curve (`easedFill` in `kit/Charts.cpp`). |
| Tinted shadows | A shadow under a coloured shape uses a dark shade of that shape's hue (the T in the icon); only neutral grey shapes get neutral shadows. |
| Fade as one group | When overlapping things fade, put the opacity on their shared parent (`QGraphicsOpacityEffect` on the container), never on each child, or the overlap shows through. |
| Animations at 24 FPS or better | Tickora has no animations today. If you add one, use `QPropertyAnimation`/`QVariantAnimation` (they follow the screen's refresh rate), keep each frame cheap, and never drive frames with a timer slower than 41 ms. |
| Calm lines | Prefer spacing and background shade over extra borders; cards have one hairline outline, tables one hairline per row, and no divider where a gap already separates things. |

## 3. Images and anything web-facing

- Icon (`tickora/resources/icons/tickora.png`, `tickora/resources/tickora.icns`): the generator script is not kept in the repo. A new icon must follow the same rules: theme colours, same hue, eased gradients, tinted shadows.
- Preview card: `python3 -I tickora/scripts/make_preview.py /tmp/shots-1440x900/portfolio.png` → `docs/preview.png`
  (1280×640, also uploaded by hand as the GitHub social preview in the repo's Settings › General).
- If you ever add an HTML page (website, docs): add `<meta name="description">`, Open Graph and Twitter
  card tags pointing at `docs/preview.png`, size full-height sections with `svh` (not `vh`) so mobile pages
  don't jump, and apply every check above to its CSS.

## 4. Report

Say which checks passed, which you checked by eye, and anything you could not check (for example live data
when offline). Never report "no mistakes": report what was checked.
