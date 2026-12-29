# libopenmpt component attributions

The pinned libopenmpt 0.8.11 source archive is fetched at build time; its
source files and license headers are not vendored in this repository. The
following notices supplement `LIBOPENMPT-LICENSE.txt`, `MPT-BSD-3-CLAUSE.txt`,
`MPT-BSL-1.0.txt`, `TINYFFT-LICENSE.txt` and
`DIGIBOOSTER-ECHO-LICENSE.txt`.

## MO3 decompression

`soundlib/Load_mo3.cpp` identifies Johannes Schultz / OpenMPT Devs and the
open-source UNMO3 project by Laurent Clévy. Its modified decompression code was
relicensed to BSD with Laurent Clévy's permission. Preserve that header and
attribution; do not substitute the standalone UNMO3 package's mixed terms.

- Implementation: https://github.com/OpenMPT/openmpt/blob/libopenmpt-0.8.11/soundlib/Load_mo3.cpp
- Upstream UNMO3 reference: https://github.com/lclevy/unmo3

## OPL and Opal

`soundlib/OPL.cpp` credits Schism Tracker contributors bisqwit, JosepMa and
Malvineous, with code relicensed from GPL to BSD with permission.
`soundlib/opal.h` identifies Shayde/Reality's Opal emulator as public domain,
with minor modifications and additional fixes by JP Cimalando. `Load_ams.cpp`
and `ITCompression.cpp` also identify public-domain origins. Preserve the
applicable source headers and credits; no new license text is invented here.

- OPL: https://github.com/OpenMPT/openmpt/blob/libopenmpt-0.8.11/soundlib/OPL.cpp
- Opal: https://github.com/OpenMPT/openmpt/blob/libopenmpt-0.8.11/soundlib/opal.h
- Reality Adlib Tracker reference: http://www.3eality.com/productions/reality-adlib-tracker

## Other components

TinyFFT is copyright (c) 2017 Ryuhei Mori under BSD-2-Clause; see
`TINYFFT-LICENSE.txt` and https://raw.githubusercontent.com/ryuhei-mori/tinyfft/master/LICENSE.
DigiBooster Echo is copyright (c) 2014 Grzegorz Kraszewski under BSD-2-Clause;
see `DIGIBOOSTER-ECHO-LICENSE.txt`. Source archive:
https://os4depot.net/share/library/audio/digibooster3.library.lha,
SHA-256 `8d258bcd56e8fe6b34173806361ecdd1fb689d2eb8adeeea8c6637c2cd398207`.

Disabled miniz, minimp3, stb_vorbis, mpg123, external ogg/vorbis, zlib,
PortAudio and sndfile components are not compiled in the minimal configuration,
so their license texts are not required for code absent from the binary.
