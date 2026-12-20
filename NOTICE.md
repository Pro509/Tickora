# Notice

Tickora is licensed under the GNU Affero General Public License v3.0 (see `LICENSE`).

Tickora started as a fork of **FinceptTerminal** by Fincept Corporation
(https://github.com/Fincept-Corporation/FinceptTerminal, AGPL-3.0), at upstream commit
`9eb912c0a31367c04e48dff5db128154d31a4b8a`; see that repository for the upstream history.

Tickora is **not** made, endorsed or supported by Fincept Corporation. It contains no Fincept services,
logins, AI models, update feeds, telemetry or branding.

Code and assets taken from FinceptTerminal (Copyright Fincept Corporation, AGPL-3.0):

| Tickora file | From FinceptTerminal | Change |
| --- | --- | --- |
| `tickora/src/core/Totp.h`, `Totp.cpp` | `fincept-qt/src/core/crypto/Totp.*` | namespace renamed |
| `tickora/resources/fonts/JetBrainsMono-*.ttf` | `fincept-qt/resources/fonts/` | none (fonts are SIL OFL 1.1, see `OFL.txt`) |

The broker sign-in flows (Zerodha, Upstox, Groww, Angel One, Dhan) and the Yahoo Finance data approach follow
the public APIs that FinceptTerminal also used; they were rewritten for Tickora, and only read holdings.

Third-party components in the macOS app: Qt 6 (LGPL-3.0, dynamically linked, shipped as frameworks inside
the app bundle; the source is available from https://download.qt.io).
