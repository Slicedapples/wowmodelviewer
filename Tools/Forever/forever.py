#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Convert a public WoW Forever Armory URL or saved model.json to WMV equipment."""

import argparse
import http.client
import json
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path
from urllib.parse import quote, unquote, urlsplit

HOST = "worldofwarcraft.blizzard.com"
LIMIT = 4 * 1024 * 1024
# Source/games/wow/wow_enums.h, CharSlots. RANGED is not CS_QUIVER.
SLOTS = ("HEAD", "SHOULDER", "FEET", "WAIST", "SHIRT", "LEGS", "CHEST",
         "WRIST", "HANDS", "MAIN_HAND", "OFF_HAND", "BACK", "TABARD", "QUIVER")
HIDDEN = {134110, 134111, 134112, 142503, 142504, 143539, 158329, 168659,
          168664, 168665, 216696}
ERRORS = (ValueError, OSError, http.client.HTTPException, RecursionError)


def model_path(url):
    parts = urlsplit(url)
    match = re.fullmatch(
        r"(/[a-z]{2}-[a-z]{2}/forever/(?:us|eu|kr|tw)/armory/character/)([^/]+)(?:/model\.json)?/?",
        parts.path)
    if (parts.scheme != "https" or parts.netloc.lower() != HOST or not match
            or parts.query or parts.fragment):
        raise ValueError("Paste a public HTTPS Blizzard Forever character URL without extra parameters.")
    slug = unquote(match[2], errors="strict")
    if not re.fullmatch(r"[^\W_]+(?:-[^\W_]+)*", slug):
        raise ValueError("Invalid character slug in the Armory URL.")
    return match[1] + quote(slug.lower()) + "/model.json"


def load_profile(source):
    remote = "://" in source
    if remote:
        path = model_path(source)
        # Only contact the official origin. No redirect handling or credentials.
        client = http.client.HTTPSConnection(HOST, timeout=20)
        try:
            client.request("GET", path, headers={"Accept": "application/json",
                                                 "User-Agent": "WoWModelViewer-Forever/1.0"})
            with client.getresponse() as reply:
                if reply.status != 200:
                    raise ValueError(f"Armory returned HTTP {reply.status}. Check the URL or open a saved model.json.")
                raw = reply.read(LIMIT + 1)
        finally:
            client.close()
    else:
        if Path(source).suffix.lower() != ".json":
            raise ValueError("Choose a saved model.json or paste a Forever Armory URL.")
        with open(source, "rb") as stream:
            raw = stream.read(LIMIT + 1)
    if len(raw) > LIMIT:
        raise ValueError("Armory data exceeds 4 MiB.")
    try:
        data = json.loads(raw)
    except (ValueError, RecursionError) as exc:
        raise ValueError("Expected an Armory model.json document.") from exc
    if remote:
        segments = path.split("/")
        character = data.get("character") if isinstance(data, dict) else None
        if (not isinstance(character, dict) or character.get("region") != segments[3]
                or str(character.get("slug", "")).lower() != unquote(segments[6])):
            raise ValueError("The Armory returned a different region or character.")
    return data


def item_id(record, slot):
    value = record.get("id") if isinstance(record, dict) else None
    if type(value) is not int or not 0 < value <= 2147483647:
        raise ValueError(f"Missing or invalid item ID for {slot}.")
    return value


def equipment(profile, *, equipped=False, ranged=False):
    character = profile.get("character") if isinstance(profile, dict) else None
    gear = character.get("gear") if isinstance(character, dict) else None
    if not isinstance(gear, dict):
        raise ValueError("The profile has no character.gear object.")
    items = {}
    for piece in gear.values():
        if piece is None:
            continue
        info = piece.get("slot") if isinstance(piece, dict) else None
        slot = info.get("type") if isinstance(info, dict) else None
        if not isinstance(slot, str) or not slot:
            raise ValueError("Invalid equipment slot in the profile.")
        if slot not in SLOTS[:-1] and slot != "RANGED":
            continue  # Neck, rings and trinkets have no corresponding models.
        if slot in items:
            raise ValueError(f"Duplicate equipment slot {slot}.")
        value = item_id(piece, slot)
        mog = piece.get("transmog")
        if not equipped and mog is not None:
            value = item_id(mog.get("item") if isinstance(mog, dict) else None, slot)
        items[slot] = 0 if value in HIDDEN else value
    if ranged:
        if not items.get("RANGED"):
            raise ValueError("No ranged weapon available for this profile.")
        items.update(MAIN_HAND=items["RANGED"], OFF_HAND=0)
    if not any(slot in items for slot in SLOTS):
        raise ValueError("No supported armor or weapons in the profile.")
    return [items.get(slot, 0) for slot in SLOTS]


def save_equipment(output, ids):
    if Path(output).suffix.lower() != ".eq":
        raise ValueError("The output file must end in .eq.")
    root = ET.Element("SavedCharacter", version="2.0")
    gear = ET.SubElement(root, "equipment")
    # Emit every slot, including the empty quiver after the tabard. A zero
    # displayId lets WoWItem resolve the item from the loaded client's database.
    for slot, value in enumerate(ids):
        item = ET.SubElement(gear, "item")
        for tag, number in (("slot", slot), ("id", value), ("displayId", 0), ("level", 0)):
            ET.SubElement(item, tag, value=str(number))
    ET.indent(root)
    ET.ElementTree(root).write(output, encoding="utf-8", xml_declaration=True)


def gui():
    import tkinter as tk
    from queue import Queue
    from threading import Thread
    from tkinter import filedialog, messagebox, ttk

    root = tk.Tk()
    root.title("WoW Forever equipment")
    frame = ttk.Frame(root, padding=16)
    frame.pack(fill="both", expand=True)
    frame.columnconfigure(0, weight=1)
    source = tk.StringVar()
    equipped, ranged = tk.BooleanVar(), tk.BooleanVar()
    result = Queue()

    def browse():
        path = filedialog.askopenfilename(filetypes=[("Armory profile", "*.json")])
        if path:
            source.set(path)

    def finish():
        if result.empty():
            root.after(100, finish)
            return
        export.configure(state="normal", text="Save equipment…")
        data = result.get()
        if isinstance(data, Exception):
            messagebox.showerror("Import failed", str(data))
            return
        path = filedialog.asksaveasfilename(defaultextension=".eq",
                                            filetypes=[("WMV equipment", "*.eq")])
        if path:
            try:
                save_equipment(path, data)
            except ERRORS as exc:
                messagebox.showerror("Save failed", str(exc))
            else:
                messagebox.showinfo("Equipment saved", "Select a character model in WMV, then press F6 and open the .eq file.")

    def start():
        url, actual, show_ranged = source.get().strip(), equipped.get(), ranged.get()

        def work():
            try:
                result.put(equipment(load_profile(url), equipped=actual, ranged=show_ranged))
            except ERRORS as exc:
                result.put(exc)

        export.configure(state="disabled", text="Reading profile…")
        Thread(target=work, daemon=True).start()
        root.after(100, finish)

    ttk.Label(frame, text="Paste a Forever Armory character URL or choose a saved model.json").grid(
        row=0, columnspan=2, sticky="w")
    entry = ttk.Entry(frame, textvariable=source, width=65)
    entry.grid(row=1, column=0, sticky="ew", padx=(0, 8), pady=10)
    entry.focus_set()
    ttk.Button(frame, text="Browse…", command=browse).grid(row=1, column=1)
    ttk.Checkbutton(frame, text="Use equipped items instead of transmogs", variable=equipped).grid(
        row=2, columnspan=2, sticky="w")
    ttk.Checkbutton(frame, text="Show ranged weapon in place of both hands", variable=ranged).grid(
        row=3, columnspan=2, sticky="w")
    export = ttk.Button(frame, text="Save equipment…", command=start)
    export.grid(row=4, columnspan=2, sticky="e", pady=(14, 0))
    root.mainloop()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", help="Forever Armory character URL or saved model.json path")
    parser.add_argument("-o", "--output", required=True, help="destination .eq file (overwrites)")
    parser.add_argument("--equipped", action="store_true", help="ignore transmogs")
    parser.add_argument("--ranged", action="store_true", help="show the ranged weapon instead of both hand items")
    if len(sys.argv) == 1:
        try:
            import tkinter
        except ImportError:
            parser.error("Use the command line or install Python with Tk support.")
        try:
            return gui()
        except tkinter.TclError as exc:
            parser.error(str(exc))
    args = parser.parse_args()
    try:
        ids = equipment(load_profile(args.source), equipped=args.equipped, ranged=args.ranged)
        save_equipment(args.output, ids)
    except ERRORS as exc:
        parser.error(str(exc))
    print(f"Saved {sum(bool(i) for i in ids)} items to {args.output}. Select a character model in WMV and press F6.")


if __name__ == "__main__":
    main()
