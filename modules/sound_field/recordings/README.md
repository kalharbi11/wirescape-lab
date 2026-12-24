# Sound Field recordings

The built-in recordings of Sound Field. `recordings.json` lists them (name, author, link, licence);
the `.wav` files are mono 16-bit 22050 Hz, ready to be compiled in.

**Add your own file**
1. Pick a WAV (any rate, mono or stereo, 8/16/24/32-bit or float). Only use sound that is CC0, public
   domain or yours: the web app is public and everyone downloads the sound and sees the credit.
   Aim for 15 to 20 s of calm sound with no gating or clipping. `--lowpass` is optional and takes out hiss.
2. From `app/modules/sound_field/` run:
   `python recordings.py add my.wav --id my_id --name "Short name" --author "Who" --link "page of the file" --licence "wording from the page" [--start 3 --seconds 18.5] [--lowpass 4000]`
   It filters, resamples, matches the level, crossfades the loop point, writes `recordings/my_id.wav`,
   and updates `recordings.json`, `recordings.h`, the tile menus in `presentation.json` and the peaks in `panel.json`.
3. From `app/`, build, update the Studio catalogue, then build again so Studio gets the new menu and waveform:
   `python tools/dev.py build --config Release`
   `python tools/gen_ui_catalogue.py --describe build/native/Release/wire-describe.exe`
   `python tools/dev.py build --config Release`
   The new recording then shows in each tile's sound menu.
4. Add a row to `notes/SOURCES.md` ("Samples and recordings"). `python recordings.py check` tells you if anything is out of date.

**The list order is permanent.** Patches store a recording by its position, so only add at the end;
never rename ids, remove files or reorder. Names are 18 characters at most. `sync` sets each tile's menu and maximum from the list.
