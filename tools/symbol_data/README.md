# Supplied symbol/database inspection

Read-only offline inventory. All names, types, original blobs, original input
bytes and detailed results must remain in ignored `private/symbol-research/`.
The tools do not alter IDA databases, references or C++ gameplay source.

## Dependencies

Windows Python 3.11+, python-idb0.8.0 and its dependencies, plus pyidbutil's
idblib.py/idb910.py with v910 support. These remain local in the private reader
directory. Original package licenses/notices are retained; no dependency source
is embedded in these tool scripts. Reader provenance and hashes are recorded in
private/symbol-research/reader-provenance.json. Sources:

- https://github.com/williballenthin/python-idb
- https://github.com/nlitsme/pyidbutil

The supplied container is uncompressed v910. Its input metadata calls itself
IDA9.3 with version number920; these stored values are reported without guessing
what toolchain produced the annotations. Direct python-idb container loading
does not support this container layout and its name reader cannot resolve the
long-name blob references here; pyidbutil supplies that layer. python-idb's
packed function/type readers are used on extracted sections.

## Reproduction

Run from the C++ repository root, with the existing local readers:

```powershell
python -B tools/symbol_data/inventory.py --input-dir 'G:\Skate 3 recomp\s3 partial debug symbols' --reader-dir private/symbol-research --python-idb-dir private/symbol-research/python --mapped-image private/symbol-research/symbols-tu3-mapped.bin
python -B tools/symbol_data/type_inventory.py --input-dir 'G:\Skate 3 recomp\s3 partial debug symbols' --reader-dir private/symbol-research --python-idb-dir private/symbol-research/python --vlt-reader 'G:\Skate 3 recomp\skate 3 recomp\tools\asset_pipeline\vlt.py'
```

The existing read-only-reference xex_unpack executable was used to create the
mapped image locally. inventory.py caches names against the original IDB SHA256;
remove that specific cache file to repeat every lookup. It exports names,
demangled spellings using Windows DbgHelp, function ranges, selected raw
prototypes/comments, incoming references, byte comparisons and HUD callback name
candidates. type_inventory.py exports TIL records, selected field names/enums,
exact VLT field-name hash matches and enum checks against independent TIL symbol
values. It relies on the prior owned mission/HUD exports for comparisons.

## Limits

Annotations are not automatically verified debug truth. Raw type spelling/hash
matches do not compute object offsets or sizeof. The current type library reader
does not implement complete UDT layout. The objective-status bitfield enum
exposes an incomplete reference enum decoder; those values come explicitly from
unique original TIL symbol records instead. Other selected enums are checked
against those records, with integer-width wrap handled explicitly.

Literal script/native-name matches remain candidates until registration,
receiver and marshaling are traced. Container CRC/input hashes identify the
saved payload and original input; they do not authenticate symbol provenance.
See research/PARTIAL_DEBUG_SYMBOLS.md and the private README for findings.
