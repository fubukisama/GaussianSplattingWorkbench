"""Recompute the RC26 +Y camera diagnostic from two saved synthetic picks.

Run with Python 3.8+ and no packages. Inputs are in the original local units.
No scene, camera or renderer is modified. See docs/validation/coordinate-writeback-2026-12-26.md.
"""
import json
import math
import struct


# P[2,2:4] = p, q. VP[2,3] = b. The inverse rows have two leading zeros.
# source is rear.ply vertex 1731 (zero-based) in the software replay.
# cross_y is the measured Qt result with only the OTHER depth substituted.
PICKS = {
    "m": {
        "eye": 99.99999237060547,
        "p": -1.0000379085540771,
        "q": -0.020000377669930458,
        "b": 99.9837875366211,
        "depth": 0.9999189376831055,
        "inverse_y": [-5001.07763671875, 5000.26708984375],
        "inverse_w": [-50.010780334472656, 50.01267623901367],
        "numerator": 0.00048828125,
        "w": 0.01000213623046875,
        "target": [-15.848091125488281, 0.048817697912454605, 5.371110916137695],
        "source": [-15.79178964679798, 0, 5.213081336574204],
        "center": [630.0500149130821, 280.6999969482422],
        "cross_y": 0.09756097197532654,
    },
    "cm": {
        "eye": 10000,
        "p": -1.0000377893447876,
        "q": -2.000037908554077,
        "b": 9998.3779296875,
        "depth": 0.9999188780784607,
        "inverse_y": [-5000.0908203125, 4999.27978515625],
        "inverse_w": [-0.5000090599060059, 0.5000279545783997],
        "numerator": 0,
        "w": 0.00010001659393310547,
        "target": [-1584.8846435546875, 0, 537.13671875],
        "source": [-1579.178964679798, 0, 521.3081336574204],
        "center": [630.0499996840954, 280.70000410079956],
        "cross_y": -4.884913444519043,
    },
}


def f32(value):
    return struct.unpack("<f", struct.pack("<f", value))[0]


def unproject_y(pick, depth):
    """Evaluate the two Qt rows with the separate roundings of this build."""
    z = 2 * depth - 1
    a, b = pick["inverse_y"]
    c, d = pick["inverse_w"]
    numerator = f32(f32(a * z) + b)
    w = f32(f32(c * z) + d)
    return numerator, w, f32(numerator / w)


def replay(unit, other):
    r = PICKS[unit]
    mm = 1000 if unit == "m" else 10
    eye, p, q, b = r["eye"], r["p"], r["q"], r["b"]
    depth = r["depth"]
    z = 2 * depth - 1
    a, h = r["inverse_y"]
    c, d = r["inverse_w"]
    # Camera at (0, eye, 0), facing -Y. Model identity, local Y = 0.
    assert r["source"][1] == 0
    assert math.dist(r["center"], (630.5, 279.5)) < 1.5
    assert q / (p - 1) < eye < q / (p + 1)
    assert f32(f32(-eye * p) + q) == b
    num, w, y = unproject_y(r, depth)
    assert (num, w, y) == (r["numerator"], r["w"], r["target"][1])
    swapped = unproject_y(r, PICKS[other]["depth"])[2]
    assert swapped == r["cross_y"]
    # Compare two possible evaluation orders. A numerical match does not
    # identify a driver's internal instruction sequence or storage format.
    div_depth = f32((1 + f32(b / eye)) / 2)
    rcp_depth = f32((1 + f32(b * f32(1 / eye))) / 2)
    assert rcp_depth == depth
    # These are conditional calculations at the SAME observed depth for
    # each unit. They are neither independent errors nor a replacement picker.
    return {
        "eye_mm": eye * mm,
        "depth_separate_P_V": (1 - p + q / eye) / 2,
        "depth_separate_at_100m": (1 - p + q / (100000 / mm)) / 2,
        "depth_stored_VP": (1 + b / eye) / 2,
        "depth_f32_division": div_depth,
        "depth_f32_reciprocal": rcp_depth,
        "depth_observed": depth,
        "y_separate_P_V_mm": (eye - q / (z + p)) * mm,
        "y_stored_VP_mm": (b - z * eye) / (-z - p) * mm,
        "y_stored_inverse_mm": (a * z + h) / (c * z + d) * mm,
        "y_Qt_mm": y * mm,
        "y_Qt_other_depth_mm": swapped * mm,
    }


def audit():
    m = replay("m", "cm")
    cm = replay("cm", "m")
    delta = {k: m[k] - cm[k] for k in m}
    assert delta["depth_f32_division"] == 0
    assert abs(delta["depth_separate_at_100m"] - 2 ** -24) < 1e-11
    assert delta["depth_observed"] == 2 ** -24
    assert abs(delta["y_separate_P_V_mm"]) < 0.001
    assert 48.81 < delta["y_Qt_mm"] < 48.82
    for field in ("source", "target"):
        delta[field + "_xyz_mm"] = [
            1000 * x - 10 * y for x, y in zip(PICKS["m"][field], PICKS["cm"][field])
        ]
    assert max(map(abs, delta["source_xyz_mm"])) < 1e-8
    delta["local_xyz_mm"] = [
        1000 * f32(x) - 10 * f32(y)
        for x, y in zip(PICKS["m"]["source"], PICKS["cm"]["source"])
    ]
    assert delta["local_xyz_mm"][1] == 0
    return {"m": m, "cm": cm, "m_minus_cm": delta}


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Enable Python assertions to verify the saved picks.")
    print(json.dumps(audit(), indent=2))
