"""Fixed binary control follow-up. Run after the primary series. See the linked plan."""
from pathlib import Path
import runpy
import sys

if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required.")
    bench = runpy.run_path(str(Path(__file__).with_name(Path(__file__).name.replace("-control.py", ".py"))))
    a, b = [Path(x).resolve(strict=True) for x in sys.argv[1:]]
    for mode, first, second in [("AA", a, a), ("BA", b, a), ("AB", a, b)]:
        bench["pair_case"](first, second, "binary_little_endian", 196608, mode)
