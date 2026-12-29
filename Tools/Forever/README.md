# WoW Forever armor and weapons

Use an up-to-date local installation of WoW Forever from Battle.net. Launch the game at least once
and allow the download to finish. A Retail or Classic Era client can lack Forever models and items,
even when an item name looks familiar.

## Import a character in this fork

1. [Build the Windows viewer](../../readme.md#building-from-source) and its viewport. Choose
   **File > Load World of Warcraft** and select **WoW Forever**. If the product is missing, browse to
   the installation containing `.build.info` and the shared `Data` directory.
2. Open **Character > Import Armory Character**. Paste the HTTPS address of the character's main
   Forever Armory page, including the region and full character slug. Leave off any query string,
   fragment or subpage. Choose **Import link**.
3. For a saved profile, append `/model.json` to the character URL, save the JSON from your browser,
   then choose **Open model.json...** in the same dialog. A saved web page or screenshot will not work.
4. Leave both options off for the visible outfit. **Use equipped items** ignores transmogs, including
   hidden gear. **Show ranged weapon** replaces both melee weapons with the ranged weapon in the
   right hand. WMV has no separate ranged weapon slot.
5. Use **Character > Save Equipment** if you want to keep a reusable outfit.

The importer selects the model using the profile's race ID and gender. Face, hair and the guild
tabard design use viewer defaults. The public gear list does not supply those customizations.
Enchantment effects and alternate item modifiers are not reconstructed. The client resolves each
item's base display from its own database. Check the status bar and log for missing appearance IDs.
The viewer disables Forever import if the client lacks character or item appearance tables.

## Use the converter with an existing viewer

The [upstream Windows 1.1 release](https://github.com/wowmodelviewer/wowmodelviewer/releases/tag/1.1)
can read the equipment format. Its client picker can show the raw product name **wowf**.
Support for the game data on a particular patch depends on that viewer's database reader.
The converter does not install a game, change the viewer or add rendering support.

1. Download [forever.py](forever.py) using GitHub's **Download raw file** button. It needs Python 3.9
   or newer and uses only the standard library. On Windows, run `py forever.py` in its directory
   to open the graphical converter with Tk.
2. Paste a Forever character link or choose a saved `model.json`. Select the outfit options and
   save the equipment file.
3. In WMV, load the Forever client and select the character's race and body model. Press **F6**
   (**Character > Load Equipment**) to open the `.eq`. Loading equipment replaces all equipped
   slots on that model. Save any outfit you want to keep first.

You can also run the converter from a terminal. The output path is overwritten if it exists.

```powershell
py forever.py "https://worldofwarcraft.blizzard.com/en-us/forever/us/armory/character/first-last" -o appearance.eq
py forever.py model.json -o equipped.eq --equipped
py forever.py model.json -o ranged.eq --ranged
```

Replace `first-last` with the character slug in the actual URL. Both importers request only the
profile at the official HTTPS origin. They do not follow redirects or require an account, a client
secret or a proxy. They accept profile JSON up to 4 MiB. The Armory can lag behind changes in the game.

## What is tested

From the repository root, run the following commands with Python 3.9+ and a Linux C++17 compiler
with Qt 5 development packages. These small tests do not start the Windows application.

```sh
python3 -B -m unittest discover -s Tools/Forever -v
c++ -std=c++17 -fPIC -D__int32=int -ISource/core -ISource/wowmodelviewer \
  scripts/tests/forever-client/discovery.cpp Source/core/ClientProfile.cpp \
  $(pkg-config --cflags --libs Qt5Core) -o test-discovery
./test-discovery
c++ -std=c++17 -fPIC -ISource/core -ISource/games/wow -ISource/wowmodelviewer \
  scripts/tests/forever-client/armory.cpp Source/core/CharInfos.cpp \
  Source/wowmodelviewer/ForeverArmory.cpp Source/wowmodelviewer/ForeverRequest.cpp \
  $(pkg-config --cflags --libs Qt5Core Qt5Network) -o test-armory
./test-armory
```

To check a real profile, save its JSON and generate all three files from that same snapshot.
Pass the public character URL and the four file paths in order. This comparison runs offline.
The URL verifies character identity and region.

```sh
python3 Tools/Forever/forever.py model.json -o appearance.eq
python3 Tools/Forever/forever.py model.json -o equipped.eq --equipped
python3 Tools/Forever/forever.py model.json -o ranged.eq --ranged
./test-armory "$CHARACTER_URL" model.json appearance.eq equipped.eq ranged.eq
```

The comparison checks all 14 WMV slots, including the empty quiver, in each outfit.
For a character without a ranged weapon, the ranged export reports an error by design.
Necklaces, rings and trinkets have no model slots. The portable files carry item IDs,
with display ID and level set to zero for client-side resolution.

To check rendering on Windows, compare the outfit with the Armory, toggle equipped items,
then check both hands and any hidden slots. Save the outfit, reload it on the same model with
**F6**, and verify that both the model and attachments refresh. For a headless network check,
`wowmodelviewer.exe -product wowf -armory "<character URL>"` logs the import to
`userSettings/log.txt` and exits. Inspect the log for errors. This command does not produce
a screenshot or certify that textures rendered.
