<p align="center"><img src="docs/pictures/crate.png" width="56" height="60" alt=""></p>
<h1 align="center">Crate</h1>
<p align="center">A package manager for your Amiga, by Nicholas Cole / Gear Seekers<br><a href="https://crateapp.xyz">crateapp.xyz</a></p>

![Crate, showing the graphics packages](docs/pictures/light.png)

Find software, install it with a click and keep it up to date, from Workbench or the Shell. Crate brings together package sources, all of
Aminet, and projects on GitHub. It needs no MUI and no LhA, and it runs on a plain 68000.

## What it does

| | |
|---|---|
| **All of Aminet, in the same window**<br>Browse the drawers, search the whole archive and read the readme before you decide.<br>![Aminet tab](docs/pictures/aminet.png) | **It finds the libraries a program needs**<br>Crate looks inside what it installs, tells you what is missing and offers to fetch it.<br>![Missing MUI classes](docs/pictures/needs.png) |
| **It knows what you installed yourself**<br>It recognises programs you put there by hand, and tells you which have a newer version.<br>![Programs found on the disk](docs/pictures/found.png) | **Changed your mind? Undo it**<br>Undo takes back an install, an upgrade or a removal. You can also go back a version, or repair damaged files.<br>![Installed tab with Undo](docs/pictures/undo.png) |
| **Programs with their own installer**<br>Crate can run it, writes down every change, and can take all of it back. Disk images work too.<br>![Own installer](docs/pictures/installer.png) | **Projects on GitHub**<br>Search for one and follow it. Crate picks the file for your Amiga and tells you about new releases.<br>![GitHub search](docs/pictures/github.png) |
| **See it before you install it**<br>Some programs have pictures, shown in as many colours as your screen has.<br>![A picture of VisualPrefs](docs/pictures/pictures.png) | **In twelve languages**<br>Dansk, Deutsch, English, Español, Français, Italiano, Nederlands, Norsk, Polski, Português, Suomi, Svenska.<br>![Crate in German](docs/pictures/german.png) |

It uses your Workbench's own colours and font. Click the moon for dark mode:

![Crate in dark mode](docs/pictures/dark.png)

If the power fails halfway through an install, Crate finishes the job or puts everything back the next time it starts. Its own sources are
signed, and nothing from them is used unless the signature and the checksum are right.

## What you need

- AmigaOS 3.x on a 68000 or better, with 2 MB of memory. No FPU and no graphics card.
- A running TCP/IP stack, such as Roadshow, AmiTCP or Miami.
- For secure (https) sites, GitHub among them: a 68020 or better and AmiSSL. Crate offers to install AmiSSL for you.

## Installing it

1. Download [the newest version](https://crateapp.xyz) and unpack it anywhere, even in the RAM disk.
2. Double-click Crate. It offers to set itself up: it copies itself to your disk, makes the `crate` command work in every Shell and
   fetches the package lists.
3. Pick something. Crate keeps itself up to date from here on.

[ReadMe.txt](ReadMe.txt) explains every part of it. In a Shell, `crate` by itself lists the commands:

    crate search editor
    crate install vim
    crate upgrade
    crate undo

## Something wrong, or missing?

In Crate, choose **Report a problem** in the Crate menu, or **Suggest this package** in the Packages menu. You can also write to us at
[crateapp.xyz/contact](https://crateapp.xyz/contact), or open an issue here.

If a translation sounds wrong, please tell us, or change it in `lang` and send a pull request.

## Building and changing it

[docs/DEVELOPING.md](docs/DEVELOPING.md) says how to build Crate, how it works inside and how to run the tests. Pull requests are welcome.

## Licence

Copyright (C) 2026 Nicholas Cole / Gear Seekers.

Crate is free software under the [GNU General Public License, version 3](LICENSE). You may use, share and change it. If you pass on a changed
version, you must pass on its source under the same terms. It comes with no warranty. Versions before 0.17 were under the MIT licence.
