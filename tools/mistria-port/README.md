# Fields of Mistria port: save folder

`save-folder.patch` is for [fields-of-mistria-android](https://github.com/zwaetschge/fields-of-mistria-android) v0.1.8 (MIT). The port's launcher chooses `Android/media/ch.plum.fieldsofmistria` for saves, but `imp_getenv` always gave the game the folder under `Android/data`, which other apps can't open. With the patch the game uses the launcher's folder, and saves in the old one are moved there without overwriting any.

It is part of the fork PepePondo/fields-of-mistria-android (branch `porthub`), which the recipe installs. The fork has its own app ID, `ch.plum.fieldsofmistria.porthub`, so the folders are named after that.

Tested on a Retroid Pocket 5 (2026-12-18): an old save was moved, 16 saves came from Steam Cloud, and one made on a PC loaded. Not tested: a save made on the device loading on a PC, so upload stays off.
