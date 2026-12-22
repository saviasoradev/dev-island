<p align="center">
  <a href="https://buymeacoffee.com/efecinarege"><img src="https://cdn.buymeacoffee.com/buttons/v2/default-yellow.png" alt="Buy Me a Coffee" height="50"></a>
</p>

<div align="center">

# 🏝️ Dev Island

**A Dynamic Island for developers, on Windows.**<br>
AI usage limits, running sessions, synced lyrics and a quick chat, one hover away at the top of your screen.

[![Windows 10 and 11](https://img.shields.io/badge/Windows-10%20%7C%2011-0078D4?style=for-the-badge)](#-installation)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)](./src/main.cpp)
[![Direct3D 11](https://img.shields.io/badge/Direct3D-11-5C2D91?style=for-the-badge)](./src/gfx.cpp)
[![Download](https://img.shields.io/github/v/release/saviasoradev/dev-island?style=for-the-badge&label=Download&color=D97757)](https://github.com/saviasoradev/dev-island/releases/latest)
[![No Electron](https://img.shields.io/badge/Electron-None-2EA043?style=for-the-badge)](#-how-it-works)

[Features](#-features) • [How It Works](#-how-it-works) • [Installation](#-installation) • [Privacy](#-privacy) • [Structure](#-repository-structure) • [Tests](#-running-tests)

<img src="docs/overview.webp" width="800" alt="The island announces a finished session, opens on hover, and moves between AI usage, the menu, weather and the calendar">

</div>

---

## ✨ Features

- **📊 Know your limits:** 5-hour and weekly usage for Claude, Codex and Antigravity, with reset times ([`src/agents.cpp`](./src/agents.cpp)).
- **🔔 Stop checking terminals:** The island tells you when a session finishes or needs your approval ([`src/data.cpp`](./src/data.cpp)).
- **🫥 Out of the way:** Not in the taskbar, and hidden while a fullscreen app is open.
- **🖱️ Click through:** While it's closed, the island fades under the mouse and clicks reach whatever is behind it, like browser tabs ([`src/hover.h`](./src/hover.h)).
- **🪶 Small:** One native exe with no browser engine. It used about 50 MB of private memory on the development PC.
- **🧊 Liquid glass:** A shader bends and blurs what's behind the island ([`src/glass.hlsl`](./src/glass.hlsl)).

### 💬 Ask without switching windows

Press the shortcut, type, get an answer. It uses the Claude, Codex or Antigravity CLI you're already signed in to.

<div align="center"><img src="docs/ask.webp" width="720" alt="Typing a question and watching the answer arrive"></div>

### 🎵 Lyrics that follow the song

The current line sits in the closed island. Open it for the full lyrics, and click a line to jump there.

<div align="center"><img src="docs/lyrics.webp" width="720" alt="Synced lyrics in the closed and open island"></div>

### 🔍 Find any text on your screen

Search text inside images, videos and apps that have no search. Recognition runs offline with Windows OCR.

<div align="center"><img src="docs/find.webp" width="720" alt="Searching for a word and seeing every match highlighted"></div>

### 🎛️ Make the top bar yours

Pick up to 8 icons and drag them into the order you like.

<div align="center"><img src="docs/topbar.webp" width="720" alt="Adding, removing and reordering the icons in the top bar"></div>

### 🧩 Everything else

<details open>
<summary>10 more views</summary>

<table>
<tr><td width="50%"><img src="docs/github.webp" alt="GitHub view"><br><b>GitHub</b><br>Contributions, open PRs, review requests and assigned issues.</td>
<td width="50%"><img src="docs/weather.webp" alt="Weather view"><br><b>Weather</b><br>Hourly and 6-day forecast for the city you type.</td></tr>
<tr><td><img src="docs/live.webp" alt="Live activities view"><br><b>Live activities</b><br>Sessions, music, timers and downloads in one list.</td>
<td><img src="docs/clipboard.webp" alt="Clipboard view"><br><b>Clipboard</b><br>Recent copies, kept in memory only.</td></tr>
<tr><td><img src="docs/system.webp" alt="System monitor view"><br><b>System monitor</b><br>CPU and memory over the last 2 minutes.</td>
<td><img src="docs/water.webp" alt="Water view"><br><b>Water</b><br>Daily goal, with an optional reminder.</td></tr>
<tr><td><img src="docs/pomodoro.webp" alt="Pomodoro view"><br><b>Pomodoro</b><br>25-minute focus rounds with breaks.</td>
<td><img src="docs/shelf.webp" alt="Shelf view"><br><b>Shelf</b><br>Park files here, then drag them out later.</td></tr>
<tr><td><img src="docs/calendar.webp" alt="Calendar view"><br><b>Calendar</b><br>Clock and month at a glance.</td>
<td><img src="docs/menu.webp" alt="Menu with every view"><br><b>Menu</b><br>Every view in one place, including notifications and a counter.</td></tr>
</table>

</details>

## 🧭 How It Works

```mermaid
flowchart LR
    A["AI session logs"] --> D["src/data.cpp"]
    B["claude / codex / agy"] --> E["src/agents.cpp"]
    C["Windows media controls + LRCLIB"] --> M["src/media.cpp"]
    W["Weather, GitHub, screen text"] --> X["src/extra.cpp"]
    D --> V["src/main.cpp + src/views.inl"]
    E --> V
    M --> V
    X --> V
    V --> G["src/gfx.cpp + src/glass.hlsl"]
    G --> S["Your screen"]
```

1. **Collect:** Small modules read session logs, ask the official CLIs for usage, and follow the song that's playing.
2. **Lay out:** [`src/main.cpp`](./src/main.cpp) and [`src/views.inl`](./src/views.inl) turn that into the closed island and every open view.
3. **Draw:** [`src/gfx.cpp`](./src/gfx.cpp) renders it with Direct3D 11, Direct2D and DirectComposition.

## 🚀 Installation

### Download

Get **DevIsland.exe** from the [latest release](https://github.com/saviasoradev/dev-island/releases/latest) and run it. There's nothing to install. It needs 64-bit Windows 10 or 11.

The exe isn't code-signed, so Windows SmartScreen may warn you the first time. Each release lists the file's SHA-256 so you can check your download.

### Build from source

You need [Visual Studio 2022 Build Tools](https://visualstudio.microsoft.com/downloads/) with C++ and the Windows SDK.

```powershell
git clone https://github.com/saviasoradev/dev-island.git
cd dev-island
.\build.bat
.\DevIsland.exe
```

<details>
<summary>Build Tools installed somewhere else?</summary>

[`build.bat`](./build.bat) and [`test.bat`](./test.bat) expect the Build Tools in their default folder. Change the path to `vcvars64.bat` near the top of both files.

</details>

Rest the mouse on the island for a moment to open it, or press <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>Space</kbd>. If another app already uses that shortcut, the island tries <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Space</kbd>, then <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>I</kbd>.

The interface is in English. Switch to Turkish under **Settings > Language**.

### 🔌 Optional tools

Install and sign in to only the ones you want.

| Tool | What it adds |
|---|---|
| `claude`, `codex`, `agy` | Usage limits and chat for that provider |
| `gh` | The GitHub view |

Questions you ask count toward your own subscription.

## 🔒 Privacy

Dev Island never reads your sign-in tokens or credential files. There's no account and no analytics.

| Data | Where it goes |
|---|---|
| AI session logs | Read on your PC only |
| Questions you ask | To the provider you pick, through its own CLI |
| Song and artist name | [lrclib.net](https://lrclib.net), to find lyrics. You can turn this off |
| City you type | [open-meteo.com](https://open-meteo.com). Your location is never read |
| Screenshots for search | Stay in memory, never saved or sent |
| Clipboard history | Stays in memory, gone when the island closes |

Settings and cache are in `%APPDATA%\dev-island-native`.

## 📁 Repository Structure

```text
dev-island/
├── src/
│   ├── main.cpp        # Window, input and main loop
│   ├── views.inl       # Every view in the open island
│   ├── hover.h         # When the closed island opens
│   ├── gfx.cpp         # Direct3D and Direct2D rendering
│   ├── glass.hlsl      # Liquid glass shader
│   ├── data.cpp        # Session logs and token counts
│   ├── agents.cpp      # Usage limits and chat through the CLIs
│   ├── media.cpp       # Now playing and synced lyrics
│   ├── extra.cpp       # Weather, GitHub, text recognition, calendar
│   ├── lang.cpp        # Turkish translation
│   └── demo.inl        # Renders the clips on this page
├── test/
│   ├── test.cpp        # Unit tests
│   └── player.cpp      # Silent fake player for testing music
├── res/                # Icon and logos
├── docs/               # Clips and screenshots
├── build.bat           # Builds DevIsland.exe
└── test.bat            # Builds and runs the tests
```

> The clips come from the app's own drawing code, running on made-up data. The session names, song and accounts in them aren't real.

## 🧪 Running Tests

```powershell
.\test.bat
```

## 🙏 Credits

Lyrics by [LRCLIB](https://lrclib.net), weather by [Open-Meteo](https://open-meteo.com), logos from [Lobe Icons](https://github.com/lobehub/lobe-icons) (MIT). Product names and logos belong to their owners. This project isn't affiliated with Anthropic, OpenAI, Google or GitHub.

## 📄 License

[MIT](LICENSE). Product names and logos are not covered.
