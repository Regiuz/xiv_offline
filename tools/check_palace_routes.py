#!/usr/bin/env python3
"""Validate Palace floor 1 nav links using tools/palace_nav.cpp probe output."""
import subprocess
import sys

ROUTES = (
    (0, 1, 5, 2, 6),
    (0, 1, 5, 2, 7),
    (0, 2, 5, 1, 3),
    (0, 2, 5, 1, 4),
)

DRIFT_LIMIT = 0.5


def edge(a, b):
    return (a, b) if a < b else (b, a)


REQUIRED_EDGES = {edge(a, b) for route in ROUTES for a, b in zip(route, route[1:])}


def parse_probe(stdout, coords):
    count = len(coords)
    anchors = {}
    pairs = set()

    for line in stdout.splitlines():
        parts = line.split()
        if not parts:
            continue
        if parts[0] == "anchor":
            if len(parts) < 3:
                raise RuntimeError(f"malformed anchor line: {line}")
            index = int(parts[1])
            if not 0 <= index < count or index in anchors:
                raise RuntimeError(f"invalid or duplicate anchor index: {line}")
            if parts[2] == "none":
                anchors[index] = None
            else:
                if len(parts) != 5:
                    raise RuntimeError(f"malformed anchor line: {line}")
                anchors[index] = tuple(float(v) for v in parts[2:5])
        elif parts[0] == "pair":
            if len(parts) != 11:
                raise RuntimeError(f"malformed pair line: {line}")
            a, b = int(parts[1]), int(parts[2])
            if 0 <= a < count and 0 <= b < count and a != b:
                pairs.add(edge(a, b))

    if len(anchors) != count:
        raise RuntimeError(f"probe returned {len(anchors)}/{count} anchors")

    for index in range(count):
        pos = anchors[index]
        if pos is None:
            raise RuntimeError(f"anchor {index} is not on the navmesh")
        expected = coords[index]
        drift = sum((got - want) ** 2 for got, want in zip(pos, expected)) ** 0.5
        if not drift <= DRIFT_LIMIT:
            raise RuntimeError(
                f"anchor {index} drift {drift:.3f}m exceeds {DRIFT_LIMIT}m "
                f"(expected {expected}, got {pos})"
            )

    return pairs


def run_probe(probe, nav, coords):
    payload = "".join(f"{x:.3f} {y:.3f} {z:.3f}\n" for x, y, z in coords)
    try:
        result = subprocess.run(
            [probe, nav], input=payload, text=True, capture_output=True
        )
    except OSError as exc:
        raise RuntimeError(f"failed to run probe: {exc}") from exc
    if result.returncode != 0:
        detail = result.stderr.strip() or result.stdout.strip()
        raise RuntimeError(f"probe exited {result.returncode}: {detail}")
    return parse_probe(result.stdout, coords)


def main(argv):
    if len(argv) != 3:
        print(f"usage: {argv[0]} PROBE NAV", file=sys.stderr)
        return 2

    probe, nav = argv[1], argv[2]
    try:
        layout = subprocess.check_output([probe, "--floor"], text=True).splitlines()
        rooms = [tuple(map(float, s.split()[1:])) for s in layout if s.startswith("room ")]
        landings = [tuple(map(float, s.split()[1:])) for s in layout if s.startswith("landing ")]
        routes = tuple(tuple(map(int, s.split()[1:])) for s in layout if s.startswith("route "))
        if len(rooms) != 8 or len(landings) != 8 or routes != ROUTES:
            raise RuntimeError("unexpected Floor 1 layout")
        anchors = rooms + landings[1:]
        required = REQUIRED_EDGES | {(i, i + 7) for i in range(1, 8)}
        sites = {(int(parts[1]), tuple(map(float, parts[2:])))
                 for parts in map(str.split, layout) if parts and parts[0] == "trap"}
        if len(sites) != 9:
            raise RuntimeError("expected nine distinct trap locations")
        for room, pos in sorted(sites):
            required.add(edge(room, len(anchors)))
            anchors.append(pos)
        forward = run_probe(probe, nav, anchors)
        reversed_coords = anchors[::-1]
        last = len(anchors) - 1
        backward = {
            edge(last - a, last - b)
            for a, b in run_probe(probe, nav, reversed_coords)
        }
    except (RuntimeError, ValueError, OSError, subprocess.SubprocessError) as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        return 1

    missing_forward = sorted(required - forward)
    missing_backward = sorted(required - backward)
    if missing_forward or missing_backward:
        if missing_forward:
            print(f"FAIL: missing links forward: {missing_forward}", file=sys.stderr)
        if missing_backward:
            print(f"FAIL: missing links backward: {missing_backward}", file=sys.stderr)
        return 1

    print(
        f"OK: {len(anchors)} anchors within {DRIFT_LIMIT}m; "
        f"{len(ROUTES)} routes ({len(required)} links) valid in both directions"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
