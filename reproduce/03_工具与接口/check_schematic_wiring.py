"""Audit a JLCEDA Pro folder schematic, its native ENET and this run's frozen physical-pin table.

--frozen JSON object (UTF-8):
  pins: rows with string ref, pin, code, net ("NC" = explicitly no-connect).
        Optional unit (native partId), symbolUuid and deviceUuid check original bindings.
  powerNets / groundNets: arrays of distinct supply and ground network names.
  netTies: optional list of {"ref": "...", "pins": {"1": "...", "2": "..."}}.
  systemLibraryUuids: optional array of official system library UUIDs read on the target PC.
  markerSymbols: optional mapping from a target-version standard symbol UUID to
                 "port", "power" or "ground" for library symbols with a different title.

Run on the saved project, e.g. python -B check_schematic_wiring.py --project board.eprj3
--enet sch.enet --frozen pins.json --out audit.json [--baseline before.enet].
Exit 0 means all structural checks passed. Check actual visibility on native renders separately.
"""
import argparse
from collections import Counter, defaultdict
from hashlib import sha256
import json
import math
from pathlib import Path


def load(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def require(condition, message):
    if not condition:
        raise ValueError(message)


def read_rules(path):
    obj = load(path)
    require(isinstance(obj, dict) and isinstance(obj.get("pins"), list) and obj["pins"], "Expected a nonempty frozen pins list")
    expected = {}
    codes = {}
    for row in obj["pins"]:
        for k in ("ref", "code", "net"):
            require(isinstance(row.get(k), str) and row[k].strip(), f"Missing frozen {k}: {row}")
        require(isinstance(row.get("pin"), (str, int)) and str(row["pin"]).strip(), f"Missing frozen pin: {row}")
        key = row["ref"], str(row["pin"])
        require(key not in expected, f"Duplicate frozen physical pin: {key}")
        require(codes.setdefault(key[0], row["code"]) == row["code"], f"Inconsistent C number for {key[0]}")
        expected[key] = row
    for k in ("powerNets", "groundNets"):
        names = obj.get(k)
        require(isinstance(names, list) and len(names) == len(set(names)) and
                all(isinstance(n, str) and n.strip() and n != "NC" for n in names), f"Invalid {k} list")
    rails = set(obj["powerNets"])
    grounds = set(obj["groundNets"])
    require(not rails & grounds, "A name cannot be both power and ground")
    require(rails | grounds <= {r["net"] for r in expected.values()}, "Power/ground declaration absent from frozen pin table")
    for tie in obj.get("netTies", []):
        ref = tie["ref"]
        require(isinstance(tie["pins"], dict) and len(set(tie["pins"].values())) >= 2, f"Invalid net tie {ref}")
        for number, name in tie["pins"].items():
            require(name != "NC" and expected.get((ref, str(number)), {}).get("net") == name, f"Unfrozen net tie {ref}.{number}")
    require(all(k in {"port", "power", "ground"} for k in obj.get("markerSymbols", {}).values()), "Invalid marker class")
    return obj, expected, rails, grounds


def documents(path):
    docs = {}
    current = None
    for line in path.read_text("utf-8-sig").splitlines():
        head, sep, tail = line.partition("||")
        if not sep:
            require(not line.strip(), f"Invalid native record in {path.name}")
            continue
        h = json.loads(head)
        body = json.loads(tail.removesuffix("|")) if tail.removesuffix("|") else None
        kind = h["type"]
        if kind == "DOCHEAD":
            current = docs.setdefault((body["docType"], body["uuid"]), {})
        require(current is not None, f"Missing DOCHEAD in {path.name}")
        key = kind, h.get("id")
        if body is None:
            current.pop(key, None)
        else:
            current[key] = body
    return docs


def attributes(records):
    parents = defaultdict(dict)
    for (kind, _), obj in records.items():
        if kind == "ATTR":
            parents[obj["parentId"]][obj["key"]] = obj
    return parents


def value(attrs, key, fallback=""):
    return attrs.get(key, {}).get("value", fallback)


def point(x, y):
    # Native exact axes often acquire sin/cos noise at cardinal rotations.
    require(math.isfinite(x) and math.isfinite(y), "Non-finite native coordinate")
    return round(x, 6), round(y, 6)


def transformed(instance, pin):
    x, y = pin["x"], pin["y"]
    if instance.get("isMirror"):
        x = -x
    theta = math.radians(instance.get("rotation") or 0)
    return point(instance["x"] + x * math.cos(theta) - y * math.sin(theta),
                 instance["y"] + x * math.sin(theta) + y * math.cos(theta))


def standard_class(title):
    text = title.casefold()
    if text.startswith(("netport-", "netlabel-")):
        return "port"
    if text.startswith(("ground-", "analogground-", "protectground-")):
        return "ground"
    if text.startswith("power-"):
        return "power"
    return None


def read_sheet(path, expected, rules, rails, grounds, issues):
    docs = documents(path)
    (uid, records), = [(uid, rec) for (typ, uid), rec in docs.items() if typ == "SCH_PAGE"]
    a = attributes(records)
    page = {"name": path.stem, "uuid": uid, "sha256": digest(path), "pins": [], "markers": [], "instances": []}
    lines = []
    wire_ids = {i for t, i in records if t == "WIRE"}
    used_wires = set()
    seen_nc = set()
    ignored = 0

    def error(kind, **fields):
        issues.append(dict(page=page["name"], kind=kind, **fields))

    def marker(kind, name, xy, ident):
        if (kind == "power" and name not in rails or kind == "ground" and name not in grounds or
                kind == "port" and name in rails | grounds or not name):
            error("wrong_marker_class_or_name", marker=ident, net=name, symbolClass=kind)
        page["markers"].append(dict(kind=kind, net=name, at=xy, id=ident))

    for (typ, i), r in records.items():
        if typ == "LINE" and r.get("lineGroup"):
            group = r["lineGroup"]
            if group not in wire_ids:
                error("unsupported_or_orphan_line_group", line=i)
                continue
            start = point(r["startX"], r["startY"])
            end = point(r["endX"], r["endY"])
            if start == end:
                error("zero_length_line", line=i)
                continue
            used_wires.add(group)
            lines.append((start, end, group))
        elif typ == "ATTR" and r.get("parentId") in wire_ids and r["key"].upper() == "NET":
            ignored += 1
        elif typ == "NETLABEL" or typ == "ATTR" and r["key"] == "_NETLABEL_":
            net = r.get("net") or r.get("value")
            marker("port", net, point(r["x"], r["y"]), i)
            if r.get("valueVisible") is False:
                error("hidden_cross_page_label", net=net, marker=i)
        elif typ == "COMPONENT":
            fields = a[i]
            ref = value(fields, "Designator")
            sym_id = value(fields, "Symbol")
            sym = docs.get(("SYMBOL", sym_id))
            if sym is None:
                error("missing_embedded_symbol", component=i, symbol=sym_id)
                continue
            meta = sym.get(("META", "META"), {})
            unit = r.get("partId")
            pins = [(key, pin) for (t, key), pin in sym.items() if t == "PIN" and pin.get("partId") == unit]
            props = attributes(sym)
            if ref:
                page["instances"].append({"ref": ref, "unit": unit})
                if not pins:
                    error("instance_without_electrical_pins", ref=ref, unit=unit)
                for local_id, pin in pins:
                    number = str(value(props[local_id], "Pin Number"))
                    row = expected.get((ref, number))
                    owner = i + "-" + local_id
                    nc = str(value(a[owner], "NO_CONNECT")).lower() in {"yes", "true", "1"}
                    if nc:
                        seen_nc.add(owner)
                    if row is None:
                        error("unfrozen_pin", ref=ref, pin=number)
                    else:
                        for field, actual in (("unit", unit), ("code", value(fields, "Supplier Part")),
                                              ("deviceUuid", value(fields, "Device")), ("symbolUuid", sym_id)):
                            if field in row and row[field] != actual:
                                error("instance_binding_mismatch", ref=ref, pin=number, field=field,
                                      expected=row[field], actual=actual)
                    page["pins"].append(dict(ref=ref, pin=number, net=row["net"] if row else "?", nc=nc, at=transformed(r, pin)))
                continue
            kind = rules.get("markerSymbols", {}).get(sym_id) or standard_class(meta.get("title", ""))
            if not kind:
                if pins:
                    error("unclassified_electrical_symbol", symbol=sym_id, title=meta.get("title"))
                continue
            if len(pins) != 1:
                error("invalid_marker_pin_count", marker=i, count=len(pins))
                continue
            name = value(fields, "Name") or value(fields, "Global Net Name")
            if value(fields, "Global Net Name", name) not in {None, "", name}:
                error("inconsistent_symbol_names", marker=i)
            if rules.get("systemLibraryUuids") and meta.get("source", "").split("|")[-1] not in rules["systemLibraryUuids"]:
                error("marker_library_mismatch", marker=i, symbol=sym_id)
            if not any(t in {"POLY", "LINE", "RECT", "ELLIPSE", "ARC"} for t, _ in sym):
                error("missing_marker_geometry", marker=i)
            instance_name = fields.get("Name", {})
            visibility = instance_name.get("valueVisible")
            if visibility is None:
                visibility = props[unit].get("Name", {}).get("valueVisible")
            if visibility is False:
                error("hidden_marker_name", marker=i, net=name)
            marker(kind, name, transformed(r, pins[0][1]), i)
        elif typ == "BUS":
            error("unsupported_bus_use_individual_signal_wires", id=i)
    for wire in sorted(wire_ids - used_wires):
        error("wire_group_without_segments", id=wire)
    nc_markers = {r["parentId"] for (t, _), r in records.items()
                  if t == "ATTR" and r["key"] == "NO_CONNECT" and str(r["value"]).lower() in {"yes", "true", "1"}}
    for owner in sorted(nc_markers - seen_nc):
        error("orphan_nc_marker", pinOwner=owner)
    page.update(ignoredWireNameAttributes=ignored, lineCount=len(lines))
    return page, lines


def inspect(page, lines, per_net, rails, grounds, issues):
    def error(kind, **fields):
        issues.append(dict(page=page["name"], kind=kind, **fields))
    pins, marks = defaultdict(list), defaultdict(list)
    local = set()
    for pin in page["pins"]:
        pins[pin["at"]].append(pin)
        if pin["net"] != "NC":
            local.add(pin["net"])
        if (pin["net"] == "NC") != pin["nc"]:
            error("nc_marker_mismatch", pin=pin)
    for mark in page["markers"]:
        marks[mark["at"]].append(mark)
    coordinates = set(pins) | set(marks) | {p for a, b, _ in lines for p in (a, b)}
    by_x, by_y = defaultdict(set), defaultdict(set)
    for p in coordinates:
        by_x[p[0]].add(p)
        by_y[p[1]].add(p)
    graph, source_groups = defaultdict(set), defaultdict(set)
    for a, b, group in lines:
        if a[0] == b[0]:
            stops = sorted(p for p in by_x[a[0]] if min(a[1], b[1]) <= p[1] <= max(a[1], b[1]))
        elif a[1] == b[1]:
            stops = sorted(p for p in by_y[a[1]] if min(a[0], b[0]) <= p[0] <= max(a[0], b[0]))
        else:
            error("non_rectilinear_wire", group=group, start=a, end=b)
            continue
        for start, end in zip(stops, stops[1:]):
            graph[start].add(end)
            graph[end].add(start)
            source_groups[start].add(group)
            source_groups[end].add(group)
    # Coincident ends can appear connected on paper while the editor kept
    # separate native wire groups. A crossing of two interiors without an
    # endpoint, pin, or marker at the crossing does not produce a vertex.
    for at, groups in source_groups.items():
        if len(groups) > 1:
            error("multiple_native_wire_groups_share_contact", at=at, groups=sorted(groups))
    for p, ends in pins.items():
        for pin in ends:
            if pin["net"] == "NC":
                if p in graph or p in marks or len(ends) > 1:
                    error("connected_nc", pin=pin)
            elif p not in graph:
                error("unwired_pin", pin=pin)
    for p in marks:
        if p not in graph:
            error("unwired_marker", at=p, markers=marks[p])
    for p, neighbours in graph.items():
        if len(neighbours) == 1 and p not in pins and p not in marks:
            error("dangling_wire_end", at=p)
    islands = []
    island_counts, group_islands = Counter(), Counter()
    unseen = set(graph)
    while unseen:
        start = min(unseen)
        unseen.remove(start)
        stack, nodes = [start], {start}
        while stack:
            here = stack.pop()
            new = graph[here] & unseen
            unseen -= new
            nodes.update(new)
            stack.extend(new)
        terminals = [pin for p in nodes for pin in pins.get(p, ())]
        symbols = [m for p in nodes for m in marks.get(p, ())]
        names = sorted({v["net"] for v in terminals + symbols}, key=str)
        groups = {g for p in nodes for g in source_groups.get(p, ())}
        group_islands.update(groups)
        island = dict(nets=names, pins=sorted((v["ref"], v["pin"]) for v in terminals), markers=sorted(m["id"] for m in symbols))
        islands.append(island)
        if len(names) != 1 or not terminals:
            error("short_or_unattributed_island", island=island)
            continue
        name = names[0]
        island_counts[name] += 1
        if name in rails | grounds and not any(m["kind"] in {"ground", "power"} and m["net"] == name for m in symbols):
            error("missing_local_supply_symbol", island=island)
    for group, count in group_islands.items():
        if count > 1:
            error("one_native_wire_group_spans_disconnected_islands", group=group, count=count)
    ports = Counter(m["net"] for m in page["markers"] if m["kind"] == "port")
    for name in (local | set(ports)) - rails - grounds:
        if island_counts[name] != 1:
            error("ordinary_signal_island_count", net=name, count=island_counts[name])
        wanted = int(name in local and len(per_net[name]) > 1)
        if ports[name] != wanted:
            error("cross_page_entrance_count", net=name, actual=ports[name], expected=wanted)
    page.update(islands=islands, ports=dict(ports))


def read_enet(path, expected, issues):
    actual, seen_refs = {}, set()
    components = load(path)["components"]
    require(isinstance(components, dict) and components, f"Empty or unsupported ENET: {path.name}")
    for comp in components.values():
        ref = comp["props"]["Designator"]
        if ref in seen_refs:
            issues.append(dict(kind="duplicate_enet_ref", file=path.name, ref=ref))
        seen_refs.add(ref)
        for default, item in comp["pinInfoMap"].items():
            key = ref, str(item.get("number", default))
            if key in actual:
                issues.append(dict(kind="duplicate_enet_pin", file=path.name, pin=key))
            actual[key] = item.get("net") or "NC"
            if key in expected and expected[key]["code"] != comp["props"].get("Supplier Part"):
                issues.append(dict(kind="enet_c_number_mismatch", file=path.name, pin=key))
    for key in sorted(set(actual) | set(expected)):
        net = expected.get(key, {}).get("net")
        if actual.get(key) != net:
            issues.append(dict(kind="enet_pin_mismatch", file=path.name, pin=key, expected=net, actual=actual.get(key)))
    return actual


def audit(args):
    rules, expected, rails, grounds = read_rules(args.frozen)
    profile = load(args.project)["profile"]
    indexed = profile["sheets"]
    require(indexed, "Empty native page index")
    issues, sheets = [], []
    per_net, pin_counts, unit_counts = defaultdict(set), Counter(), Counter()
    for path in sorted((args.project.parent / "sch").rglob("*.esch2")):
        page, lines = read_sheet(path, expected, rules, rails, grounds, issues)
        if page["uuid"] not in indexed or path.parent.name != profile["schematics"][indexed[page["uuid"]]["schematic_uuid"]]["name"]:
            issues.append(dict(kind="page_index_link_mismatch", file=path.name))
        for pin in page["pins"]:
            pin_counts[pin["ref"], pin["pin"]] += 1
            if pin["net"] != "NC":
                per_net[pin["net"]].add(page["uuid"])
        unit_counts.update((r["ref"], r["unit"]) for r in page["instances"])
        sheets.append((page, lines))
    if Counter(p["uuid"] for p, _ in sheets) != Counter(indexed.keys()):
        issues.append(dict(kind="native_page_set_mismatch"))
    for key in sorted(set(expected) | set(pin_counts)):
        if pin_counts[key] != 1:
            issues.append(dict(kind="physical_pin_count", pin=key, count=pin_counts[key]))
    for key, count in unit_counts.items():
        if count != 1:
            issues.append(dict(kind="duplicate_symbol_unit", ref=key[0], unit=key[1], count=count))
    for page, lines in sheets:
        inspect(page, lines, per_net, rails, grounds, issues)
    current = read_enet(args.enet, expected, issues)
    if args.baseline and read_enet(args.baseline, expected, issues) != current:
        issues.append(dict(kind="before_after_enet_differ"))
    # Frozen pin coverage plus verified physical geometry also verifies each declared tie end.
    for tie in rules.get("netTies", []):
        for number, name in tie["pins"].items():
            if current.get((tie["ref"], str(number))) != name:
                issues.append(dict(kind="net_tie_terminal_mismatch", ref=tie["ref"], pin=number, expected=name))
    return dict(passed=not issues, issueCount=len(issues), projectSHA256=digest(args.project),
                frozenSHA256=digest(args.frozen), enetSHA256=digest(args.enet),
                baselineSHA256=digest(args.baseline) if args.baseline else None,
                physicalPins=len(pin_counts), parts=len({ref for ref, _ in pin_counts}),
                networks=len(per_net), nc=sum(p["nc"] for page, _ in sheets for p in page["pins"]),
                pages=[p for p, _ in sheets], issues=issues)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for flag in ("project", "enet", "frozen", "baseline", "out"):
        parser.add_argument("--" + flag, type=Path, required=flag != "baseline")
    args = parser.parse_args()
    require(args.out.resolve() not in {p.resolve() for p in (args.project, args.frozen, args.enet, args.baseline) if p},
            "Output would overwrite an input")
    try:
        result = audit(args)
    except (ValueError, OSError, KeyError, TypeError, AttributeError) as exc:
        result = dict(passed=False, issueCount=1, issues=[dict(kind="invalid_or_unsupported_input", detail=str(exc))])
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding="utf-8")
    print(json.dumps({k: result[k] for k in ("passed", "issueCount", "parts", "physicalPins", "networks", "nc") if k in result}))
    return 0 if result["passed"] else 2


if __name__ == "__main__":
    raise SystemExit(main())

