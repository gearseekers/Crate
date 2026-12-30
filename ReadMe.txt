Crate 0.17 - a package manager for AmigaOS 3.x
By Nicholas Cole / Gear Seekers
http://crateapp.xyz

TO INSTALL
  Unpack this anywhere and double-click Crate. It offers to set everything up:
  it copies itself to SYS:Crate (or a drawer you choose), makes the crate
  command work in every Shell, and fetches the package lists. On a 68020 or
  better it offers AmiSSL too, for packages on secure (https) sites.
  In a Shell: crate setup

IN WORKBENCH
  Type to search or choose a category, pick a package and click Install.
  Crate then says how big it is and where it goes. Change drawer puts it
  somewhere else.
  The Aminet tab does the same for everything on Aminet.
  Installed shows what you have. Open starts it, Undo takes back whatever you
  did last. The Packages menu can also hold a program at its version, go back
  to the version before, and repair missing or damaged files.
  Find programs, on the Installed tab, looks through your disks for what you
  installed yourself and tells you which of it has a newer version. Upgrade
  brings one up to date in the drawer it is in. Your icons and settings stay
  as they are, and Undo puts the old version back. Look after only writes down
  what is there, so that Crate can tell you about new versions.
  Some packages have pictures: a small one appears next to the description, and
  Pictures shows them properly. Crate keeps only the thumbnails, about 170 KB,
  and fetches a full picture when you ask for it. To do without, switch off
  Show pictures in the Crate menu, or type: crate pictures off
  Sources is where you add or remove other people's package sources.
  A project on GitHub can be a source as well: click Add source and give its
  address, such as github.com/owner/name. Crate then follows its newest
  release, picks the file that suits your Amiga, and tells you when there is a
  new one. If a project offers several programs, put # and a word from the
  right file's name behind the address. Search GitHub, next to it, looks for
  Amiga projects there; pick one and click Follow.
  Some programs use libraries that nobody mentioned, above all those from
  GitHub and Aminet. Crate looks inside what it installs, tells you which ones
  are missing and offers to get them. What it needs, in the Packages menu, does
  the same for something you have already.
  When you remove a program, Crate offers to remove what came along with it and
  nothing else needs. Remove leftovers, in the Packages menu, does that later.
  What's new, next to Remove or Upgrade, shows what changed in a version if its
  source says so. For GitHub that is the project's own release notes.
  Tell me about updates, in the Crate menu, looks for newer versions when the
  Amiga starts, at most once a day, and shows a message only if there are any.
  It is off until you choose it.
  Save my setup, in the same menu, writes a small text file with your sources
  and what you installed from them. Restore a setup installs all of that again,
  on this Amiga or on another. It brings back the programs, not their settings
  or your own files, so it does not replace a backup.
  The moon at the top right switches to dark mode.

OTHER LANGUAGES
  Crate speaks Dansk, Deutsch, English, Español, Français, Italiano,
  Nederlands, Norsk, Polski, Português, Suomi and Svenska. It goes by the
  Amiga's own setting. The Language menu, or crate language <name>, picks
  another one. Descriptions of packages come from their sources and stay as
  they are. Polish needs a font with its letters, as every Polish program does.
  Did we get a word wrong? Tell us at crateapp.xyz/contact

PROGRAMS WITH AN INSTALLER, AND DISK IMAGES
  If something comes with an installer of its own, Crate asks whether to run
  it. The installer opens its window and puts its questions as always, while
  Crate writes down every file it adds, changes or deletes. So Undo and Remove
  work for that too, lines in S:User-Startup included. This takes Commodore's
  Installer, which is on Aminet as util/misc/Installer-43_3.
  Disk images (.adf and .dms) on Aminet are unpacked like any other archive. A
  floppy that starts by itself is kept as an image.

IF SOMETHING GOES WRONG, OR IS MISSING
  Report a problem, in the Crate menu, asks what happened and adds some facts
  about your Amiga and what went wrong last. You see all of it before you send
  it. If you would like an answer, add your e-mail address.
  Without a network, the report is saved in RAM:Crate-report.txt. You can paste
  it into the form at crateapp.xyz/contact on any computer. Questions and ideas
  are welcome there too.
  Suggest this package, in the Packages menu, tells us about something on
  Aminet or GitHub that the Gear Seekers source should have. Crate shows what
  it sends, and asks first.

IN A SHELL
  crate update                  get the latest lists
  crate search editor
  crate install <package>
  crate upgrade                 bring everything up to date
  crate undo                    take back the last change
  crate needs <package>         get libraries it uses that are missing
  crate tidy                    remove what came along and is no longer needed
  crate find                    look for programs you installed yourself
  crate adopt <name>            look after one of them, and update it
  crate aminet <words>
  crate github <owner/name>     follow a project on GitHub
  crate github search <words>   look for Amiga projects there
  crate news <package>          what is new in it
  crate check                   look for newer versions of what you have
  crate notify ON               do that when the Amiga starts
  crate save <file>             write down what you installed
  crate restore <file>          bring that back
  crate language <name>         speak another language
  crate report <what happened>  send us a problem report
  crate suggest <package>       tell us what our source should have

Typing just "crate" lists every command. It needs a running TCP/IP stack.
To go back a version without the network, Crate keeps the archives of what you
install if there is plenty of room. "crate clean ALL" deletes them.

Finding programs goes by name, and a name can mislead. So before Crate touches
anything, the package has to contain the very file you have. If it does not,
Crate says so and leaves yours alone.

Crate updates itself too. The version before is kept as crate-previous. If the
power fails during that and crate is gone, run crate-previous to repair it.

GitHub needs a 68020 or better with AmiSSL, and the Amiga's clock set right,
because Crate checks the site's certificate every time. GitHub answers no more
than 60 questions an hour from one address. What is in a release is up to its
author.

Files on Aminet are not signed, and anyone can upload there. Crate runs an
installer it finds in one only if you say so. Undo puts back files, but it
cannot make a program safe that is not. Only install what you trust.

Crate is free software under the GNU General Public License, version 3: use it,
share it and change it, but if you pass on a changed Crate, pass on its source
under the same terms. LICENSE has all of it. The source is at
github.com/gearseekers/Crate
Copyright (C) 2026 Nicholas Cole / Gear Seekers. It comes with no warranty.
