# Experimental sequence and copy study — do not merge as production implementation

Baseline: `7b511532255c6b2401e44547e31f8c1b994e42c3`. Production headers are unchanged. The script generates temporary header trees under build/sequence-study for each alternative. The same benchmark/probe/contract sources are compiled against each tree. Use the existing Google Benchmark dependency and compiler matrix; this study workflow is not intended as permanent CI.

- base: existing implementation
- offset: local offset increment, commit offset after copying
- copy / ranges: std::copy / std::ranges::copy
- memcpy: constexpr original loop, runtime memcpy
- bulk-encode / bulk-decode: independently enable runtime full-payload fast path for selected primitive wire scalars
- bulk-both: both, original writer
- combined: both with memcpy writer

The sequence candidate requires known wire types, no integer padding, little-endian for multi-byte elements and IEEE float/double. It excludes bool, other enums, composite types and volatile storage. Constant evaluation and incomplete physical/local payloads use the original loop. The documented no-overlap and stable-source contracts apply. Count prefix, preflight and inplace_vector resizing remain unchanged. No new API. ARM measurements are object totals and individual frames, not linked size or call-chain usage. No target execution.

Native: five repetitions, 0.03 s minimum per repetition (shorter than the standard benchmark task to bound study cost); baseline first/last, same runner/compiler/flags, runtime data and barriers. Candidate timings should be compared to both baseline passes, not across runners. ARM: existing -Os and Cortex-M CPU/FPU flags. Full generated headers, assembly, object/symbol/stack reports and raw timing JSON are artifacts. Probe case numbers: 0 dynamic copy, 1 four-byte copy, 2 uint32, 3 double, 4 array4, 5 array256, 6 static span256, 7 dynamic uint32 span, 8 char span, 9 string_view encode, 10 custom bulk array, 11 custom elementwise array, 12 double span.
