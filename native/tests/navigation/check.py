"""Compare quiet and diagnostic PickProbe captures from the same Qt/GL setup."""
import argparse
import json
import math
import struct
from fractions import Fraction
from pathlib import Path


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def sample(root, mode, distance, unit):
    name = f"{mode}-{distance}-{unit}"
    lines = (root / name / "output.log").read_text(encoding="utf-8").splitlines()
    rows = [json.loads(line.split(" ", 1)[1]) for line in lines if line.startswith("GSW_NAVIGATION_PICK ")]
    result, = [json.loads(line[6:]) for line in lines if line.startswith("PROBE ")]
    require(result["unit"] == unit and result["rangeMetres"] == float(distance), name)
    if mode != "on":
        require(not rows, "unexpected diagnostic in " + name)
        return result
    wall, miss, strip = rows
    require(miss == {"hit": False, "scope": "navigation_only", "projection": "perspective"}, name)
    for hit in (wall, strip):
        require(hit["hit"] and hit["scope"] == "navigation_only" and
                hit["projection"] == "perspective" and hit["pixelDistanceSquared"] == 0, name)
        verify_steps(hit)
    require(wall["depthReadback"] > strip["depthReadback"], "expected nearer strip")
    print(name, "plane Y (mm)", result["planeYMillimetres"], "axial / near", wall["axialDistanceOverNear"],
          "conditional relative steps", wall["floatNeighborRelativeAxialStep"])
    return result


def verify_steps(row):
    # Independently invert the normalized perspective mapping with the near
    # plane set to one. Use exact differences, including unequal float gaps.
    d = row["depthReadback"]
    bits, = struct.unpack(">I", struct.pack(">f", d))
    require(0 < d < 1 and struct.unpack(">f", struct.pack(">I", bits))[0] == d, "binary32 readback")
    ratio = Fraction(row["axialDistanceOverNear"])
    near_over_far = (1 / ratio - 1 + Fraction(d)) / Fraction(d)
    require(0 < near_over_far < 1, "finite forward projection")
    for side, delta in (("toward", -1), ("away", 1)):
        neighbor, = struct.unpack(">f", struct.pack(">I", bits + delta))
        z = 1 / (1 - Fraction(neighbor) + Fraction(neighbor) * near_over_far)
        observed = row["floatNeighborRelativeAxialStep"][side]
        require(math.isclose(float(abs(z / ratio - 1)), observed, rel_tol=1e-12), side)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("captures", type=Path)
    parser.add_argument("--original", action="store_true", help="also compare an RC27 probe with the same entry point")
    args = parser.parse_args()
    for distance in ("100", "0.125"):
        for unit in ("m", "cm"):
            result = sample(args.captures, "on", distance, unit)
            for mode in (("quiet", "original") if args.original else ("quiet",)):
                require(result == sample(args.captures, mode, distance, unit),
                        f"target, view or frame changed for {distance} {unit} {mode}")
    print("PASS same-scene comparison. These synthetic navigation checks do not measure survey accuracy.")


if __name__ == "__main__":
    main()
