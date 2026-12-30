# Checking 720p masked image measurements

Compared `e09ccec0b4427b3e2ba4a5abbb76898f371495f9` (A) with
`e93409690a6399ca061fa9dca09943ef39badc31` (B) on synthetic RGB8 PNGs.
The earlier 7.5% slowdown with a full mask did not repeat. For four 1280×720
pairs the offscreen Qt 6.8.2 preview-to-save means were 1495 and 1418 ms
(two opposite orders). Eight matched single-view CPU timings averaged
282 and 281 ms. With the same UI and only the worker changed, the two
full-mask trials differed by −10.0% and +6.8%. These short Linux runs do
not establish a general speedup. No training, GPU or Windows measurements.

B skips filtering a 256×64 block of window origins only if it contains no
complete valid 11×11 window. The test includes the 10-pixel overlap.
One valid window per block still requires all 60 blocks. Every nonzero
mask pixel contributes to PSNR. A mask with no complete window is rejected.

## Minimal CPU reproduction

Save this as `check.py` and run `python -B check.py A B` with two clean
checkouts of the commits above. Use the same Python, NumPy and Pillow
for both (tested with 3.12, 2.3.5 and 13.0.0). The script checks full
report equality at common paths and counts actual filter calls. To check
timing, run the same cases in AB and BA order without the counting wrapper.

```python
import importlib.util, sys, tempfile
from pathlib import Path
from unittest.mock import patch
import numpy as np
from PIL import Image

with tempfile.TemporaryDirectory() as directory:
    d = Path(directory)
    y, x = np.ogrid[:720, :1280]
    rgb = np.stack([(x*(5+i) + y*(18-i) + 53*i + 10) % 238
                    for i in range(3)], axis=2).astype("uint8")
    Image.fromarray(rgb).save(d / "ref.png")
    Image.fromarray(rgb + 2).save(d / "render.png")
    full = (1 + (7*x + 11*y) % 255).astype("uint8")
    local = np.zeros_like(full)
    local[240:420, 426:746] = 255
    row = dict(id="view", reference="ref.png", render="render.png", mask="mask.png")
    for mask, windows, calls in [(full, 901700, [60, 60]), (local, 52700, [60, 8])]:
        Image.fromarray(mask).save(d / "mask.png")
        reports = []
        for root, expected in zip(sys.argv[1:], calls, strict=True):
            path = Path(root) / "native/worker/image_quality_measurement.py"
            spec = importlib.util.spec_from_file_location("worker", path)
            m = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(m)
            filtered = m._ssim_windows
            n = [0]
            def count(*args):
                n[0] += 1
                return filtered(*args)
            with patch.object(m, "_ssim_windows", count):
                r = m.measure_image_quality(dict(version=1, views=[row]), d)
                assert n[0] == expected
            assert r["evidence"]["aggregate"]["ssim_windows"] == windows
            reports.append(m._json_bytes(r))
        assert reports[0] == reports[1]
        print(windows, calls, "matched")
```
