# Licensing and provenance

- OpenMW is GPLv3-or-later. Jediwind code is contributed under the same terms.
- OpenJK is GPLv2 (*version 2 only*, per its file headers). That is **incompatible** with GPLv3, so no OpenJK source, headers, tables or decompression routines are copied, translated or paraphrased into Jediwind.
- A read-only OpenJK checkout was kept outside the repository for orientation only. Format details in [formats.md](formats.md) were established and **verified empirically against the user's own retail files**: decode divisors chosen by error minimisation, composition chosen by rigid-segment consistency, offset bases found by structural validation. Each conclusion is backed by a test against retail data.
- The ZIP reader is written from the public PKWARE APPNOTE structure; inflate uses zlib, which OpenMW already links.
- Jedi Academy and Morrowind assets are proprietary. They are never committed, extracted or redistributed. Tests read them from the user's installation through environment variables and skip when those are absent. No installation path is hardcoded: paths come from settings, Steam detection (registry plus `libraryfolders.vdf`) or the environment.
- No DRM is bypassed. Only unencrypted retail data files are read, through the documented archive format.
- `jediwind-inspect` (`ls`, `dump`, `glm` and the other commands) prints to the console only and writes no files, so studying a retail file never produces a copy of it.
- The `.sab` reader follows the plain-text layout seen in the user's own files (documented in formats.md). Lightsaber items carry only a definition name: hilts, textures and sounds are read from the user's install when the item is shown or heard, and nothing from it is copied into saves or the repository.
- The meaning of the parry, bounce and knock-away sequence families (formats.md) was read off the decoded retail poses with `jediwind-inspect blade`, not taken from any source code.
