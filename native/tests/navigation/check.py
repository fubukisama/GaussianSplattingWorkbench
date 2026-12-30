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


def diagnostics(lines):
    return [json.loads(line.split(" ", 1)[1]) for line in lines if line.startswith("GSW_NAVIGATION_PICK ")]


def compare_baseline(root, baseline, result, distance, unit):
    reference = sample(baseline, "on", distance, unit)
    for field in ("before", "eyeLocal", "unit", "rangeMetres"):
        require(reference[field] == result[field], "baseline differs in " + field)

    def picks(folder):
        path = folder / f"on-{distance}-{unit}" / "output.log"
        return diagnostics(path.read_text(encoding="utf-8").splitlines())

    require(picks(root) == picks(baseline), "sample ordering or depth changed")


def sample(root, mode, distance, unit):
    name = f"{mode}-{distance}-{unit}"
    lines = (root / name / "output.log").read_text(encoding="utf-8").splitlines()
    rows = diagnostics(lines)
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


def check_plane_pair(pair, distance):
    # Both planes are perpendicular to the fixed +Y camera. Allow a few
    # binary32 roundoffs in view, raster interpolation and local coordinates.
    # This bound applies to these synthetic fixtures only.
    span = float(distance)
    tolerance = 8 * 2**-23 * span
    wall = [result["planeYMillimetres"] / 1000 for result in pair]
    strip = [pair[0]["stripYLocal"], pair[1]["stripYLocal"] / 100]
    for label, depth, values in (("wall", 0.0, wall), ("strip", 0.15 * span, strip)):
        print(distance, label, "Y residual mm", [(v - depth) * 1000 for v in values])
        require(all(abs(v - depth) <= tolerance for v in values), label + " plane position")
        require(abs(values[0] - values[1]) <= tolerance, label + " unit agreement")
    for a, b in zip(pair[0]["targetLocal"], pair[1]["targetLocal"]):
        require(abs(a - b / 100) <= tolerance, "pivot XYZ unit agreement")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("captures", type=Path)
    parser.add_argument("--original", action="store_true", help="also compare an RC27 probe with the same entry point")
    parser.add_argument("--baseline", type=Path, help="RC28 captures to compare before recentering")
    args = parser.parse_args()
    for distance in ("100", "0.125"):
        pair = []
        for unit in ("m", "cm"):
            result = sample(args.captures, "on", distance, unit)
            pair.append(result)
            if args.baseline:
                compare_baseline(args.captures, args.baseline, result, distance, unit)
            for mode in (("quiet", "original") if args.original else ("quiet",)):
                require(result == sample(args.captures, mode, distance, unit),
                        f"target, view or frame changed for {distance} {unit} {mode}")
        check_plane_pair(pair, distance)
    print("PASS same-scene comparison. These synthetic navigation checks do not measure survey accuracy.")


if __name__ == "__main__":
    main()
