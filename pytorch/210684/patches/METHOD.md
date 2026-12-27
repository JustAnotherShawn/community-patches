# What the prediction compared

[Return to the patch and results](README.md)

## Verify the reported data

Download qwopqwop200’s [original raw report](https://gist.githubusercontent.com/qwopqwop200/5c770ce92fb2b5cdda1f580356dfb2e6/raw/33abd3f89445c02f049535fe965917ad0e2702cb/metal-210684-20261227-195630.txt). From this directory in a checkout of community-patches, run the following with Python 3.12. No GPU, PyTorch installation or network access is needed after download.

```sh
python3 verify.py /path/to/metal-210684-20261227-195630.txt > observed.csv
diff -u comparison.csv observed.csv
python3 bench/analyse.py
```

[verify.py](verify.py) checks both report hashes, the probe revision, all 142 paired source hashes, both 688-test inventories, summaries, error columns, counts, repeats, padding and the five native shapes. It checks whether a finite BF16 number could yield each distinguishing FP16 word. It reads the [M5 report](../m5-metal.txt) and the unchanged [forecast](predictions.json). It writes the [comparison](comparison.csv) to standard output. The raw M4 Pro data stays at the reporter’s original link.

## How we predicted the columns

We first looked at the [five reported shapes](https://github.com/pytorch/pytorch/issues/210684#issuecomment-8117262831). The offline comparison used the original BF16 shaders with local PyTorch headers expanded, Xcode 27.3 Metal 32023.928, Metal 4.0, safe math, precise functions and a macOS 26.0 deployment target. We compiled the same function for g16s and g17g. The reporter's live compiler was 32023.922.

We looked at two recurring sequences in the executable text of our own compiled compute objects. Given those text bytes, this is the counting rule we used.

```python
def alternate_ordinals(text):
    sites = []
    for i in range(0, len(text) - 5, 2):
        if text[i] & 31 != 0x1C or text[i + 1] != 0x81:
            continue
        if text[i + 2] in (1, 5) and text[i + 4] == 0x40 and text[i + 5] & 31 == 0:
            sites.append(False)
        elif text[i + 2] in (32, 33) and text[i + 3] in (2, 3):
            sites.append(True)
    return [i for i, alternate in enumerate(sites) if alternate]
```

The five calibration cases had one site per output column. The alternate ordinals in the g16s build lined up with the M4 Pro failures. We used this rule on another 29 shapes. Eight wider shapes had fewer sites than columns, so the file labels those forecasts as lower confidence. All eight predicted clean. The g17g target had no alternate sites in this set.

Each forecast includes a SHA-256 digest of the expanded source and both compiled text sections. The unexpanded source hashes for Inductor and direct MPS live in [the probe](../metal_probe.py). The two forms of source have different hashes. The forecast was saved locally before seeing the wider report and first published with the comparison. This is a check against the saved data, not an independently timestamped preregistration.

We predicted the original ones and tags runs. Padding and header removal were secondary checks. The mixed-value and cancellation controls provide additional evidence about rounding. Repeating a shape under multiple controls does not increase the count of new shapes.

Changing an output address or the order of stores can change the correspondence between these ordinals and columns. We cannot identify a particular machine instruction from the pattern or use its absence to declare a fix. The stride change still needs an end-to-end run on hardware that fails the stock test.

Assisted by OpenAI Codex
