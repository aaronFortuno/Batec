# Runtime libraries

Batec's original code is MIT-licensed. It loads a separate, replaceable
`libmpv-2.dll` at runtime. The MIT license does not apply to the DLL or its
dependencies. No third-party binaries are checked into this repository.

## libmpv

The development script uses the [LGPL x64 build by zhongfly](https://github.com/zhongfly/mpv-winbuild/releases/tag/2026-12-29-58b912f0c0).
The archive is `mpv-dev-lgpl-x86_64-20261229-git-58b912f0c0.7z`.
SHA-256 of archive: `82862d7fe56656b42ee7fcb1645424a489803aef7e033ac8c7a40c4bfe8ecfa0`.
SHA-256 of extracted DLL: `f236387c139f219e1f5aa808aa84e83c8c01efbe8366545dd21a0ced6789c29f`.

- [mpv source at 58b912f0c0](https://github.com/mpv-player/mpv/tree/58b912f0c0eeb94e29d81883a1859aa8f42feeaf)
- [mpv licensing details](https://github.com/mpv-player/mpv/blob/58b912f0c0eeb94e29d81883a1859aa8f42feeaf/Copyright)
- [Build recipes, dependencies and patches](https://github.com/zhongfly/mpv-winbuild/tree/2026-12-29-58b912f0c0)
- [Build log](https://github.com/zhongfly/mpv-winbuild/actions/runs/52558628653)
- [FFmpeg](https://ffmpeg.org/) is included in that build. The provider identifies the libmpv variant as LGPL 2.1 or later with LGPLv3 FFmpeg.
- [LGPL 2.1](https://www.gnu.org/licenses/old-licenses/lgpl-2.1.html), [LGPL 3](https://www.gnu.org/licenses/lgpl-3.0.html), [GPL 3](https://www.gnu.org/licenses/gpl-3.0.html)

An ABI-compatible x64 build of libmpv 2 can be substituted next to the executable.
There is no signature lock. Check the actual licenses and corresponding source
requirements for the build you choose before redistributing any libraries.
The separate FFmpeg executable in the test setup generates test fixtures only.

## mpv public client header

Copyright (C) 2017 the mpv developers

Permission to use, copy, modify, and/or distribute this software for any
purpose with or without fee is hereby granted, provided that the above
copyright notice and this permission notice appear in all copies.

THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
