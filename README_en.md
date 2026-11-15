# Toyc

[中文](README.md)

Linux x64 / Windows x64 support is being developed. All five Windows tools support a native three-pass bootstrap; default user packages ship the converged Toyc-built tools, a minimal static runtime, shell and examples. See [build instructions and limits](docs/windows.md). The PE target retains Toyc's LP64/SysV internal ABI; it is not MSVC/COFF compatible. Full Tinylibc and Cscript Windows ports remain future work.

Toyc is a small, self-hosting C toolchain for Linux x86_64, descended from
[Tinylibc](https://github.com/WHU-SC7/Tinylibc) and ToyCCompiler. The toolchain
does not link libc; its runtime calls the Linux kernel directly. The repository
also contains Tinylibc, example programs, and a small GPT-2 implementation.

The `main` branch restores the pre-game library and application baseline
while retaining the latest complete compiler sources. The initial Toyc-built
Cscript interpreter supports MP3 playback and a sound-enabled Bash session.
File APIs and console input remain future work.
See the [maintenance index](docs/README.md) and [baseline record](docs/baseline.md).

## Toolchain

| Program | Purpose |
|---|---|
| `toyc` | C source → ELF64 object |
| `toyas` | x86_64 assembly → ELF64 object |
| `toyld` | objects/archives → static executable |
| `toyar` | create, list, and extract ar archives |
| `toypp` | standalone preprocessor (optional target) |

## Build

Requirements: Linux x86_64, GNU make, GCC, and GNU binutils (`as`, `ld`, and
`ar`). The default build uses GCC/binutils; only the `self-*` targets use the
generated Toyc compiler.

```sh
make                    # build/{toyc,toyas,toyld,toyar}
make build/toypp        # optional standalone preprocessor
make self-lib           # build Tinylibc with build/toyc
make self-app           # build every app with build/toyc
make clean              # remove build/ and tmp/
```

Use `make lib`, `make app`, or `make app-<name>` for GCC builds of the library,
all apps, or one app. `make self-app-<name>` is the self-hosted equivalent.

Cscript build and demo:

```sh
make app-cscript         # build/cscript and build/mp3_player
make self-app-cscript    # build/cscript_self
make test-cscript        # GCC/Toyc builds; requires Python 3, Bash and a PTY
build/cscript examples/cscript/sound-shell.cs
```

The demo includes `success.mp3` (Man!) and `failed.mp3` (What can I say?). Run `true` and
`false` to hear different sounds; `exit` returns to the original shell.
See [Cscript documentation](docs/cscript.md) for syntax and limitations.
`test-cscript` is a separate target and is not included in `test-all`.

Verified on Debian WSL x86_64 on 2026-11-10: all 29 Cscript tests passed for
each GCC/Toyc build; `make test-lib` passed 30/30 compile units and 12/12
functional suites. Both interpreters successfully invoked the real MP3 player
for two short sounds through WSL/PulseAudio; listening quality needs human verification.

`bootstrap/` contains versioned seed binaries. They are for periodic bootstrap
checks, are not used by the default `make`, and may lag behind the source:

```sh
make update-bootstrap       # intentionally replace the versioned seeds
./bootstrap-selfhost.sh     # seed → stage 2, then self-contained tests
./bootstrap-to-10.sh        # verify byte convergence from stages 2 through 10
```

## Test

```sh
make test               # regular compile/run tests
make test-selfhost      # self-contained tests without toyc_rt
make test-source        # compiler source tests
make test-lib           # library compilation and functional tests
make test-error         # diagnostic tests
make test-toyld         # link/run tests using toyld
make test-toyar         # archiver tests
make test-toyld-archive # archive-linking tests
make test-toyld-self    # two-stage byte identity for toyld
make test-llm           # 29 GPT-2 numerical/forward tests
make test-llm-qwen2     # Qwen2 operators, checkpoint, and token-forward tests
make test-all           # core aggregate; excludes test-toyld and test-llm
```

The Qwen2.5 runtime directly reads a single Hugging Face `model.safetensors`
file with BF16 or F32 weights. The old FP32 export remains available for
format compatibility and debugging:

```sh
make export-qwen2 \
  QWEN2_MODEL_DIR=/path/to/Qwen2.5-0.5B-Instruct \
  QWEN2_CHECKPOINT=llm/models/qwen2.5-0.5b-instruct/model-f32.bin
```

Only the standard Hugging Face model files are required; no Python package is
needed:

```sh
make download-qwen2
make llm-qwen2
./build/llm-qwen2 \
  --model llm/models/qwen2.5-0.5b-instruct \
  --prompt "Hello, please introduce yourself." --steps 32 --context 2048
```

The C runtime directly parses `config.json`, `tokenizer.json`, and a single-file
`model.safetensors`, then performs byte-level BPE prompt encoding, UTF-8 token
decoding, sampling, and KV-cache inference.
With the ModelScope Qwen2.5-0.5B-Instruct weights, the C runtime matched the
PyTorch reference argmax and complete top-10 set for the last-position logits;
the maximum absolute error was approximately `5.01e-5`. Greedy generation also
produced valid Chinese output while advancing the KV cache.

`make test-self-app` checks only existing `build/*_self` files. Run
`make self-app` first, or missing programs will be skipped.

### Verified on 2026-07-31

These are historical baseline results, not validation of this branch.
See the [baseline record](docs/baseline.md) for current validation.
The original run in a restricted container produced:

- `make test`: 58/58; `make test-source`: 8/8; `make test-error`: 16/16.
- `make test-toyar`: 5/5; `make test-toyld-archive`: 2/2;
  `make test-toyld-self`: byte-identical stages.
- `make test-llm`: 29/29.
- `make test-selfhost` and `make test-toyld`: both 40/42. Two tests call
  `renameat2` on root-level paths; the container returns `EROFS` while the
  assertions require `ENOENT`.
- `make test-lib`: 29/29 compile units and 11/12 functional suites. The
  `procfs` suite sees `starttime=0` for container PID 1; its other 19/20
  assertions pass.

That run stopped at `test-selfhost`. This branch includes the subsequent
environment assertion adjustments.

## Layout

```text
compiler/        compiler, assembler, linker, archiver, and runtime
compiler-tests/  compiler, linker, and Tinylibc tests
include/         Toyc/Tinylibc headers
lib/             Tinylibc sources
app/             examples and self-hosted applications
llm/             GPT-2/Qwen2 inference and shared numerical infrastructure
bootstrap/       versioned bootstrap seeds
```

See [toyc-c-features.md](toyc-c-features.md) for detailed language feature
notes and [bootstrap/README.md](bootstrap/README.md) for seed details.

### Music playback on WSL

Build with `make self-app-mp3_player`, then run
`./build/mp3_player_self Godknows.mp3`. When `WSL_DISTRO_NAME` or
`WSL_INTEROP` is present, the player pipes its decoded S16_LE PCM to
`/usr/bin/paplay`. This requires WSLg audio and `pulseaudio-utils`, with
`PULSE_SERVER` supplied by WSLg. An explicit PCM device argument selects ALSA.
