# How Crate works, and how to build it

## Aminet

The Aminet tab holds all of Aminet: new arrivals, every drawer, and a search over names and descriptions. Click Get the
list once (2 MB to fetch, 5 MB on disk); Refresh list fetches a newer one. In a Shell:

    crate aminet get              crate aminet <words>            crate aminet new
    crate info aminet:util/app/IconAction                         crate install aminet:util/app/IconAction

What it does with an archive that comes without instructions:

- Reads the .readme first, and refuses files for other systems or for a newer AmigaOS than yours.
- Programs get a drawer in your programs drawer. Music, pictures and documents, and anything that is not .lha, .lzh, .zip or a disk image, go
  to `SYS:Downloads` (`crate downloads <drawer>` changes that).
- A library in the archive is put in LIBS: only if it is certain which one fits your processor. Only packages from
  util/libs may update a library you have; others just fill in missing ones.
- If there is an installer, it asks whether to run it. Everything that installer adds, changes or deletes is written down, so Undo
  and Remove work for that too (`src/inst.c`). Disk images (.adf, .adz and .dms) are unpacked like any archive (`src/disk.c`).
- Removing and power-cut repair work as for any package. `crate upgrade` notices newer uploads.

Aminet signs nothing. With AmiSSL, files come from aminet.net over https with the certificate checked, which proves they
are Aminet's copy, not that they are harmless. Without AmiSSL they come over plain http.

## Package sources

Reads amipkg repositories (schema 1, recipes 1 and 2) unchanged. amipkg's own and the Gear Seekers one, which Crate updates itself from, are preset. Add, remove and
reorder them in the Sources tab, or with `crate repo add <name> <address> <key>`. `crate repo official` brings the preset ones back. The first repository that has a package wins; `repo:package` picks one.
Upgrades stay with the repository a package came from.

## Rules it keeps

- A catalogue is used only if its Ed25519 signature matches that repository's key, and never if older than the one held.
- An unsigned repository with an https address is fetched over https only, and the site's certificate must be good.
- Only one Crate changes things at a time, whether in its window or a Shell.
- A download is used only if its SHA-256 matches the signed catalogue.
- `undo` takes back the last command, and undoing twice brings it back. `back` returns to the version before; both hold the
  package there until `release`. `repair` puts back missing or changed files and saves the user's copy first. All of it goes
  through the same journalled install and remove, so a power cut is no different there (`src/past.c`).
- `setup` makes Crate its own installer; the window offers it on the first start (`src/setup.c`).
- Each package goes in completely or not at all. After a crash or power cut the next run repairs it (`journal`).
- Replaced files are saved and put back on removal. Files you edited are kept or saved.
- A newer library is never replaced by an older one. Files owned by another package (amipkg's too) are left alone.

## Updating Crate

Crate lists itself among what is installed and updates itself from the Gear Seekers source, into the drawer it runs from.
The version before stays beside it as `crate-previous`. If the power fails in the instant between the two and `crate` is
missing, run `crate-previous`: it finishes or undoes the update.

A replaced file that another program still has open cannot be deleted. Crate moves it aside as `cr-<number>.old`, says so,
and deletes it on a later run.

## On a slow Amiga

Everything has to work on a 7 MHz 68000 with 2 MB. The checksums and the arithmetic of the signatures are therefore written in
assembly (`src/sha256.S`, `sha512.S`, `field.S`). There, checking and storing the list of 231 packages takes a minute or two, and a
list that has not changed is not checked again. Aminet's list of 86,000 files takes a quarter of an hour to sort, so setup leaves
it out on such a machine.

## Source

| File | Job |
|---|---|
| `src/rt*.c`, `start.S` | small runtime on exec and dos.library, no C library |
| `src/hash.c`, `ed25519.c`, `text.c`, `lha.c` | checksums, signatures, JSON and versions, unpacking |
| `src/sha256.S`, `sha512.S`, `field.S` | the slow parts of those, for the 68000 |
| `src/cat.c` | repositories, catalogues, compact on-disk index |
| `src/net.c` | HTTP and HTTPS downloads |
| `src/aminet.c`, `inflate.c` | Aminet's list, search, readmes; unpacking .gz |
| `src/tls.c`, `tlstab.h` | https through AmiSSL. AmiSSL 6 moved every call, so there is one table for it and one for 4/5 |
| `tools/gentls.py` | makes `tlstab.h` from the official AmiSSL headers |
| `src/plan.c` | recipe + archive listing -> list of files, and the rules for Aminet archives |
| `src/install.c`, `receipt.c` | journalled install/remove, records |
| `src/past.c` | undo, going back a version, repairing |
| `src/inst.c`, `disk.c` | programs' own installers, disk images |
| `src/needs.c`, `found.c` | which libraries a program uses, programs installed by hand |
| `src/github.c` | projects on GitHub as sources |
| `src/lang.c`, `lang/*.txt`, `tools/lang.py` | the other languages |
| `src/report.c`, `setup.c` | problem reports, setup |
| `src/main.c` | commands. The program name is set in `app.h` |
| `src/gui.c` | the window, drawn on Intuition with the user's own font and pens; it runs the same commands |
| `src/demo.h` | test builds only: plays a script in the window and takes pictures |
| `tools/mkicon.py` | draws the icon |
| `tools/mkpics.py` | draws `src/pics.h`, the coloured pictures in the window |

## Building

On Debian or Ubuntu, as root:

    sh tools/toolchain.sh            # builds gcc for m68k-elf; a quarter of an hour, once
    pip install "amitools[vamos]"
    make

`build/crate.bin` is the program and `build/Crate.languages` the translations. No Amiga SDK is needed.

Do not use Debian's `gcc-m68k-linux-gnu` as the compiler. Whatever its options, it takes it that words may lie at odd addresses,
and what it makes crashes on a plain 68000.

## Tests

- `tests/run.sh` tries the whole program in vamos, against a web server of its own. Some of it needs a clone of amiga-pkg, copies of
  Aminet's INDEX.gz and TREE, and a few packages, in `ref` and `packages` next to this drawer.
- `tests/gui.py <drawer>` does the same for the window, and puts pictures of it in that drawer.
- `LOOK=1 tests/gui.py <drawer> hand` tries it with 256 and with 16 million colours, in `tests/bigvamos.py`: whatever was scrolled has to be
  what drawing it all again gives. `VAMOSX=1024x768x24` does that for the other tests of the window.
- `tests/asm.py` checks the assembly against Python, and `tests/inflate.py` the unpacker against zlib.
- `tests/test_core.py` is about signatures and LHA archives, `tests/fuzz.c` about damaged files.

## Translations

Each file in `lang` has one text per line, in the order of `english.txt`. `python3 tools/lang.py check` says what is wrong or missing.
