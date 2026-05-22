#!/usr/bin/env python3
import argparse
import json
from datetime import datetime
from pathlib import Path


ROOT = Path(__file__).resolve().parent
DEFAULT_LOG_DIR = Path("/Users/projectsbylaksh/PBL_Black_Box/pbl_black_box_logs")
STATE_PATH = ROOT / ".pbl_codex_inbox_state.json"


def today_inbox(log_dir: Path) -> Path:
    return log_dir / f"codex-inbox-{datetime.now().strftime('%Y-%m-%d')}.md"


def load_state() -> dict:
    if not STATE_PATH.exists():
        return {}
    try:
        return json.loads(STATE_PATH.read_text(encoding="utf-8"))
    except Exception:
        return {}


def save_state(state: dict) -> None:
    STATE_PATH.write_text(json.dumps(state, indent=2, sort_keys=True) + "\n", encoding="utf-8")


def read_commands(path: Path) -> list[str]:
    if not path.exists():
        return []
    commands: list[str] = []
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if line.startswith("- "):
            commands.append(line[2:])
    return commands


def main() -> int:
    parser = argparse.ArgumentParser(description="Read new commands sent from the PBL Black Box T-HMI")
    parser.add_argument("--log-dir", type=Path, default=DEFAULT_LOG_DIR)
    parser.add_argument("--all", action="store_true", help="show all commands instead of only unseen commands")
    parser.add_argument("--mark-read", action="store_true", help="mark shown commands as handled")
    args = parser.parse_args()

    inbox = today_inbox(args.log_dir)
    commands = read_commands(inbox)
    state = load_state()
    key = str(inbox)
    seen = 0 if args.all else int(state.get(key, 0))
    new_commands = commands[seen:]

    if not new_commands:
        print("No new PBL Codex commands.")
    else:
        for index, command in enumerate(new_commands, start=seen + 1):
            print(f"{index}. {command}")

    if args.mark_read:
        state[key] = len(commands)
        save_state(state)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
