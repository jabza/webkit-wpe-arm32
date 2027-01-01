# Licences

This repository holds WPE WebKit's source with changes, so there isn't one licence for all of it.

| What | Licence |
|---|---|
| WebKit's files, with our changes in them | What each file says at its top: BSD for most, LGPL 2 or 2.1 or later for the rest, a few others such as MIT and MPL |
| New files inside the engine (`Source`, `JSTests`, `Tools`) | BSD 2-Clause, as WebKit asks for new code, unless the file says otherwise |
| Everything in `arm32` | MIT, see [arm32/LICENSE](arm32/LICENSE) |
| `Source/ThirdParty` | Each folder has its own |

The texts are in [Source/WebCore/LICENSE-APPLE](Source/WebCore/LICENSE-APPLE) (BSD), [Source/WebCore/LICENSE-LGPL-2](Source/WebCore/LICENSE-LGPL-2) and [Source/WebCore/LICENSE-LGPL-2.1](Source/WebCore/LICENSE-LGPL-2.1).

**If you ship the engine** in a product, the LGPL asks you to offer the source of the engine as you built it, with your changes to its files. Your own program that uses the library can have any licence.

Changes taken from others keep their authors' names, and the commit says where they came from.
