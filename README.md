# PBL Codex Deck

LilyGO T-HMI hardware command deck for sending short commands into a local Codex inbox.

## What It Does

- Displays a touch keyboard on the T-HMI.
- Sends short commands over USB serial.
- Saves commands into local inbox markdown files.
- Lets Codex read only new commands and mark them handled.

## Files

- `firmware/black_box.ino`: T-HMI firmware containing the Codex console screen.
- `bridge/pbl_codex_inbox.py`: reads and marks local Codex inbox commands.
- `bridge/pbl_codex_deck_bridge.py`: serial bridge prototype.

## Read New Commands

```bash
python3 bridge/pbl_codex_inbox.py
```

## Mark Read

```bash
python3 bridge/pbl_codex_inbox.py --mark-read
```
