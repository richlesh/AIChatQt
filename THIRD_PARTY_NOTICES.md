# Third-party notices

AIChatQt is copyright (c) 2026 Glowing Cat Software and is licensed under the
**GNU Affero General Public License v3.0 or later** (AGPL-3.0-or-later). See the `LICENSE` file.

AIChatQt uses the third-party components below. Versions were read from `core/CMakeLists.txt`,
`CMakeLists.txt`, `ui/CMakeLists.txt` and the headers of the bundled files under
`core/resources/web/` (copies also in `resources/web/`). `tools/check_notices.py` fails when a
bundled version no longer matches this file.

Items marked **(unverified)** are stated from upstream knowledge; the repository itself does not
contain the license text or a header that proves them.

| Component | Version | License | Source | How it is used |
|-----------|---------|---------|--------|----------------|
| Qt 6 | 6.4 or newer (6.4.2 on Ubuntu 24.04; 6.8 to 6.12 on macOS/Windows) | LGPL-3.0 (also GPL-2.0/3.0 and commercial) | https://www.qt.io, https://www.qt.io/licensing | Dynamic link |
| Qt WebEngine (Chromium) | same as Qt | LGPL-3.0 for Qt WebEngine; Chromium and its dependencies under BSD-style and other licenses | https://doc.qt.io/qt-6/qtwebengine-licensing.html | Dynamic link (`aichat-ui`, `aichat-app`) |
| yaml-cpp | 0.8.0 (git tag) | MIT | https://github.com/jbeder/yaml-cpp | Fetched at configure time, linked privately into `aichat-core` |
| cmark-gfm | 0.29.0.gfm.13 (git tag) | BSD-2-Clause, with some MIT parts | https://github.com/github/cmark-gfm | Fetched at configure time, static, linked privately into `aichat-core` |
| highlight.js | 11.11.1 | BSD-3-Clause | https://github.com/highlightjs/highlight.js | Bundled `highlight.min.js` |
| MathJax | 4.0.6 | Apache-2.0 **(unverified)** | https://github.com/mathjax/MathJax-src | Bundled `tex-svg.js` |
| Mermaid | 11.16.1 | MIT **(unverified for the main package; the bundle header lists the parts below)** | https://github.com/mermaid-js/mermaid | Bundled `mermaid.min.js` |
| DOMPurify | 3.4.0 | Apache-2.0 or MPL-2.0 (your choice) | https://github.com/cure53/DOMPurify | Inside `mermaid.min.js` |
| Other code inside `mermaid.min.js` | see the `@license` comments in the file | MIT (Copyright OpenJS Foundation and other contributors; Jeremy Ashkenas, DocumentCloud and Investigative Reporters & Editors; Ralf S. Engelschall; Gaetan Renaudeau; Koen Bok) | the file itself | Inside `mermaid.min.js` |
| GitHub and GitHub Dark highlight.js themes | from highlight.js 11.11.1 | BSD-3-Clause | https://github.com/highlightjs/highlight.js/tree/main/src/styles | Bundled `hljs-github.min.css`, `hljs-github-dark.min.css` |
| Twemoji (emoji images) | 14.0.2 | Graphics CC-BY-4.0, code MIT | https://github.com/twitter/twemoji | **Not bundled.** Image URLs point to `cdn.jsdelivr.net`; fallback to GitHub's emoji images (`github.githubassets.com`) |
| Qt Test | same as Qt | LGPL-3.0 / GPL | https://doc.qt.io/qt-6/qttest-index.html | Tests only; not shipped |

Qt modules used: Core, Network (`aichat-core`); Gui, Widgets, WebChannel, WebEngineWidgets, WebEngineCore
(through WebEngineWidgets) (`aichat-ui`, `aichat-app`); Test (tests only).

## Qt and Qt WebEngine (LGPL-3.0)

Qt is dynamically linked. Under the LGPL you may replace the Qt libraries with a modified version.
The full texts are at https://www.gnu.org/licenses/lgpl-3.0.html and
https://www.qt.io/qt-licensing. Qt WebEngine includes Chromium and many third-party libraries; Qt's
list is at https://doc.qt.io/qt-6/qtwebengine-attribution.html (and
https://www.qt.io/third-party-attributions). If you distribute a binary built with Qt WebEngine,
you must also provide that attribution list.

## AIChatQt's own code and bundled assets

- `core/src/TrustStoreAes.cpp` (AES decryption) and the PKCS12 / JKS readers in `core/src/TrustStore*.cpp`
  are original code. The AES S-box is generated at run time from the FIPS-197 definition; no
  third-party source is copied, and the file header names none. Test vectors are from FIPS-197.
- `hljs-codegen.js`, `hljs-cpusim64.js`, `hljs-glowingcat.css`, `hljs-glowingcat-dark.css`,
  `lightbox.js`, `lightbox.css`, `ai_chat.css`, `ai_chat_dark.css`: Glowing Cat Software, same license as AIChatQt.
- The emoji shortcode table in `core/src/MarkdownExtrasEmoji.inc` is a hand-written subset ported from the Java
  `MarkdownExtras`. It contains Unicode code points only, with no third-party emoji data.
- `QtGlyphProvider` reads glyph outlines from fonts installed on your computer. No font files are bundled.

## License texts

### MIT License (yaml-cpp; Mermaid and the MIT parts inside it)

```
Copyright (c) 2008-2015 Jesse Beder (yaml-cpp)
Copyright (c) 2014-present Knut Sveidqvist and contributors (Mermaid) (unverified)

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
```

Copyright holders named in the `@license` comments inside `mermaid.min.js`: OpenJS Foundation and other
contributors; Jeremy Ashkenas, DocumentCloud and Investigative Reporters & Editors; Ralf S. Engelschall
(2013-2014); Gaetan Renaudeau; Koen Bok (Framer.js spring physics). All are MIT licensed per those comments.

### BSD 3-Clause License (highlight.js and its themes)

```
Copyright (c) 2006, Ivan Sagalaev.
All rights reserved.
(highlight.js header: (c) 2006-2024 Josh Goebel <hello@joshgoebel.com> and other contributors)

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice,
   this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.
3. Neither the name of the copyright holder nor the names of its contributors
   may be used to endorse or promote products derived from this software
   without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

### BSD 2-Clause License (cmark-gfm)

```
Copyright (c) 2014, John MacFarlane
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice,
   this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

cmark-gfm also contains files under other permissive terms (for example the MIT-licensed
`houdini` and `buffer` code, and the `utf8` and `scanners` files). Its full `COPYING` file is
at https://github.com/github/cmark-gfm/blob/0.29.0.gfm.13/COPYING **(unverified)**.

### Apache License 2.0 (MathJax; DOMPurify, as one of its two licenses)

MathJax 4.0.6 and DOMPurify 3.4.0 are licensed under the Apache License, Version 2.0. The full text is at
https://www.apache.org/licenses/LICENSE-2.0 and in the upstream repositories:

- https://github.com/mathjax/MathJax-src/blob/master/LICENSE
- https://github.com/cure53/DOMPurify/blob/3.4.0/LICENSE

If you redistribute these, include a copy of the Apache License. Neither upstream NOTICE file is present in this
repository, and `tex-svg.js` carries no license header, so the MathJax license and any NOTICE content are
**unverified**; check the upstream repository when you release. MathJax 4 also embeds its default math
font data (reported by upstream as under the SIL Open Font License 1.1, **unverified**).
