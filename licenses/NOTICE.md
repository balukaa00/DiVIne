# Credits

DiVIne contains no game code or assets. It builds on this published work:

- **Kerosene** (https://github.com/ACDevkit/Kerosene), MIT, see `Kerosene-LICENSE.txt`. Methods for spawning, money, relationship, outfits, controllers, trackers, the Criminal Profile, the police search, fuel and car keys, and the vehicle, character, weapon, vehicle part, weapon part, clothing and item lists (reformatted).
- **ReSerendipity**, Kerosene pull request 223 (Add All to Wardrobe), MIT as part of Kerosene. How clothes are added to a wardrobe, and at what pace. The way clothes, hair and beards are put on, and kept in the save, also follows Kerosene and its contributors. So do the fitness levels (Daniel210191, codeApe-7 and Syarx) and how a crowd is found and made to run or fight. Holding back witness reports comes from VISE, and the autosave from ViceHook.
- **Weapon customisation** also follows Kerosene (idea: HassanHitman88; adding a part beside another: Maxello1), and so do its catalogue of weapon parts and finishes and the count of collectables found. The names of the weapon and animal pictures come from Kerosene (afkarxyz). Playing as someone else, and holding the game's saves meanwhile, follow ViceHook and Kerosene.
- **VISE** (https://github.com/letilav0/VISE), MIT, below. Story flow methods, mission ids and number plates.
- **ViceHook**, MIT, see `ViceHook-LICENSE.txt` and `ViceHook-NOTICE.md`. Reference for the script hook, the way vehicle parts are read and changed, and the paint colour list.
- **Save Garage** (NotHGM) and **VIce Studio** (Loomirr): which paint material each part number stands for. No code from either is included.
- **GTA VI NativeDB / ScriptHook VI** (https://github.com/modpapi/scripthook-vi), CC BY 4.0. Native names and ids.
- **gtadb.org**, CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/). Map locations, reformatted.
- **GTAVIMap** by jeanropke (https://jeanropke.github.io/GTAVIMap/). Most positions of collectables and activities in `data/collect.txt`. Its terms: "You may reuse the data collected by GTAVIMap, subject to the rights of the game's owners."
- **GTA6Help** (https://gta6help.com/map/data/), CC BY 4.0. Published those positions as game coordinates, and some spots of its own.
- **Open GTA 6 Map** by fbritoferreira (https://github.com/fbritoferreira/gta6), CC BY 4.0. Hidden packages, yellow loot boxes, messages in bottles and clothing pickups. Selected, renamed and matched to items for DiVIne, like the others.
- **Items** follow Kerosene: its item catalogue (categories renamed) and the way items are given (ReSerendipity, Gamen0ut, badswine, Maxello1, realKarasu, AC-Storm-YT). **Map markers** follow VISE and ViceHook.

`THIRD-PARTY.txt` is Kerosene's own list of third-party notices.

## VISE

MIT License

Copyright (c) 2026 letilav0

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## Vehicle pictures

`src/ttpf.cpp` and `src/ttpf.h`, the reader for the game's texture store, are from Kerosene (MIT) unchanged, and so is the list of picture names. They contain:

- a port of [bcpack-rs](https://github.com/Ahmet-Dedeler/bcpack-rs) by Ahmet Dedeler (https://ahmetdedeler.com), MIT or Apache-2.0, whose tiling follows paryzius' ttpf-viewer and whose store layout follows the SixNG format notes;
- tables from [silicon-rans](https://github.com/microsoft/silicon-rans), copyright (c) Microsoft Corporation, MIT;
- MurmurHash3 by Austin Appleby, public domain.

The MIT License: permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions: the above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software. The Software is provided "as is", without warranty of any kind, express or implied, including but not limited to the warranties of merchantability, fitness for a particular purpose and noninfringement. In no event shall the authors or copyright holders be liable for any claim, damages or other liability, whether in an action of contract, tort or otherwise, arising from, out of or in connection with the Software or the use or other dealings in the Software.
