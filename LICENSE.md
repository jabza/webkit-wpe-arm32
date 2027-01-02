# Licences

This repository holds WPE WebKit's source with changes, so there isn't one licence for all of it.

| What | Licence |
|---|---|
| WebKit's files, with our changes in them | What each file says at its top: BSD for most, LGPL 2 or 2.1 or later for the rest, a few others such as MIT and MPL |
| New files inside the engine (`Source`, `JSTests`, `Tools`) | BSD 2-Clause, as WebKit asks for new code, unless the file says otherwise |
| The 32-bit ARM part of `Source/WebCore/cssjit` | MIT, from [webos-browser-lab](https://github.com/ViieeS/webos-browser-lab), Copyright (c) 2026 ViieeS. Its text is below |
| Everything in `arm32`, unless the file says otherwise | MIT, see [arm32/LICENSE](arm32/LICENSE) |
| `Source/ThirdParty` | Each folder has its own |

The texts are in [Source/WebCore/LICENSE-APPLE](Source/WebCore/LICENSE-APPLE) (BSD), [Source/WebCore/LICENSE-LGPL-2](Source/WebCore/LICENSE-LGPL-2) and [Source/WebCore/LICENSE-LGPL-2.1](Source/WebCore/LICENSE-LGPL-2.1).

**If you ship the engine** in a product, the LGPL asks you to offer the source of the engine as you built it, with your changes to its files. Your own program that uses the library can have any licence.

Changes taken from others keep their authors' names, and the commit says where they came from.

## The licence of webos-browser-lab

    MIT License

    Copyright (c) 2026 ViieeS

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
