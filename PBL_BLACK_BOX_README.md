# PBL Black Box

Physical black box for browser activity, using the LilyGO T-HMI as the live dashboard.

## What It Logs

- Active browser/app context.
- Active browser tab title and URL for Chrome, Safari, Brave, and Edge when accessible through AppleScript.
- Time spent per active site/tab.
- Periodic open-tab snapshots.
- Opened/closed tab changes when detectable.
- Daily browser summaries.

Logs are local-first and written to:

```text
pbl_black_box_logs/
```

When running as the macOS LaunchAgent, logs are written to:

```text
/Users/projectsbylaksh/PBL_Black_Box/pbl_black_box_logs/
```

This workspace also has a shortcut:

```text
pbl_black_box_runtime_logs/
```

## T-HMI Controls

- `PAUSE` / `RESUME`: stop or resume logging.
- `YT`: open the PBL YouTube Deck.
- `KEYS`: open the configurable 6-button macro keyboard.
- `SUMMARY`: save an end-of-session summary.
- Long touch outside bottom buttons: open the Codex command keyboard.
- Codex keyboard `SEND`: save the typed command to the local Codex inbox.
- GPIO0 short press: pause/resume.
- GPIO0 long press: summary.
- In Codex keyboard, GPIO0 short press is backspace and long press is send.

## PBL YouTube Deck

The `YT` screen controls YouTube running in the Mac browser through the serial bridge.

- `SEARCH`: opens the big-key YouTube search keyboard.
- `PLAY`: play/pause.
- `FULL`: fullscreen.
- `-10s` / `+10s`: seek.
- `MUTE`, `VOL-`, `VOL+`: audio controls.
- `PREV` / `NEXT`: previous/next YouTube video.
- `CAPT`: captions.
- `SPD`: cycle playback speed.
- `BACK`: return to the Black Box dashboard.

The search keyboard uses big phone-style keys: tap `ABC` once for `a`, twice for `b`, three times for `c`, then wait briefly for it to lock in.

## PBL Six Keys

The `KEYS` screen is a configurable 6-button macro keyboard.

Default buttons:

- `YES`: types `y`
- `NO`: types `n`
- `ENTER`: presses Return
- `ESC`: presses Escape
- `SAVE`: presses Command+S
- `NEXT`: presses Tab

Edit the mapping here:

```text
pbl_macro_keys.json
```

Supported action types are `keystroke`, `key_code`, `open_url`, and `shell`.

Codex commands are saved to:

```text
pbl_black_box_logs/codex-inbox-YYYY-MM-DD.md
```

To read only new commands from this workspace:

```bash
python3 pbl_codex_inbox.py
```

To mark them handled after acting on them:

```bash
python3 pbl_codex_inbox.py --mark-read
```

## Run Bridge

```bash
cd "/Users/projectsbylaksh/Desktop/esp32 oled linefolower"
python3 pbl_black_box.py --port /dev/cu.usbmodem1101
```

The installed always-on bridge is:

```text
/Users/projectsbylaksh/Library/LaunchAgents/com.pbl.blackbox.plist
```

## Notes

macOS may ask for Accessibility/Automation permissions so the logger can read active app names and browser tabs.
