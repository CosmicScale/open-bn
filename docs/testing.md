# Testing

`make test PS2=<address>` builds the tests in `tests/` and runs them on a PS2 with the Definitive
Patch. The tests run on the console because that is where `bn`'s code runs: the same compiler, the
same libraries, the same LinuxThreads.

```sh
make venv                     # once: telnetlib3 for the runner, in .venv
make test PS2=192.168.1.82    # build, then build/test/ on the console
```

The console must be on, with `bn` idle on a menu, and telnet open (user and password from
`PS2_USER` and `PS2_PASSWORD`, by default those of the Definitive Patch). The console downloads the
programs from the PC on a random TCP port: a firewall on the PC must let it through.

## What happens

1. `make build`, as usual: the tests link the objects of `bn`.
2. `tools/test.py` (container) compiles each test, the helpers of `tests/support/` and
   [Unity](https://github.com/ThrowTheSwitch/Unity) (v2.7.0, downloaded by `tools/fetch.py` into
   `build/dl/unity/`), and links each test with every unit of `bn` into a program in `build/test/`.
   `ld --wrap main` points crt1 at the test's `__wrap_main`: `bn`'s own `main` stays in the link but
   never runs.
3. `tools/test_ps2.py` (host) serves `build/test/` over HTTP, logs in with telnet, downloads the
   programs into `/bntmp/test` with `wget` and runs them one by one, printing their output as it
   comes. A program passes when it exits 0 and Unity's summary ends with `OK`. `/bntmp/test` is
   removed at the end, whatever happened (`--keep` leaves it, with the databases of a program
   that failed). The runner sends short commands: the shell of the console drops long typed lines.

## The tests

- `import_test`: the Game Collection import (`src/app/bnapp.cpp`) on a disk in memory
  (`tests/support/fakepfs.cpp`).
- `gettext_test`: the pad-help labels of text input (`src/app/gettext.cpp`).
- `musictext_test`: the names `player.so` gives to ripped albums and tracks (`src/modules/player/musictext.cpp`).
- `amx_loader_test`: the modules of the pages (`src/script/thxmlloader.cpp`); it builds its plain module and
  writes it in `/opt0/bn/script/` (removed at the end).
- `dnas_ar_test`: the archive of a download package (`src/dnas/dnas_ar.c`).
- `input_test`: the confirm button on the pad and the remote (`src/input/mypad.cpp`, `src/input/irrm.cpp`).
- `sysconf_test`: the confirm button in `system.ini` (`src/app/syscnf.cpp`).
- `xml_entity_test`: the button entities of the pages (`src/xml/xml_entitydeclmanager.cpp`).
- `gmtrig_test`: the sine table of the gm layer (`src/gfx/gmtrig.cpp`).
- `tm_alloc_test`: the GS allocator of the textures (`src/gfx/tm_mgr.c`).
- `covers_test`: the cover archive and its converter (`src/image/coverarchive.cpp`,
  `src/image/coverconvert.cpp`, `src/image/tim2cover.c`).

## When a test goes wrong

The kernel of PSBBN runs without the out-of-memory killer: a program that takes all the memory
freezes the whole console, `bn` included, until it is switched off with a long press of the power
button (the file systems then need an `e2fsck`). So each program limits its address space to
`TEST_MEMORY_KB` and kills itself after `TEST_SECONDS` (`tests/support/testutil.h`, set by
`startTests()`). An import that does not end in a minute is cancelled and its test fails; if
it does not stop either, the program exits rather than run the next test with it still writing.
The runner interrupts a program that is still there a minute after `TEST_SECONDS`.

## Adding a test

A test of an existing program is a `static void test_...(void)` in its file plus a `RUN_TEST` line
in its `__wrap_main`. A new program is a file in `tests/` with its own `__wrap_main` (call
`startTests()` first) and a row in `TESTS` of `tools/test.py`, which lists its sources: add
`tests/support/fakepfs.cpp` to run it on the disk in memory. The functions a test calls are those
`bn` exports: a function that is `static` in its unit cannot be called from a test.
