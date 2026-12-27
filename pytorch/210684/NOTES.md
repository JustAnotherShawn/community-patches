# What the M4 Pro words tell us and how we checked the test

[qwopqwop200’s M4 Pro comparison](https://github.com/pytorch/pytorch/issues/210684#issuecomment-8116591077) shows 384 matching FP16 words per control at causal width 80 before the change, zero after. We checked both input hashes against independently constructed BF16 bytes. The three column codes can be checked by hand.

| Column | V | Expected BF16 | FP16 | FP16 word read as BF16 |
| --- | ---: | --- | --- | ---: |
| 48 | 0.25 | 0x3e80 | 0x3400 | 1.1920928955078125e−7 |
| 49 | 0.28125 | 0x3e90 | 0x3480 | 2.384185791015625e−7 |
| 50 | 0.3125 | 0x3ea0 | 0x3500 | 4.76837158203125e−7 |
| All three in ones80 | 1 | 0x3f80 | 0x3c00 | 0.0078125 |

Because all 128 head-row positions were affected for each column, this includes the first causal position in both heads. Here the effective divisor should be one. This is strong evidence against ordinary denominator rounding. It does not tell us which instruction produced or stored the word.

## What earlier M5 captures tell us

On the M5 with macOS 27.0, the original width 80 and 96 controls used the same generated Metal source as their corresponding random cases, respectively. With Q/K fixed at width 96, the previous plain and causal sweeps each have identical shader text for V widths 64, 80 and 96 after replacing just the D_V constant. These are generated source comparisons, independent of final machine code.

| Q/K | V | Causal source SHA-256 prefix | Plain source SHA-256 prefix |
| ---: | ---: | --- | --- |
| 96 | 80 | 5e266e12a71c770c | cc0b3a23c581bd43 |
| 96 | 88 | 93f29cd0f23ed88a (predicted) | b168dcab040ea390 (predicted) |
| 96 | 96 | 0573e0db0dc110f1 | 47aac6acca69c20d |

The width-88 predictions above are from source substitution only. If source differs, compare emitted constants and the mask specialisation before drawing conclusions about hardware.

## Word classifier checks

The built-in self-test covers all 34 requested shapes with constructed clean words, a three-column FP16 substitution, partial substitutions, incorrect offsets and misplaced tags. We also checked all 128 tagged values at each prefix length from 1 through 64 using FP32 arithmetic and BF16 rounding on CPU. Both final division and multiplication by a rounded reciprocal preserve all expected tags. These checks are independent of any new Metal measurements.
