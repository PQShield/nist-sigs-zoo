# bench-kem/

Cycle-count + wall-time benchmark for **KEMs** (key encapsulation mechanisms).
Measures median keygen / encaps / decaps cycles and microseconds per parameter set,
and verifies each scheme's encaps/decaps round-trip agrees on the shared secret.

Sibling of `bench/` (the signature benchmark); same isolation model and shim/codegen
machinery, different op contract. Keep them separate — do not merge.

## Build and run

```bash
git submodule update --init --recursive bench-kem/schemes/
make              # builds ./bench-kem and all scheme .so files
./bench-kem       # run all registered schemes
./bench-kem mlkem # run only schemes whose name matches "mlkem" (case-insensitive)
./bench-kem ecdh  # multiple filters are OR-ed
make clean        # remove build artifacts
```

`run_bench.sh` wraps `./bench-kem`, prepends a system-info header, and saves
output to `results/<timestamp>_<cpu>.txt`.

Dependencies: C compiler (cc), make, git submodules. OpenSSL 3.x for ECDH
(detected via `brew --prefix openssl`, `pkg-config`, or `/usr` fallback).
ML-KEM builds with AVX2 (`-march=native`).

Compiler flags: every scheme, NGCC included, builds with the global set in
`../bench-common/flags.mk` (policy and exceptions: "Compiler flags" in `../bench/CLAUDE.md`).

## Architecture

```
bench-kem/
├── scheme.h              # bench_scheme_info_t — name, pk/sk/ct/ss sizes, iters
├── loader.h / loader.c   # dlopen loader: resolves crypto_kem_keypair/enc/dec
├── harness.h             # KEM bench_run() + columns + round-trip check; shares cycle
│                         #   counter/stats/timing via ../bench-common/harness_common.h
├── main.c                # includes build/so_paths.h + filter logic + large-stack thread
│                         #   (one forked child per scheme, ../bench-common/isolate.h)
├── gen_shims.py          # shim generator: substitutes @COLNAME@ tokens from params.tsv
├── Makefile              # builds ./bench-kem; generates build/so_paths.h from ALL_SOS
├── run_bench.sh          # wrapper: collects sysinfo, tees output to results/
└── schemes/
    ├── classic/          # ECDH (X25519, P-256) via system OpenSSL; no submodule
    ├── mlkem/            # pq-code-package/mlkem-native (avx2); ref/ is a git submodule
    ├── hqc/              # gitlab.com/pqc-hqc/hqc (x86_64/avx256); ref/ is a git submodule
    ├── frodo/            # Microsoft/PQCrypto-LWEKE (FAST AVX2); ref/ is a git submodule
    ├── mceliece/         # lib.mceliece.org (libmceliece, tarball); build_libs.sh fetches+builds
    ├── bat/              # pornin/BAT (NTRU-based, AVX2); ref/ is a git submodule
    ├── ntru/             # jschanck/ntru (AVX2 + per-set asm codegen); ref/ is a git submodule
    ├── ntruprime/        # libntruprime.cr.yp.to (tarball); build_libs.sh fetches+builds (Streamlined only)
    ├── saber/            # KULeuven-COSIC/SABER (AVX2, per-set source copy); ref/ is a git submodule
    ├── ntruplus/         # ntruplus/ntruplus (AVX2, KpqC final algorithm); ref/ is a git submodule
    ├── smaugt/           # CryptoLabInc/SMAUG-T v1.2.0 (portable C, KpqC final code; sources in ref/SMAUG-T.zip); ref/ is a git submodule
    └── mike/             # tensor-mike/mike_c (isogeny NIKE, broadwell asm, wrapped as a KEM); ref/ is a git submodule
```

`SO_PATHS[]` in `main.c` is **auto-generated** from `ALL_SOS` in `Makefile` into
`build/so_paths.h`. Never edit `main.c` to add schemes; only add to `Makefile`.

## Isolation model

Each parameter set compiles to a self-contained `.so`, loaded with `dlopen(RTLD_LOCAL)`.
Symbols in one `.so` are invisible to others — non-namespaced implementations
(e.g. bare `crypto_kem_keypair` from several upstreams at once) coexist without
conflict. This is the entire mechanism that lets badly-behaved, non-namespaced KEM
code be benchmarked side by side; the shim just re-exports the standard names.

## Contract every `.so` must satisfy

```c
/* Metadata — name, sizes, per-scheme iteration override. */
const bench_scheme_info_t *bench_info(void);

/* Standard NIST KEM API; all return 0 on success. */
int crypto_kem_keypair(uint8_t *pk, uint8_t *sk);
int crypto_kem_enc(uint8_t *ct, uint8_t *ss, const uint8_t *pk);
int crypto_kem_dec(uint8_t *ss, const uint8_t *ct, const uint8_t *sk);
```

## Harness (`harness.h`)

- **Cycle counter**: prefers the core's **real** `CPU_CYCLES` PMC via `rdpmc` (no
  root) — a `perf_event_open(CPU_CYCLES)` is opened per worker thread, its mmap page
  read with the seqlock + kernel-assigned counter index (avoids the hybrid P/E-core
  rdpmc index bug). Counts user-space cycles (kernel excluded — forced by
  `perf_event_paranoid >= 2`). Falls back to `rdtsc`+`lfence` (x86, a constant-rate
  *off-core* clock, **not** real cycles) / `cntvct_el0` (aarch64) when perf/rdpmc is
  unavailable or `BENCH_CYCLES=tsc`. The worker thread is pinned to one core
  (`BENCH_CPU`, default 0) — required for the per-core PMC, also steadier timing. The
  active counter is printed as `# cyclecounter: …` and recorded in the env `notes`.
- **Wall clock**: `clock_gettime(CLOCK_MONOTONIC)` bracketing each operation.
- **Stats**: median over `BENCH_ITER` (default 1000) iterations.
  Override at build time `make BENCH_ITER=200` or at run time `BENCH_ITER=200 ./bench-kem`.
- **Per-scheme override**: set `iters` in `bench_scheme_info_t` to a non-zero value.
- **Warm-up check**: a full keygen → encaps → decaps round trip before the timed loop;
  every call must return 0 and both sides must agree on the shared secret. Otherwise the
  scheme gets a DNF row (reason `keygen-failed`, `encaps-failed`, `decaps-failed` or
  `shared-secret-mismatch`) instead of timings.
- **Correctness in the timed loop**: every iteration compares the encaps shared secret
  against the decaps shared secret (outside the timed region). Mismatches are tallied and
  the `ok` column shows `FAIL`, but the scheme **still reports its timing numbers** — an
  occasional decryption failure (e.g. HQC's non-zero DFR) is informative, not fatal.
- **Crash isolation**: as in `bench/` (see "Crash isolation and DNF rows" in
  `../bench/CLAUDE.md`, shared code in `../bench-common/isolate.h`), each scheme runs in
  its own forked child with a `BENCH_TIMEOUT` (default 3600 s, 0 = none), and the warm-up
  encaps and decaps each run under `BENCH_OP_LIMIT` (default 600 s, 0 = none; reason
  `operation-over-600s`; key generation is not limited). A crash, hang or
  failed warm-up gives a DNF row and the run continues; the reason sits in the `ok`
  column, so the column count is unchanged:

  ```
  NGCC-E1                         20             DNF         DNF             DNF         DNF             DNF         DNF  SIGABRT
  ```

  Exit status 0, or 2 if every scheme that ran was DNF. The importer handles DNF rows
  like `bench/`'s: NGCC sets lose their timings and get a `Benchmark did not finish
  (<reason>).` note, other schemes keep their timings with a warning.

## Shim pattern

The shim adapts upstream API conventions to the KEM contract. Notes:

- **Argument order**: the NIST KEM API is `enc(ct, ss, pk)` / `dec(ss, ct, sk)`.
  mlkem-native matches it directly (no ctx args).
- **ML-KEM build** (pq-code-package/mlkem-native): monolithic — compile `mlkem_native.c`
  + `mlkem_native_asm.S` once per level with `-DMLK_CONFIG_PARAMETER_SET={512,768,1024}`.
  The native AVX2 backends are off by default; enable with
  `-DMLK_CONFIG_USE_NATIVE_BACKEND_ARITH -DMLK_CONFIG_USE_NATIVE_BACKEND_FIPS202` and AVX2
  `-m` flags. Set `-DMLK_CONFIG_NAMESPACE_PREFIX=mlkem` so symbols are `mlkem_keypair/enc/dec`
  (no level suffix — level is fixed per `.so`); the shim wraps those as `crypto_kem_*`.
- **`randombytes`**: mlkem-native declares `randombytes()` but ships only a test RNG, so the
  scheme dir provides `randombytes.c` (getrandom-backed) compiled into each `.so`.
- **ECDH as a KEM** (OpenSSL): recipient static keypair stored module-level (`g_key`);
  encaps generates an ephemeral keypair, `ct` = ephemeral public key, `ss` = ECDH
  shared secret; decaps imports the peer public key from `ct` and derives. NIST-curve
  public keys are imported via `EVP_PKEY_fromdata` (no throwaway keygen — keeps decaps
  timing clean). See `schemes/classic/classic_common.h`.
- **FrodoKEM** (Microsoft/PQCrypto-LWEKE) renames its API per parameter set via macros
  in `frodo<level>.c` (`crypto_kem_keypair_Frodo640` …), so the shim re-exports the bare
  names (`@SUFFIX@` token = `Frodo640`/`976`/`1344`). Each `frodo<level>.c` `#include`s
  `kem.c`/`noise.c`/`frodo_macrify.c` — compile **only** the `frodo<level>.c` files
  (plus `util.c` and the generic `common/` sources), never the `#include`d `.c`s, or you
  get duplicate symbols. The standard (ISO, salted) variant is built, `_FAST_` AVX2, no
  OpenSSL (upstream's own `aes_ni.c`). Matrix-A generation is benchmarked **both ways**
  (`_AES128_FOR_A_` / `_SHAKE128_FOR_A_`) → six `.so`s; sizes are identical per level, only
  timings differ. `config.h` demands an A-gen define even in files that never use one
  (`util.c`), so the shared generic objects carry a placeholder `-D_SHAKE128_FOR_A_`.
  Upstream's `random.c` (`/dev/urandom`) self-seeds — no constructor needed.
- **Classic McEliece** (lib.mceliece.org / libmceliece) is **not** a git submodule —
  it's a signed tarball with its own `./configure && make` and a librandombytes dep.
  `schemes/mceliece/build_libs.sh` fetches both tarballs (pinned version + SHA-256),
  configures with `--no-valgrind` (the default build hard-includes `<valgrind/memcheck.h>`
  for its constant-time tests), builds **only** the `package/lib/libmceliece.a` target —
  not the default target, which also builds CLI binaries that pull in libcpucycles, a dep
  the library itself never uses — and harvests `libmceliece.a` + `librandombytes-kernel.a`
  into `build/local/`. Each shim statically links those archives
  → a self-contained per-set `.so` with no runtime library deps, matching the isolation
  model of the other schemes. libmceliece exports IFUNC-dispatched, namespaced
  `mceliece_kem_<set>_{keypair,enc,dec}` (`@SET@` = `348864`/`460896`/`6688128`/`6960119`/
  `8192128`); enc/dec already match the NIST arg order, keypair returns void → shim returns 0.
  Provenance is recorded via `schemes/mceliece/.source` (the `.source` mechanism, not a
  submodule). Keygen is variable-time and slow (tens to ~135 ms), so `iters` is low (30).
- **BAT** (pornin/BAT) has a Pornin-style struct API, not the bare NIST one: keygen
  yields a `private_key` struct, encaps/decaps operate on `public_key`/`ciphertext`
  structs, every op takes a caller-provided scratch buffer, and the transmitted byte
  forms come from separate `encode`/`decode` calls. The shim adapts this to
  `crypto_kem_*` over the **encoded** byte arrays — so the pk/ct sizes match what is
  sent and the timings include (de)serialisation. Tokens `@Q@`/`@N@` build the
  `bat_<q>_<n>_*` names; one static scratch buffer sized to `BAT_<q>_<n>_TMP_KEYGEN`
  serves all ops. The generic `keygen.c`/`codec.c` dispatch into every q-variant, so
  each `.so` links all three `kem<q>.o` (only `api_<q>_<n>.o` is per-set). The
  BAT-128-256 toy set is omitted; keygen is NTRU-style and slow, so `iters` is low.
- **NTRU** (jschanck/ntru) renames the NIST API via `CRYPTO_NAMESPACE` to
  `ntru_{keypair,enc,dec}` (set with `-DCRYPTO_NAMESPACE(s)=ntru_##s`); the shim
  re-exports the bare names. The **AVX2 build needs a codegen step**: the `.s`
  assembly and `poly_s3_inv.c` are generated per set by the upstream `make asm`
  (python in `asmgen/` + `bitpermutations`, with a matching `NTRU_NAMESPACE=ntru_`).
  The scheme Makefile runs that codegen then globs each set's `*.c` (minus
  `cpucycles.c`) plus the generated `*.s` into one `.so` — the per-set C source list
  differs (HRSS has no `crypto_sort_int32.c`/`poly_lift.c`). Codegen writes into the
  submodule tree, so `ntru/ref` carries `ignore = "dirty"`; `make clean` runs the
  upstream `clean`. `randombytes.c` is `/dev/urandom`-backed. pk == ct for all sets.
- **NTRU Prime** (libntruprime.cr.yp.to) is the libmceliece sibling — a Bernstein
  tarball library packaging the SUPERCOP-optimised **Streamlined** NTRU Prime
  (`sntrup*`); NTRU LPRime is not in it and is omitted. `build_libs.sh` mirrors the
  McEliece one: fetch libntruprime + librandombytes (pinned + SHA-256), configure
  `--no-valgrind`, build only `package/lib/libntruprime.a`, harvest, static-link into
  each shim. AVX2 is selected at runtime by the library's IFUNC dispatch. The shim
  wraps the IFUNC-dispatched `ntruprime_kem_<set>_{keypair,enc,dec}` (all return void
  → return 0; enc/dec already match the NIST arg order).
- **HQC** (gitlab.com/pqc-hqc/hqc, v5.1.0) exports `hqc_kem_keygen/encaps/decaps`
  (`encaps(K, c, ek)`, `decaps(K, dk, c)`) and expects the integrator to supply
  `randombytes()`. The shim maps `crypto_kem_*` onto them (note the argument order) and backs
  `randombytes()` with `getrandom()`. Since v5.1 the decapsulation key is the 32-byte seed.
  Variant (HQC-1/3/5) is selected by include path; the x86_64/avx256 implementation
  is built (needs `-mavx2 -mpclmul`), with `gf2x.c`/`reed_solomon.c` per-variant. Upstream's
  KATs: `cmake -S ref -B <dir> -G Ninja && cmake --build <dir> && ctest --test-dir <dir> -R kat`
  (configure with the system `gcc` if a Nix compiler cannot find the OpenSSL headers).
- **SABER** (KULeuven-COSIC/SABER) also exports the bare NIST API from its own
  objects (no wrapping needed) — but the parameter set can't be chosen via
  `-D` on the command line: `AVX_Implementation_KEM/api.h` hardcodes
  `#define SABER_TYPE Saber` with no `#ifndef` guard, so a command-line macro of
  the same name loses (the header's own `#define` is processed later and wins).
  The scheme `Makefile` instead copies the whole reference tree into
  `build/<set>/` per parameter set and `sed`s that *copy's* `api.h`; quoted
  `#include "api.h"` resolves relative to the including file's own directory
  first, so the patched copy shadows the submodule original without ever
  touching the checked-out submodule. `SABER_indcpa.c` `#include`s
  `polymul/toom-cook_4way.c` (which itself `#include`s `scm_avx.c`/`matrix.c`),
  so those never get compiled as separate translation units — only the
  top-level `.c` files are built. `rng.c` needs OpenSSL (`AES256_ECB` via EVP);
  a `__attribute__((constructor))` seeds its global AES256-CTR-DRBG via
  `randombytes_init`, without which every draw comes from a zero key/IV. `kem.c`
  and `SABER_indcpa.c` also call `cpucycles()` for their own unused internal
  profiling counters — upstream normally supplies the definition by having a
  test-harness `.c` `#include` `cpucycles.c` directly, so the scheme `Makefile`
  compiles it as an ordinary source file instead. A NIST round-3 finalist, not
  selected for standardisation.
- **NTRU+** (ntruplus/ntruplus, main; same KATs as the KpqC-Final branch) exports the bare NIST API from its
  own objects — same no-wrap shape as SABER — pk == ct for all sets. The AVX2
  implementation's hand-written `.S` files address per-set lookup tables (`_16xv`,
  `zetas`, …) `%rip`-relative; those relocations only resolve when linking a shared
  object if the referenced symbols are DSO-local, so `consts.c` (where the tables are
  defined) is compiled separately with `-fvisibility=hidden` — otherwise `ld` refuses
  with "recompile with -fPIC" even though `-fPIC` is already set. `kem.c` (which
  defines `crypto_kem_*`) keeps default visibility so the loader can still `dlsym` it.
  `randombytes.c` is bundled and getrandom-backed/self-seeding, so no RNG constructor
  is needed.
- **SMAUG-T** (CryptoLabInc/SMAUG-T v1.2.0, the KpqC final code; the older
  `hmchoe0528/SMAUG-T_public` repo is deprecated and holds the pre-final algorithm). The
  repository ships its sources only as `SMAUG-T.zip`, so the Makefile unpacks it into
  `build/src/` and compiles the portable C `reference_implementation` (the release has
  no AVX2 code). One `.so` per mode: `-DSMAUGT_CONFIG_MODE=SMAUGT_MODE{1,3,5,T}` (mode T is
  TiMER) and `-DSMAUGT_CONFIG_NAMESPACE_PREFIX_MODE=<file>_`, so the API is
  `<file>_keypair/enc/dec` (`ns` column in `params.tsv`), wrapped as `crypto_kem_*`.
  `randombytes.c` is bundled and getrandom-backed. Upstream's KATs: unpack the zip, build
  `reference_implementation` with CMake (the KAT generator needs OpenSSL) and run
  `test_kat.sh`.
- **MIKE** (tensor-mike/mike_c) is a *NIKE*, not a KEM, and is CMake-built: `schemes/mike/Makefile`
  runs one `cmake` build per prime choice (`fast` / `conservative`, shown on the site as
  fast / rigorous) with `MIKE_BUILD_TYPE=broadwell` (x86_64 asm GF arithmetic), then links the
  per-prime static libs (`--start-group`) plus the shim into each `.so`. Upstream symbols are
  namespaced `mike_<prime>_broadwell_mike_{keypair,exchange}` and return **1 on success**
  (the shim maps to the KEM 0/-1 convention). The shim does the standard NIKE-to-KEM wrap as
  for ECDH: encaps = ephemeral keygen (ct = ephemeral pk) + exchange, decaps = one exchange.
  Encaps therefore costs keygen + exchange, unlike the paper's "shared key" timing. Level 1/3/5
  = p308_633/p474_593/p628_317 (fast), p374_117/p566_77/p758_41 (rigorous). Operations are
  slow (ms), so use `BENCH_ITER` for quick runs. The submodule shows as dirty from CRLF
  line endings only (`ignore = "dirty"` is set).

## Adding a new scheme

Same template system as `bench/` (**hand-written shim files are banned**; `gen_shims.py`
generates one `<file>_shim.c` per row of `params.tsv`, not committed — `.gitignore` has `*_shim.c`).

1. Add upstream as a git submodule under `schemes/<name>/ref/` (classic/system-library
   schemes skip this).
2. Create `schemes/<name>/`: `params.tsv` (columns `file name pk sk ct ss iters` + any
   `@TOKEN@` columns), `shim_template.c`, `.gitignore` with `*_shim.c`, and a `Makefile`
   (`all:` first; build upstream to objects/`.a` with `-fPIC`; compile+link each shim to
   `build/<file>.so`).
3. `Makefile`: add `<NAME>_SOS`, the `schemes/<name>/.stamp` prereq line, `$(<NAME>_SOS):
   schemes/<name>/.stamp`, and add `<NAME>_SOS` to `ALL_SOS` / `<name>` to `SCHEME_DIRS`.

## Feeding results into the site

`update_scheme_data.py` (KEM analogue of `bench/update_scheme_data.py`) parses a
`results/*.txt` run and writes `keygen/encaps/decaps` cycles + µs into the matching
`data/kems/*.yaml` parameter sets (flat schema, mapped via `BENCH_TO_YAML`) with `bench_env`,
adds the run's environment to `data/kem_benchmark_env.yaml` and records each row's fingerprint
in `results/fingerprints.tsv` (see `../bench/CLAUDE.md`, "Provenance and staleness"). Run after a
benchmark:

```bash
./run_bench.sh                       # writes results/<ts>_<cpu>.txt
uv run update_scheme_data.py         # uses the most recent results file
```

The `/kems/` page renders the timings (table columns) and the environment panel.

## Notes

- For stable numbers: disable turbo boost, pin to one core, performance governor.
- The `rdpmc` PMC path reports **real core cycles**; the `rdtsc` fallback reports
  reference cycles (constant TSC rate on modern Intel/AMD), which diverge from real
  cycles under turbo/frequency scaling. `bench/` (signatures) still uses `rdtsc`, so
  its cycle column is not directly comparable to the KEM one (µs still are).

## NGCC candidates (ICCS API)

Same machinery as `bench/` (see `bench/CLAUDE.md`, "NGCC candidates"): `schemes/ngcc/`
with the ICCS KEM shim, `params.tsv`, `status.tsv`, and `./bench-kem --sizes NGCC >
results/ngcc_sizes.tsv`. The shim forwards the lengths reported by the last keygen/encaps,
which is sound because the harness always runs keygen -> encaps -> decaps in order.

## Running NGCC candidates

Build, KAT, `--sizes` and smoke runs of NGCC candidate code must go through
`scripts/ngcc-run`, never directly on the host. See "Running NGCC candidates" in
`bench/CLAUDE.md`.
