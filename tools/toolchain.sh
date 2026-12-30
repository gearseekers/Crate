#!/bin/sh
# Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
# Builds the compiler that Crate is made with, into /opt/m68k-elf. Debian or Ubuntu, as root; takes a quarter of an hour.
set -e
apt-get install -y gcc-13-source binutils-m68k-linux-gnu libgmp-dev libmpfr-dev libmpc-dev flex bison g++ make
mkdir -p /opt/m68k-src/obj && cd /opt/m68k-src && tar xf /usr/src/gcc-13/gcc-13.*.tar.xz && cd obj
../gcc-13.*/configure --target=m68k-elf --prefix=/opt/m68k-elf --enable-languages=c --disable-nls --disable-libssp --disable-libquadmath \
  --disable-shared --disable-threads --disable-multilib --with-cpu=m68000 --without-headers --disable-bootstrap \
  --with-as=/usr/bin/m68k-linux-gnu-as --with-ld=/usr/bin/m68k-linux-gnu-ld
make -j"$(nproc)" all-gcc && make install-gcc
