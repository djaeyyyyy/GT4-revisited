# File formats

Worked out from retail discs: Gran Turismo 4 `SCUS-97328` v1.01 and Gran Turismo 4 Prologue
`SCPS-15055` v1.01. All values are little endian unless marked. ✅ implemented, 🔎 partly
understood, ❓ not yet investigated. Formats shared with Gran Turismo 3 are documented in the
shared engine ([engine/gt3r/docs/FORMATS.md](../engine/gt3r/docs/FORMATS.md)) and only named
here.

What Gran Turismo 4 Spec II's program module adds and changes: [formats/spec_ii.md](formats/spec_ii.md).

[GT Mode campaigns](design/campaigns.md) describes the career manifests, event and dealer
references, unlock conditions, opponent liveries and save companions used by GT4 Revisited.

## Disc layout ✅ (`src/gt4r/disc/disc.*`)

ISO9660, 2048-byte sectors. The retail disc has two layers, each with its own file system:
the second's primary volume descriptor is the sector where the first's volume ends (as on the
dual-layer Gran Turismo Concept disc).

| File | Purpose |
|---|---|
| `SYSTEM.CNF` | `BOOT2 = cdrom0:\SCUS_973.28;1`, `VER`, `VMODE` |
| `SCUS_973.28` | Boot ELF: loads IOP modules, then `CORE.GT4` |
| `CORE.GT4` | The game program, packed: the same container as `CORE.GT3`, three segments |
| `IRX/`, `IOPRP300.IMG`, `NET/`, `EPSON/` | IOP modules, network configuration, printer drivers |
| `GT4.VOL` (layer 0) | The game's files: 18,352 |
| `GT4L1.VOL` (layer 1) | The movies: 67 files |

Prologue is a single layer with one `GT4.VOL` (2,592 files).

## Volumes ✅ (`src/gt4r/disc/archive_index.*`)

A volume starts with a table of contents in Gran Turismo 3's layout (magic `0xACB990AD`,
u16 2, u16 2, ...).

- **Prologue** reads that table. A file flagged as packed (flag 2) is packed as below, not a
  gzip member.
- **Gran Turismo 4** does not read it: its 2,722 entries are leftovers (the same table is in
  both volumes, and most entries point at unrelated data). The index the game reads starts on
  a later 0x800-byte page, the one its program names (below):

```
0x00 u32 magic 0xACB990AD, u16 1, u16 3
0x08 u32 index size in bytes (header, page table, packed pages)
0x0C u32 pages the index takes: file data starts at index + pages x 0x800
0x10 u16 page size (0x800), u16 packed page count
0x40 u32 page ends[count + 1], each XOR 0x14AC327A x (its position + 1);
     page i is the bytes [ends[i], ends[i + 1]) from the index start
```

Each page is a raw DEFLATE stream of 0x800 bytes, every byte of the result XOR 0x55. Only
one of the 407 pages' streams has an end marker, so a reader stops at 0x800 bytes.

```
0x00 s16 kind      0: entries; else a search page (keys to find a page by name; not needed
                   to list the files)
0x02 s16 items     two per entry (its key and its value)
0x04 s32 next page, s32 previous page
...                keys and values, from 0x0C
end  per entry, backwards from the page's end:
     u16 key offset, u16 key size, u16 value offset, u16 value size
```

- Key: u32 parent folder id, **big endian**, then the name (not terminated).
- Value: u8 kind, then
  - 0 folder: u32 id
  - 1 file: u32 page, u32 time (seconds since 1970), u32 size
  - 2 packed file: u32 page, u32 time, u32 stored size, u32 size

The root folder is `.` (id 1, parent 0). A file's data is at index start + (index pages +
its page) x 0x800. Names keep their case (`projects/arcade/US/CarRoot.gpb`).

**Packed files**: `C5 EE F7 FF`, s32 minus the unpacked size, then a raw DEFLATE stream.
14,261 of the 18,419 files are packed.

A disc's fingerprint (`DiscInfo::digest`) is SHA-256 over the packed `CORE.GT4` and each
volume's index bytes (Prologue: its table of contents).

**The program's page**: each release's program holds a record of itself: the product code
(`SCUS-97328`) twice, each in 16 bytes, the region string in 4 (`us`), then the u32 page the
volumes' index starts on, the same for both layers. Prologue's record has 0 there: it reads the
front table, at the volume's start. The volumes hold no pointer to the index.

| Program | Record's page at | Page |
|---|---|---|
| SCUS-97328 v1.01, v2.00; SCES-51719 | 0x68BB24 | 0x2159 |
| SCPS-17001 | 0x6824A4 | 0x2159 |
| SCKA-30001 | 0x68BAA4 | 0x2159 |
| SCUS-97436 | 0x6E0E24 | 0x22B7 |
| SCPS-15055 (Prologue) | 0x555EAC | 0 |

Opening a disc reads the index on that page when it has an index header. Without the record, or
with no header there, it searches the volume's first 64 MB for the first page with one. A record
of 0 skips the search when the front table's packed files are where it says (Gran Turismo 4's
leftover table has 2 of 743 right).

The US disc has two releases, v1.01 and v2.00 (`SYSTEM.CNF` `VER`). They share the boot
program, `CORE.GT4` and every file but 9: in `crs/` 20r60r, grandcanyon, hongkong, lasvegas,
newyork and the reverse layouts r_20r60r, r_grandcanyon, r_hongkong and r_newyork. Each of the 9
keeps its size and section table; only pictures in the race view's scenery (slot 1) differ, a
parked ambulance's side, front and back, which v2.00 leaves blank white. Everything the program
reads from v1.01 it reads from v2.00 the same, and both keep their saves in `BASCUS-97328`.

### The online public test (SCUS-97436 v1.00)

A later build of the program on a single-layer disc: `SYSTEM.CNF` boots `SCUS_974.36` (491,900
bytes), and one `GT4.VOL` holds 19,340 files with a paged index as above.

**The program** (`src/gt4r/disc/program_cipher.*`): its `CORE.GT4` (2,269,619 bytes) is the
retail packing enciphered.

```
0x00      8 bytes  the nonce
0x08      ...      the retail packing (u16 0x0101, u32 unpacked size, raw DEFLATE) under Salsa20/20
                   with a 128-bit key, the block counter from 0
end - 4   u32      a check word (not CRC-32 of the file, its body or the plain bytes; not read)
```

The key is 16 bytes of the boot program each XOR 0x55: the table at file offset 0x734C8 of
`SCUS_974.36`. The reader finds it by trying each 16 bytes of the boot program at a 4-byte
boundary until one opens `CORE.GT4` to a stream that unpacks to its stated size (6,505,204
bytes). A plain `CORE.GT4` (every retail disc) is read as it is.

**The sound** is in the retail formats and other folders; the disc reader presents each file at
its retail path (`src/gt4r/disc/release_layout.*`), 3,804 files:

| On the disc | Presented as |
|---|---|
| `sound_gt/sound/se.inf` | `sound/gt4se.inf` |
| `sound_gt/sound/` (banks, `sdvol.dat`, `roadnoiz.es`, `vcse.raw`) | `sound/` |
| `carsound/` (`engine/`, `normal0`..`3/`, `turbo0`..`3/`) | `sound/` |
| `sound_gt/ads/us/` (streamed music: `ads.inf`, `.ads`, `.adm`) | `bgm/us/` |
| `sound_gt/spu/us/` (sequenced music: `mid.inf`, `.ins`, `.sqt`) | `music/us/` |

It has no `narration/us/*.ads` streams (only `narration.inf`). Its license demonstrations
(`replay/license/`) are 85 each under `cnl`, `eul` and `krl` and one `jpl`, none under `usl`,
though its database's license rows are `usl...`. The race's sound tables of its
program: [formats/sound.md](formats/sound.md) "The online public test".

### Gran Turismo 4 Spec II 1.10

The online public test's disc with a mod: the same boot program and product code, its `CORE.GT4` with a module of its own added to
the program (11 KB; [formats/spec_ii.md](formats/spec_ii.md)), and one `GT4.VOL` of 26,891 files. `src/gt4r/disc/disc.*` tells it by
the names of the script calls its module adds (`DiscInfo::mod`), since its product code is the online public test's.

## What is on the disc

`gt4tool survey` prints this from a disc. Gran Turismo 4, by folder:

| Folder | Files | Contents |
|---|---|---|
| `piece/` | 5,074 | `Tex1` pictures for the menus (logos, car pictures), `STRB`, prize `MDLS` |
| `sound/` | 3,604 | `ENGN` engine sounds, `INST` banks, `GTSE` effect indexes |
| `car/` | 2,575 | `CAR4` car models and `Pat0` paint data |
| `wheel/`, `tire/`, `wing/` | 2,575 | `MDLS` models |
| `specdb/` | 1,801 | the car database: `GTDB` tables, `GTID` ids, `GTST` strings |
| `replay/` | 738 | demonstration replays as memory-card saves |
| `projects/` | 671 | the menus: `ADCH` scripts, layouts as text, `gpb1`/`gpb2` pictures, `RT03` text |
| `usedcar/`, `config/`, `script/` | 499 | `ADCH` scripts, `.mwidget` layouts |
| `crs/` | 348 | courses, their driving lines (`MDLS`) and `.ad` files |
| `bgm/`, `narration/` | 260 | `SShd` streams, `MADS` index, `BMRK` markers |
| `mpeg/` | 67 | MPEG-2 movies, `ipua` stills |
| `description/` | 1 or 2 | the cars' descriptions in Japanese (`JP/`) and Korean (`KR/`): texts in `gpb2` packs ([formats/menu.md](formats/menu.md)) |
| others | | fonts, music sequences, race display pictures, cameras, icons |

## Formats

| Format | Where | State |
|---|---|---|
| `Tex1` texture sets | `.img` files; inside cars, courses, models, menus | ✅ the shared decoder, unchanged |
| `SShd` streams (`.ads`) | `bgm/`, `narration/` | ✅ shared, unchanged |
| MPEG-2 movies (`.pss`), `ipua` stills | `mpeg/` | ✅ shared, unchanged |
| `ENGN` engine sounds | `sound/engine/` and others | ✅ shared, unchanged; 5 of 3,576 files store their layers out of order, which `audio::parse_engine_bank` reads ([formats/sound.md](formats/sound.md)) |
| `GTRC` camera scripts | `cameras/` | ✅ shared parser reads them |
| `.pmb` menu pages | `menu/pause1..3.pmb`, `replay_panel1, 2.pmb` | ✅ shared parser reads them; unused by the program ([formats/strobe.md](formats/strobe.md)) |
| `STRB` race movies | `menu/common/*.strb` (the pause menu, the results) | ✅ read and played with their scripts ([formats/strobe.md](formats/strobe.md)) |
| `Mot1` camera motions | course slots 52, 53 | ✅ the start's shots ([formats/camera.md](formats/camera.md)) |
| `MLTX` strings, `GTBR` brake parts, `race/flare.bin` | | ✅ shared parsers read them |
| Course sections `Vls0`, `CRSS` | `crs/` | ✅ shared parsers read them |
| `INST` instrument banks | `sound/`, `music/` | ✅ programs, tones, effect programs and effect sequences ([formats/sound.md](formats/sound.md)); ❓ two small tables |
| `Ssqt` sequences (`.sqt`) | `music/` | ✅ read and played by the sound driver (`audio/sound_driver.*`) |
| `MSEQ` 2 / `MADS` 2 music indexes, `BMRK` markers, `GTSE` effect names, `SDVL` mix levels | `music/`, `bgm/`, `sound/` | ✅ ([formats/sound.md](formats/sound.md)) |
| `FT01` fonts | `font/*.fnt` | ✅ ([formats/menu.md](formats/menu.md)) |
| `KNJI` double-byte fonts | `font/*.kf` | ✅ ([formats/menu.md](formats/menu.md) "Double-byte fonts"); ❓ which file a language's menus use |
| `MDLS` models | cars, wheels, tires, wings, courses, prizes, characters | ✅ models, their scripts and a car's callbacks ([formats/model.md](formats/model.md), [formats/course.md](formats/course.md) "Scripts"); ❓ skinned sets |
| `CAR4`, `Pat0` | `car/` | ✅ the parts, the paints, the camera mounts and lamps of the info block ([formats/model.md](formats/model.md)); ❓ the rest of the info block |
| Courses | `crs/` | ✅ the container, the scenery, the road `RNW4`, the environment block, billboards, lamp glows, the course map ([formats/course.md](formats/course.md), [formats/race_display.md](formats/race_display.md)), the replay cameras `REP4` ([formats/camera.md](formats/camera.md)), the photo locations `CRPM` ([formats/photo.md](formats/photo.md)); ❓ cones and boards `GDGT`, camera motions `Mot1` |
| `GTDB` / `GTID` / `GTST` | `specdb/` | ✅ the tables, labels and strings, the parts tables' columns ([formats/database.md](formats/database.md)); ❓ the events', opponents' and other tables' columns |
| `ADCH` scripts | the menus, game flow, settings | ✅ read, listed and run by the interpreter, waits included ([formats/script.md](formats/script.md)); the menus' classes of the program are written ([formats/menu.md](formats/menu.md)) |
| Layouts (`.mproject`, `.mwidget`: text), `gpb0` / `gpb1` / `gpb2` pictures, `RT02` / `RT03` text | the menus | ✅ read, drawn, and run from the game's scripts ([formats/menu.md](formats/menu.md)) |
| The saved game (`BASCUS-97328GAMEDATA`: game data, `garage`, icons) | a memory card | ✅ written and read ([formats/save.md](formats/save.md)); 🔎 not yet tried with a real card's save |
| Replays, saves | `replay/` | ✅ the license tests' demonstrations: the race's header and the pad records, deciphered ([formats/replay.md](formats/replay.md)); ❓ the memory card's replay files (the same body) not written |

Prologue mixes the two generations: Gran Turismo 4's database files (stored plain, earlier
columns), `ADCH` scripts and menus next to Gran Turismo 3's car files (`GTM1`), roads (`GTRW`),
drivers' lines and course tables, `GTTR` tires, `IMGS` picture sets, `gpb0` pictures and `RT02`
text. Each, and how it is read: [formats/prologue.md](formats/prologue.md) ✅.
