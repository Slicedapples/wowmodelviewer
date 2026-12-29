# SPDX-License-Identifier: GPL-3.0-or-later
import json
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path
from unittest.mock import patch

import forever


def piece(slot, item, mog=None):
    entry = {"slot": {"type": slot}, "id": item}
    if mog is not None:
        entry["transmog"] = {"item": {"id": mog}, "item_modified_appearance_id": 999}
    return entry


def profile(*pieces):
    return {"character": {"gear": {str(i): p for i, p in enumerate(pieces)}}}


URL = "https://worldofwarcraft.blizzard.com/en-us/forever/us/armory/character/test-hero"


class ForeverTests(unittest.TestCase):
    def test_slot_order_and_round_trip(self):
        slots = ("HEAD SHOULDER FEET WAIST SHIRT LEGS CHEST WRIST HANDS MAIN_HAND "
                 "OFF_HAND BACK TABARD NECK FINGER_1 TRINKET_2 RANGED").split()
        source = profile(*reversed([piece(slot, i + 1) for i, slot in enumerate(slots)]))
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "model.json"
            path.write_text(json.dumps(source), encoding="utf-8")
            output = path.with_suffix(".eq")
            forever.save_equipment(output, forever.equipment(forever.load_profile(str(path))))
            root = ET.parse(output).getroot()
        self.assertEqual((root.tag, root.get("version")), ("SavedCharacter", "2.0"))
        items = root.findall("equipment/item")
        self.assertEqual(len(items), 14)
        for idx, node in enumerate(items):
            self.assertEqual([e.tag for e in node], ["slot", "id", "displayId", "level"])
            self.assertEqual([int(e.get("value")) for e in node],
                             [idx, idx + 1 if idx < 13 else 0, 0, 0])

    def test_overrides_and_hiding(self):
        data = profile(piece("HEAD", 1, 2), piece("BACK", 3, 134111), None, piece("TABARD", 5976))
        self.assertEqual(forever.equipment(data), [2] + [0] * 11 + [5976, 0])
        self.assertEqual(forever.equipment(data, equipped=True), [1] + [0] * 10 + [3, 5976, 0])

    def test_ranged_replaces_both_hands_only_when_requested(self):
        data = profile(piece("MAIN_HAND", 1), piece("OFF_HAND", 2), piece("RANGED", 3, 4))
        self.assertEqual(forever.equipment(data)[9:11], [1, 2])
        self.assertEqual(forever.equipment(data, ranged=True)[9:11], [4, 0])
        self.assertEqual(forever.equipment(data, ranged=True, equipped=True)[9:11], [3, 0])
        with self.assertRaises(ValueError):
            forever.equipment(profile(piece("HEAD", 1)), ranged=True)

    def test_rejects_invalid_gear(self):
        for data in (None, {}, profile(), profile(piece("NECK", 1)), profile("bad"),
                     profile(piece("HEAD", 1), piece("HEAD", 2)),
                     profile(piece("HEAD", 1, "bad"))):
            with self.subTest(data=data), self.assertRaises(ValueError):
                forever.equipment(data)
        for bad in (0, -1, 2**31, 2.5, False, "1", None):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                forever.equipment(profile(piece("HEAD", bad)))

    def test_url_rules(self):
        path = "/en-us/forever/us/armory/character/test-hero/model.json"
        for suffix in ("", "/", "/model.json"):
            self.assertEqual(forever.model_path(URL + suffix), path)
        self.assertEqual(forever.model_path(URL.replace("hero", "héro")), path.replace("hero", "h%C3%A9ro"))
        for url in (URL.replace("https:", "http:"), URL.replace(".com", ".com.example"),
                    URL.replace(".com", ".com@other.example"), URL.replace("forever", "retail"),
                    URL.replace("/us/", "/xx/"),
                    URL + "/pvp", URL + "%2f..", URL + "?token=1", URL + "#anchor"):
            with self.subTest(url=url), self.assertRaises(ValueError):
                forever.model_path(url)

    @patch("forever.http.client.HTTPSConnection")
    def test_download_and_redirect_rejection(self, connection):
        client = connection.return_value
        reply = client.getresponse.return_value.__enter__.return_value
        reply.status = 302
        with self.assertRaises(ValueError):
            forever.load_profile(URL)
        client.request.assert_called_once()
        client.close.assert_called_once()
        reply.status = 200
        reply.read.return_value = b'{"character":{}}'
        with self.assertRaisesRegex(ValueError, "different region or character"):
            forever.load_profile(URL)
        reply.read.assert_called_once_with(forever.LIMIT + 1)
        data = {"character": {"region": "us", "slug": "test-hero"}}
        reply.read.return_value = json.dumps(data).encode()
        self.assertEqual(forever.load_profile(URL), data)
        with patch("forever.LIMIT", 5), self.assertRaises(ValueError):
            forever.load_profile(URL)


if __name__ == "__main__":
    unittest.main()
