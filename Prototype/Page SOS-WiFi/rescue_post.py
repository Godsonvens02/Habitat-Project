"""
Rescue post screen - Habitat Project, Group 4
=============================================
Runs on the laptop at the Couvent des Clarisses, connected by USB to a Meshtastic board.
It listens to the mesh, shows every SOS / SAFE / water alarm with its box and time,
and answers "ACK|<box>|<id>" so the person's phone shows "Reached the rescue post".

Install once:   pip install meshtastic
Run:            python rescue_post.py            (finds the board on USB by itself)
                python rescue_post.py COM5       (or give the port)
"""
import sys
import time
from datetime import datetime

from pubsub import pub
import meshtastic.serial_interface

seen = set()
counts = {"HELP": 0, "SAFE": 0, "WATER": 0}


def show(kind, box, mid, rest):
    stamp = datetime.now().strftime("%H:%M:%S")
    colour = {"HELP": "\033[91m", "SAFE": "\033[92m", "WATER": "\033[93m"}.get(kind, "")
    print(f"{colour}{stamp}  box {box:<4} {kind:<6} #{mid:<4} {rest}\033[0m")
    print(f"           totals: help {counts['HELP']}  safe {counts['SAFE']}  water alarms {counts['WATER']}")


def on_text(packet, interface):
    text = packet.get("decoded", {}).get("text", "")
    parts = text.split("|")
    if len(parts) < 4 or parts[0] not in ("SOS", "ALARM"):
        return
    head, box, kind, mid = parts[0], parts[1], parts[2], parts[3]
    key = (box, mid)
    if key in seen:            # the same message can arrive by several paths
        return
    seen.add(key)
    counts[kind if kind in counts else "HELP"] += 1
    rest = " ".join(p for p in parts[4:] if p)
    show(kind, box, mid, rest)
    interface.sendText(f"ACK|{box}|{mid}")


def main():
    port = sys.argv[1] if len(sys.argv) > 1 else None
    iface = meshtastic.serial_interface.SerialInterface(devPath=port)
    pub.subscribe(on_text, "meshtastic.receive.text")
    print("Rescue post listening on the mesh. Ctrl+C to stop.")
    try:
        while True:
            time.sleep(1)
    except KeyboardInterrupt:
        iface.close()


if __name__ == "__main__":
    main()
