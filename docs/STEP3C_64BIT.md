# Step 3c: 64-bit

Status (2026-12-08): planned, starting.

## The problem

Our code addresses the original's structures by offset (`I(type, off)` on the game state,
`P(type, p, off)` on a record, `G(type, addr)` on the original's globals), and many of their
fields are pointers, 4 bytes wide. The original's own data sections (`ISO_orig.dll`,
`Rtlib32_orig.dll`, read from the player's discs) are used in place as the globals, and
they are full of such 4-byte pointers too, to strings, tables and (rewritten) our functions.

On a 64-bit build a pointer is 8 bytes. The compiler doesn't notice the problem: an access
like `I(uint8_t *, 0x1934)` compiles, but reads 8 bytes where the field holds 4. A 64-bit
syntax pass (2026-12-08) found only 17 pointer/integer size casts; the real inventory is
the about 3,200 accesses with a pointer type (`I(T *, ...)`, `P(T *, ...)`, `G(T *, ...)`),
plus the named structures with pointer members, which the code's layout asserts already
stop (`ResFile`, `Movie`, `WavePacker`, `WaveUnpacker`, `DisplayDD`, `PlatMutex`).

## The approach: everything below 4 GB

The roadmap first said "name the structures and widen the pointers". That means new offsets
in about 18,000 field accesses, and it gives up the byte-for-byte layout that lets every
test compare our code with the original. Instead:

* **Keep every layout.** Pointer fields stay 4 bytes.
* **Keep everything a structure can point to below 4 GB:** the heap (all game and engine
  memory comes from `plat_heap_alloc` and `plat_mem_alloc_at`), the mapped original images,
  and our code and static data (a non-PIE executable, linked at its usual low address).
* **Read and write pointer fields as 32 bits:** the pointer-typed accesses become accessors
  that widen on reading and check on writing. On the 32-bit build they compile to the same
  code as today, so the 32-bit build stays the reference and every existing check stays valid.

Naming the structures stays worth doing, gradually and later (Phase 2), but it is no longer
a prerequisite.

## Steps

1. **A 64-bit build configuration** (`cmake/linux64.cmake`): `-m64`, keeping x87 floating
   point (`-mfpmath=387`) so results match the 32-bit builds and the original in lockstep,
   `-mms-bitfields`, non-PIE.
2. **Low memory:** `plat_heap_alloc` and `plat_mem_alloc_at` allocate below 4 GB (`mmap`
   with an address hint, checked); the image loader maps the originals there. Pointers to
   memory the C library or SDL owns must not be stored in game structures: such fields
   (windows, mutexes, sockets, files) get small handle tables.
3. **Pointer fields:** the pointer-typed `I`/`P`/`G` accesses become 32-bit accessors, by a
   script, with the compiler finding the writes (an accessor read is not an lvalue).
4. **Named structures with pointer members:** their pointer members become 32-bit fields
   through the same accessors; the layout asserts stay.
5. **ABI leftovers:** the 32-bit assembly (`dlist_call1`/`3`: plain C calls on 64-bit;
   `unit_walk`'s copies of the original's unset stack locals: find what they feed and make
   both builds agree; `rtlib/main.c`), `__stdcall`/`__cdecl` (ignored on x86-64), `long`
   (651 uses; 8 bytes on 64-bit Linux), the 17 size casts.
6. **Verify:** the whole test round on the 64-bit build: state checks against the original,
   two-player matches 64-bit against the original and against the 32-bit build, saves
   exchanged both ways.
7. **Windows 64-bit** afterwards (image base below 4 GB, no high-entropy ASLR), then a release.
