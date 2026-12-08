"""Compare persisted and API fill geometry, independent of fill IDs and record order."""
import hashlib
import json


def path_key(path):
    """Keep directed contour edges and arc sweeps, ignoring where a closed path starts."""
    def quant(n):
        return round(float(n), 6) or 0
    if not isinstance(path, list) or len(path) < 2 or not isinstance(path[0], (int, float)):
        return ["native", path]
    x, y = quant(path[0]), quant(path[1])
    start = (x, y)
    i, cmd, edges = 2, "L", []
    while i < len(path):
        if isinstance(path[i], str):
            cmd = path[i]
            i += 1
        if cmd not in ("L", "ARC"):
            return ["native", path]
        count = 2 if cmd == "L" else 3
        if i + count > len(path):
            raise ValueError("Truncated native fill contour")
        vals = [quant(v) for v in path[i:i+count]]
        tx, ty = vals[-2:]
        edges.append([x, y, cmd, *vals])
        x, y, i = tx, ty, i + count
    if (x,y) != start:
        edges.append([x, y, "L", *start])
    return ["edges", sorted(edges)]


def fill_summary(pours):
    def key(obj):
        return json.dumps(obj, separators=(",", ":"), sort_keys=True, ensure_ascii=True)
    groups = {}
    for border in pours:
        bucket = (border["layer"], border["net"])
        sigs = groups.setdefault(bucket, [])
        fills = []
        for f in border["fills"]:
            path = f.get("path") or []
            if not path:
                continue
            if not isinstance(path[0], list):
                path = [path]
            contours = sorted(key(path_key(ring)) for ring in path)
            fills.append(key([f.get("fill"), f.get("lineWidth", f.get("strokeWidth")), contours]))
        sigs.append(hashlib.sha256(key(sorted(fills)).encode()).hexdigest() if fills else "")
    return {str(layer) + "/" + str(net): sorted(sigs) for (layer,net), sigs in sorted(groups.items())}


def saved_copper(pcb):
    borders, fills = {}, {}
    active = False
    for line in pcb.open(encoding="utf-8-sig"):
        h, sep, b = line.rstrip("\r\n").removesuffix("|").partition("||")
        if not sep:
            continue
        h = json.loads(h)
        kind = h["type"]
        if kind == "DOCHEAD":
            active = bool(b) and json.loads(b)["docType"] == "PCB"
        elif active and kind in ("POUR", "POURED"):
            target = borders if kind == "POUR" else fills
            uid = h["id"]
            if kind == "POURED":
                uid = json.loads(uid)[1] if isinstance(uid,str) else uid[1]
            if b:
                target[uid] = json.loads(b)
            else:
                target.pop(uid, None)
    unmatched = set(fills) - set(borders)
    if unmatched:
        raise ValueError("Persisted copper has detached border references: " + str(sorted(unmatched)))
    return fill_summary([{"layer": b["layerId"], "net": b["netName"], "fills": fills.get(uid,{}).get("pourFill",[])}
                         for uid,b in borders.items()])
