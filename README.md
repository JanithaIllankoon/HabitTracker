# HabitTracker

> ### Development Note
> *The core C++ backend and frontend architecture were developed locally. The codebase was migrated to this public GitHub repository on March 27, 2026, for version control and academic review.*

### Algorithmic State Management & Business Logic
Beyond basic CRUD operations, the C++ backend acts as a dynamic state machine, processing complex business logic to drive a gamified progression system:
* **Dynamic Variable Tracking:** The server strictly manages interconnected user states (Health, Mana, Experience) calculating real-time algorithmic scaling for level progression.
* **Event-Driven Computations:** Incoming HTTP payloads representing task completions trigger backend conditional logic, applying mathematical multipliers (streaks) and penalizing state values based on time-decay or negative event triggers.
* **Atomic State Synchronization:** Ensures that all computed variables are synchronized perfectly between the vanilla JS frontend DOM and the `rules.json` persistence layer without data desynchronization during rapid asynchronous `fetch()` calls.

In more details...

A **gamified habit management system** that turns your daily routine into an RPG adventure. Built with a C++ backend server and a vanilla HTML/CSS/JavaScript frontend.

![Dark Glassmorphic UI](https://img.shields.io/badge/UI-Dark%20Glassmorphic-blueviolet)
![C++ Backend](https://img.shields.io/badge/Backend-C%2B%2B17-blue)
![Vanilla JS](https://img.shields.io/badge/Frontend-Vanilla%20JS-yellow)

## Overview

Every habit you complete deals damage to a daily boss. Every habit you fail costs you HP. Stay alive, build streaks, and level up by keeping consistent.

### Core Features

- **RPG Combat System** — Three habit categories (STR/INT/WIS), critical hits, evasion, shields, death & resurrection
- **Boss Battles** — Daily boss whose HP scales with your scheduled habits
- **Routine Engine** — Template-based system that auto-generates daily tasks from recurring rules
- **General Goals** — Everyday habits that grant next-day combat buffs (crit chance & evasion)
- **History & Analytics** — Chart.js integration for progress visualization + General Goals matrix
- **Daily Logs** — Review task outcomes and failure notes for any date
- **Comprehensive Guide** — Built-in documentation explaining all features and mechanics

### Combat Categories

| Category | Base Damage | Special Effect |
|----------|------------|----------------|
| 🗡️ **STR** (Healer) | 5 | +2 HP healed on completion |
| 🧠 **INT** (Heavy Hitter) | 7 | Pure damage (no special) |
| 🛡️ **WIS** (Defender) | 5 | +34% shield charge (3 = 1 shield) |

## Getting Started

### Prerequisites

- **Windows** OS
- **MinGW/g++** (C++17 compiler with Winsock2)
- A modern web browser

### Build & Run

```bash
# Compile and start the server
build.bat
```

The server starts on `http://localhost:8085`. Open it in your browser.

### Auto-Start on Login (optional)

```bash
install_startup.bat
```

This installs a watchdog script that automatically restarts the server if it stops.

## Architecture

```
HabitTracker/
├── server.cpp              # C++ HTTP server + REST API + game logic
├── json.hpp                # nlohmann/json header-only library
├── build.bat               # Compile & run script
├── start_server.vbs        # Auto-restart watchdog
├── install_startup.bat     # Install to Windows startup
├── generate_rules.py       # Schedule text parser → rules.json
├── import_rules.py         # Rule import utility
├── dedup.py                # Task deduplication utility
└── public/
    ├── index.html          # Dashboard + Boss Arena + Player Hub
    ├── routine.html        # Routine rule editor
    ├── history.html        # Charts + General Goals matrix
    ├── logs.html           # Daily execution log viewer
    ├── guide.html          # Comprehensive feature guide
    ├── app.js              # All frontend logic
    └── styles.css          # Dark glassmorphic theme
```

### Data Storage

All data is stored as JSON files in `%APPDATA%\HabitTracker\`:

| File | Content |
|------|---------|
| `db.json` | All task records |
| `rules.json` | Routine template rules |
| `game_state.json` | Player stats, boss state, streaks |

### REST API

| Endpoint | Method | Purpose |
|----------|--------|---------|
| `/api/tasks` | GET | Fetch tasks (with filter: today, 3days, week, month, year, all) |
| `/api/tasks` | POST | Create or update a task |
| `/api/tasks?id=X` | DELETE | Delete a task (reverses combat effects) |
| `/api/habit/check` | POST | Mark habit as completed/failed/never_happened |
| `/api/game-state` | GET | Get full RPG game state |
| `/api/player/respawn` | POST | Use a heart to resurrect |
| `/api/rules` | GET/POST/DELETE | CRUD for routine rules |

## The Logical Day

The "logical day" starts at **4:00 AM**, not midnight. Tasks between midnight and 3:59 AM belong to the previous day. This ensures your schedule wraps naturally around your sleep cycle.

## License

This project is personal and intended for private use.

---

*Built by Janitha Illankoon*
