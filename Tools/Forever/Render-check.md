## Verify a local Forever render on Windows

Use the Windows build containing the `forever:` Unity test step, its matching Unity player, a fully installed Forever client and a Windows desktop session. Run in a local folder where WMV can write its logs. Open the game installation in WMV once if the viewer cannot find it automatically. Close WMV before starting the test. Each launch replaces the normal viewer and Unity logs.

From the directory containing the script, run this in Windows PowerShell 5.1. Substitute your local paths, character slug and region.

```powershell
.\Test-ForeverRender.ps1 -Viewer 'C:\WMV\wowmodelviewer.exe' -ModelJson 'C:\Profiles\model.json' -ExpectedSlug first-last -ExpectedRegion us
```

The optional identity checks compare the slug and region to the saved profile. The test uses the visible outfit, including transmogs, hidden pieces and melee weapons. It reads the JSON locally. It requires no Battle.net sign-in or API credentials and uploads no results. Avoid semicolons in paths because WMV uses them to separate test steps.

The script reports the model file ID, resolved item and weapon counts, Unity attachment count and a unique PNG path alongside the profile. Supply `-OutputDirectory` to choose another existing local folder. The native test verifies the active product, profile race and sex, item IDs in every slot, display IDs for worn items and both hand models when present. It waits for Unity to apply the character scene and checks for missing assets and runtime mismatches. It then verifies that Unity saved the requested 3840 x 2160 RGBA PNG. The script samples the image to reject an empty or flat frame.

A passing check still needs a visual comparison for proportions, textures, pose and clipping. Face, hair and tabard design use defaults. The standard `-armory` command alone skips the Unity capture. On failure, inspect the `[unityipc-test]` lines in `userSettings\log.txt` and the player output in `userSettings\unityRenderer.log` beside the executable. Those files may include local paths. Keep them and the profile private.
