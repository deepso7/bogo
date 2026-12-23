# Packs and the `.bmod` file

`bogo pack` writes a directory:

```
pack.json               the manifest, written last
modules/00-main.bmod    one file per module, in load order
modules/01-sdk.bmod
```

It is built in `<out>.partial` and renamed into place, so a directory with a `pack.json` is complete. `pkg/pack/manifest.blood` defines the manifest: format number, target, which system the program is for, details only that system's package understands (for the Switch: title ID, main thread settings), and for each module its name, build ID and SHA-256 before and after. Nothing records a time, a path or a user name.

Version 2 of both formats no longer names the Switch: the `.bmod` lost its "NSO or NRO" byte, and `pack.json` has `system` and `details` instead of `program`. Packs from before are refused with a message to run `bogo pack` again, which takes seconds; reading both would keep the old names in shared code for good.

A pack contains modified game code. It stays on its owner's machines.

## `.bmod`, version 2

Everything a loader needs for one module, without the original file. Little-endian. `pkg/pack` has the only writer and the only reader. The reader accepts exactly one encoding of a module: every reserved field and all padding must be zero, and sections must be where the rules below put them.

### Header, 0xA0 bytes

| Offset | Size | Contents |
|---|---|---|
| `0x00` | 4 | `BMOD` |
| `0x04` | 4 | Version, 2. Any other is refused |
| `0x08` | 1 | Target: 0 Android, 1 Linux test |
| `0x09` | 3 | Zero |
| `0x0C` | 4 | Number of sections, at least 7 |
| `0x10` | 8 | Size of the file |
| `0x18` | 8 | Where generated code goes in memory |
| `0x20` | 16 | Text, as start and end offsets in memory |
| `0x30` | 16 | Read-only data |
| `0x40` | 16 | Writable data |
| `0x50` | 16 | BSS |
| `0x60` | 16 | ELF dynamic section; both zero when there is none |
| `0x70` | 32 | Build ID |
| `0x90` | 8 | Module name: offset and size in the string section |
| `0x98` | 8 | Zero |

### Section table

One 24-byte entry per section, right after the header:

| Offset | Size | Contents |
|---|---|---|
| 0 | 4 | Kind |
| 4 | 4 | Flags. Bit 0: a reader that doesn't know this kind must refuse the file |
| 8 | 8 | Offset in the file |
| 16 | 8 | Size in bytes |

Entries are in order of kind. Each section starts at the first aligned offset after the one before it, and the last one ends the file. All seven kinds below are always present, even when empty. Later kinds without bit 0 are skipped.

| Kind | Section | Alignment | Entry |
|---|---|---|---|
| 1 | Relocations | 16 | 24 bytes: address, addend (signed), symbol (4), kind (4): 0 relative, 1 abs64, 2 glob-dat, 3 jump-slot |
| 2 | Symbols | 16 | 32 bytes: value, size, name offset (4), name size (4), flags (4), zero (4). Flags: 1 defined, 2 weak, 4 function |
| 3 | Strings | 16 | UTF-8, without terminators |
| 4 | Imports | 16 | 16 bytes: stub address, symbol (4), zero (4) |
| 5 | Sites | 16 | 24 bytes: address, stub address, kind (4), zero (4). Kinds follow `image.SiteKind` |
| 6 | Image | 16 KB | Rewritten memory from 0 to the end of writable data |
| 7 | Code | 16 KB | Generated code |

Fields without a size are 8 bytes. Addresses are offsets from the module's base in memory.

- An import's place in its section is its number in the gate's `code`, so the order matters.
- A symbol that is local or hidden has no name. Relocations may use it, but nothing can import it.
- Sites are in address order.

### What a valid file guarantees

- Segments are in order, start on 4 KB pages, and text starts at 0. The BSS follows writable data.
- Generated code is at the first 16 KB boundary after the BSS.
- **Text shares no 16 KB page with writable data or BSS.** Text and code can be made executable while data stays writable. Read-only data may share a page with either.
- Relocations write 8 bytes inside read-only data, writable data or BSS, never into text or generated code.
- Imports name undefined symbols. Every stub address is inside the generated code.

### Loading

1. Reserve `Loadable.memory_size()` bytes at a 16 KB boundary.
2. Copy the image to offset 0 and the code to its offset. The rest stays zero.
3. Bind symbols and apply relocations. `relative` writes base + addend; the others write symbol + addend.
4. Make text and generated code read+execute, and clear the instruction cache for them.

`bogo verify <dir>` checks all of this, the manifest's hashes, and that the instruction at each site branches to its stub. It doesn't prove that the generated code is right; `bogo pack` does that with `rewrite.verify`, which needs the original module.
