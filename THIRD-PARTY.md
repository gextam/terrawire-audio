# Parts by others

| Part | Used for | Licence |
| --- | --- | --- |
| [JUCE 8](https://github.com/juce-framework/JUCE) | Plugin formats, window, drawing, sound devices | AGPLv3 (or a commercial licence from JUCE) |
| [VST3 SDK](https://github.com/steinbergmedia/vst3sdk), as included in JUCE | The VST3 format | MIT, Copyright (c) 2025 Steinberg Media Technologies GmbH |
| ASIO SDK headers, as included in JUCE | Audio interfaces with an ASIO driver, in the app | GPLv3 (or a licence from Steinberg) |
| [RNNoise 0.2](https://github.com/xiph/rnnoise) | The noise filter, in the app | BSD 3-Clause, see below |
| [National Park](https://github.com/benhoepner/National-Park) typeface | The lettering on the panel | SIL Open Font License 1.1, see [assets/NationalPark-OFL.txt](assets/NationalPark-OFL.txt) |
| Emscripten's runtime library, musl, LLVM's libc++ and compiler-rt | The browser version | MIT, Apache 2.0 with LLVM Exceptions, see [web/THIRD-PARTY.txt](web/THIRD-PARTY.txt) |
| HarfBuzz, SheenBidi, jpeglib, libpng, zlib, FLAC, Ogg Vorbis, as included in JUCE | Text, pictures, files | Old MIT, Apache 2.0, IJG, libpng/zlib, BSD: the texts are in the [JUCE source](https://github.com/juce-framework/JUCE/blob/8.0.15/LICENSE.md) |

This software is based in part on the work of the Independent JPEG Group.

## VST3 SDK licence (MIT)

Copyright (c) 2025, Steinberg Media Technologies GmbH

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation
files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy,
modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software
is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES
OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

## RNNoise licence (BSD 3-Clause)

Copyright (c) 2007-2017, 2024 Jean-Marc Valin
Copyright (c) 2023 Amazon
Copyright (c) 2017, Mozilla
Copyright (c) 2005-2017, Xiph.Org Foundation
Copyright (c) 2003-2004, Mark Borgerding

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions
are met:

- Redistributions of source code must retain the above copyright
notice, this list of conditions and the following disclaimer.

- Redistributions in binary form must reproduce the above copyright
notice, this list of conditions and the following disclaimer in the
documentation and/or other materials provided with the distribution.

- Neither the name of the Xiph.Org Foundation nor the names of its
contributors may be used to endorse or promote products derived from
this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION
OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
