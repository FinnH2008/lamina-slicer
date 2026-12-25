#!/usr/bin/env python3
"""Baut die Lamina-Profilbibliothek aus den Herstellerprofilen.

Aufruf:
  build_library.py <OrcaSlicer/resources/profiles> <PrusaResearch-Bundle.ini> <Zielordner>

Regeln (siehe docs/PROFILES.md):
- Temperaturen und Kuehlung gehoeren zum Filament und kommen vom Filamenthersteller.
- Durchflussgrenze, Flussfaktor und Pressure Advance gehoeren zum Drucker und
  kommen aus dessen eigenem Profil. Ein Bambu-Wert von 21 mm3/s gilt nur an
  einem Bambu-Hotend.
- Jeder Eintrag traegt seine Herkunft: "stock", "sister" oder "derived".
"""
import glob
import json
import os
import re
import sys

ORCA, PRUSA_INI, OUT = sys.argv[1:4]
ENGINE = "2.5.4"


def first(v):
    return v[0] if isinstance(v, list) and v else v


def num(v, default=None):
    v = first(v)
    try:
        return float(str(v).rstrip("%"))
    except (TypeError, ValueError):
        return default


# --- Orca-Profile einlesen und Vererbung aufloesen -------------------------
def load_vendor(vendor):
    out = {}
    for f in glob.glob(os.path.join(ORCA, vendor, "**", "*.json"), recursive=True):
        with open(f, encoding="utf-8") as fh:
            j = json.load(fh)
        if "name" in j and "type" in j:
            out[(j["type"], j["name"])] = j
    return out


VENDORS = {v: load_vendor(v) for v in ("Anycubic", "Prusa", "BBL", "OrcaFilamentLibrary")}


def resolve(vendor, typ, name):
    src = vendor
    j = VENDORS[vendor].get((typ, name))
    if j is None:
        src = "OrcaFilamentLibrary"
        j = VENDORS[src].get((typ, name))
    if j is None:
        raise KeyError(f"{vendor}/{typ}/{name}")
    base = resolve(src, typ, j["inherits"]) if j.get("inherits") else {}
    return {**base, **j}


META = {"inherits", "setting_id", "filament_id", "instantiation", "compatible_printers",
        "compatible_prints", "compatible_printers_condition", "compatible_prints_condition",
        "renamed_from", "include", "description"}


def flat(vendor, typ, name, new_name):
    j = {k: v for k, v in resolve(vendor, typ, name).items() if k not in META}
    j.update(name=new_name, type=typ, **{"from": "User"}, version="2.5.4.0", inherits="")
    j[{"machine": "printer_settings_id", "process": "print_settings_id",
       "filament": "filament_settings_id"}[typ]] = [new_name] if typ == "filament" else new_name
    return j


# --- PrusaSlicer-Bundle -----------------------------------------------------
def load_prusa(path):
    sec, cur = {}, None
    with open(path, encoding="utf-8") as fh:
        for line in fh:
            line = line.rstrip("\n")
            m = re.match(r"\[(.+)\]$", line)
            if m:
                cur = sec[m[1]] = {}
            elif cur is not None and " = " in line and not line.startswith("#"):
                k, v = line.split(" = ", 1)
                cur[k] = v
    return sec


PRUSA = load_prusa(PRUSA_INI)


def prusa(name):
    d, o = PRUSA.get("filament:" + name, {}), {}
    for p in filter(None, (x.strip() for x in d.get("inherits", "").split(";"))):
        o.update(prusa(p))
    o.update(d)
    return o


# --- Drucker ----------------------------------------------------------------
PRINTERS = {
    "kobra-s1": {
        "name": "Anycubic Kobra S1 Combo", "short": "Kobra S1", "vendor": "Anycubic",
        "bed": [250, 250], "height": 250, "nozzle": 0.4, "kinematics": "corexy",
        "enclosed": True, "bowden": False, "slots": 4, "maxNozzle": 320, "maxBed": 120,
        "link": "moonraker", "fileExt": "gcode",
        "limitsSource": "Hotend 320 °C laut Anycubic-Shop, Bett 120 °C laut Testbericht",
    },
    "prusa-mini": {
        "name": "Prusa MINI+", "short": "MINI+", "vendor": "Prusa",
        "bed": [180, 180], "height": 180, "nozzle": 0.4, "kinematics": "cantilever",
        "enclosed": False, "bowden": True, "slots": 1, "maxNozzle": 280, "maxBed": 100,
        "link": "prusalink", "fileExt": "gcode",
        "limitsSource": "Düse 280 °C, Bett 100 °C laut Prusa-Produktseite",
    },
}

MACHINE = {
    "kobra-s1": flat("Anycubic", "machine", "Anycubic Kobra S1 0.4 nozzle", "Lamina Kobra S1 0.4"),
    "prusa-mini": flat("Prusa", "machine", "Prusa MINIIS 0.4 nozzle", "Lamina MINI+ 0.4"),
}
PROCESS = {
    "kobra-s1": flat("Anycubic", "process", "0.20mm Standard @Anycubic Kobra S1 0.4 nozzle", "Lamina Kobra S1"),
    "prusa-mini": flat("Prusa", "process", "0.20mm Standard @MINIIS", "Lamina MINI+"),
}

# --- Materialklassen: druckereigene Grenzen ----------------------------------
# flow = mm3/s, ratio = Flussfaktor, pa = Pressure Advance. Quelle: Profile des
# jeweiligen Druckers (S1: Anycubic, ergaenzt um S1 Max; MINI+: Prusa Input Shaper).
CLASS = {
    "kobra-s1": {
        "PLA": (15, .98, .035), "PLA-HS": (18, .96, .036), "PLA-SILK": (12, .96, .036),
        "PLA-CF": (12, .94, .030), "PETG": (12, .96, .056), "PETG-CF": (5, .98, .040),
        "ABS": (15, .95, .040), "ASA": (12, .98, .045), "PC": (12, .95, .040),
        "PA": (12, .98, .040), "FIBER": (8, .96, .025), "TPU": (3.2, 1.0, .020),
        "TPU-ACE": (10, .98, .050), "PVA": (6, .95, .050), "OTHER": (8, .97, .040),
    },
    "prusa-mini": {
        "PLA": (14, 1, .27), "PLA-HS": (14, 1, .27), "PLA-SILK": (7, 1, .24),
        "PLA-CF": (12, 1, .27), "PETG": (9, 1, .36), "PETG-CF": (8, 1, .36),
        "ABS": (10, 1, .19), "ASA": (10, 1, .19), "PC": (7, 1, .19),
        "PA": (8, 1, .19), "FIBER": (8, 1, .36), "TPU": (1.35, 1.15, 0),
        "TPU-ACE": (1.35, 1.15, 0), "PVA": (4, 1, .19), "OTHER": (7, 1, .19),
    },
}
BASE_FILAMENT = {
    "kobra-s1": ("Anycubic", lambda c: {
        "PETG": "Anycubic PETG", "PETG-CF": "Anycubic PETG", "ABS": "Anycubic ABS",
        "ASA": "Anycubic ASA", "PC": "Anycubic ASA", "PA": "Anycubic ASA", "FIBER": "Anycubic ASA",
        "TPU": "Anycubic TPU", "TPU-ACE": "Anycubic TPU",
    }.get(c, "Anycubic PLA") + " @Anycubic Kobra S1 0.4 nozzle"),
    "prusa-mini": ("Prusa", lambda c: {
        "PETG": "Generic PETG", "PETG-CF": "Generic PETG", "ABS": "Generic ABS",
        "ASA": "Generic ASA", "PC": "Generic PC", "PA": "Generic PA", "FIBER": "Generic PA-CF",
        "TPU": "Generic TPU", "TPU-ACE": "Generic TPU", "PVA": "Generic PVA",
    }.get(c, "Generic PLA") + " @Prusa MINIIS"),
}
# Trocknen: (Grad C, Stunden, belegt?). Belegt = Bambu- bzw. Anycubic-Wiki.
DRY = {"PLA": (50, 8, True), "PETG": (65, 8, True), "TPU": (70, 8, True), "ABS": (80, 8, True),
       "ASA": (80, 8, False), "PC": (80, 8, False), "PA": (80, 12, False), "PVA": (70, 12, False)}


def classify(name, typ):
    n, t = name.upper(), typ.upper()
    if t.startswith("TPU") or t.startswith("TPE"):
        return "TPU-ACE" if "FOR AMS" in n or "FOR ACE" in n else "TPU"
    fiber = bool(re.search(r"[- ](CF|GF)\d*\b|-CF|-GF", t + " " + n))
    if t.startswith("PLA"):
        if fiber:
            return "PLA-CF"
        if "SILK" in n:
            return "PLA-SILK"
        return "PLA-HS" if re.search(r"HIGH SPEED|RAPID|TURBO| HS\b", n) else "PLA"
    if t.startswith(("PETG", "PCTG")):
        return "PETG-CF" if fiber else "PETG"
    if fiber:
        return "FIBER"
    for k in ("ABS", "ASA", "PC", "PVA", "BVOH"):
        if t.startswith(k):
            return "PVA" if k == "BVOH" else k
    return "PA" if t.startswith("PA") else "OTHER"


def family(cls):
    return {"FIBER": "PA"}.get(cls, cls.split("-")[0])


def values_from_orca(r):
    return {
        "nozzleFirst": num(r.get("nozzle_temperature_initial_layer"), 220),
        "nozzle": num(r.get("nozzle_temperature"), 220),
        "bed": max(num(r.get("hot_plate_temp"), 0), num(r.get("textured_plate_temp"), 0)) or 60,
        "maxFlow": num(r.get("filament_max_volumetric_speed"), 8),
        "ratio": num(r.get("filament_flow_ratio"), 1),
        "pa": num(r.get("pressure_advance"), 0),
        "fanMin": num(r.get("fan_min_speed"), 0), "fanMax": num(r.get("fan_max_speed"), 100),
        "layerTime": num(r.get("slow_down_layer_time"), 8),
        "retract": num(r.get("filament_retraction_length")),
        "density": num(r.get("filament_density"), 0) or (0.95 if ftype(r) == "EVA" else 1.24),
        "low": num(r.get("nozzle_temperature_range_low"), 190),
        "high": num(r.get("nozzle_temperature_range_high"), 240),
        "softening": num(r.get("temperature_vitrification"), 0),
        "hrc": num(r.get("required_nozzle_HRC"), 3) or 3,
    }


def entry(pid, brand, label, typ, v, origin, source, bed_first=None):
    p, cls = PRINTERS[pid], classify(label, typ)
    v, notes, level = dict(v), [], "ok"

    def warn(text, lv="care"):
        nonlocal level
        notes.append(text)
        order = ("ok", "care", "no")
        level = max(level, lv, key=order.index)

    if origin == "derived":
        flow, ratio, pa = CLASS[pid][cls]
        if v["maxFlow"] > flow:
            notes.append(f"Durchfluss von {v['maxFlow']:g} auf {flow:g} mm³/s begrenzt, mehr sieht das "
                         f"Druckerprofil für diese Materialklasse nicht vor.")
        v["maxFlow"] = min(v["maxFlow"], flow)
        # Schaeumende Filamente leben von einem stark reduzierten Flussfaktor.
        foaming = v["ratio"] < .8
        v["ratio"] = v["ratio"] if foaming else ratio
        v["pa"] = pa
        if foaming:
            warn("Schäumt auf. Flussfaktor unbedingt mit einem Testwürfel kalibrieren.")
        if p["bowden"]:
            v["retract"] = 2.7 if cls in ("ABS",) else 3 if family(cls) == "TPU" else None
    if v["nozzle"] > p["maxNozzle"] or v["nozzleFirst"] > p["maxNozzle"]:
        warn(f"Braucht {max(v['nozzle'], v['nozzleFirst']):g} °C, der Drucker schafft {p['maxNozzle']} °C.", "no")
    if v["bed"] > p["maxBed"]:
        warn(f"Bett auf {p['maxBed']} °C begrenzt, ideal wären {v['bed']:g} °C.")
        v["bed"] = p["maxBed"]
    if v["hrc"] >= 30:
        warn("Abrasiv: nur mit gehärteter Düse drucken.")
    fam = family(cls)
    if fam in ("ABS", "ASA", "PC", "PA") and not p["enclosed"]:
        warn("Verzieht sich ohne Einhausung leicht.")
    if fam == "PLA" and p["enclosed"]:
        notes.append("Bei langen Drucken Deckel abnehmen, sonst wird PLA im warmen Bauraum weich.")
    if cls == "TPU" and p["slots"] > 1:
        warn("Nicht durch die ACE führen. Spule direkt am Drucker einspannen.")
    if fam == "TPU" and p["bowden"]:
        warn("Weiches Material im Bowden-Schlauch: langsam drucken.")
    dry = DRY.get(fam)
    d = {"temp": dry[0], "hours": dry[1], "sourced": dry[2]} if dry else None
    if d and p["slots"] > 1 and d["temp"] > 55:
        notes.append("Die erste ACE Pro trocknet nur bis 55 °C. Vorher extern trocknen.")
    v = {k: (round(x, 4) if isinstance(x, float) else x) for k, x in v.items()}
    slug = re.sub(r"[^a-z0-9]+", "-", f"{brand}-{label}".lower().replace("+", " plus")).strip("-")
    return {"id": slug, "brand": brand, "name": label, "type": typ, "family": fam, "class": cls,
            "values": v, "origin": origin, "source": source, "level": level, "notes": notes, "dry": d}


BRANDS = ["Panchroma", "PolyTerra", "PolyLite", "Fiberon", "Polymaker", "Elegoo", "Overture",
          "SUNLU", "eSUN", "JAYO", "Generic", "Recycling Fabrik", "Eolas Prints", "3D-Fuel"]
MAKER = {"Panchroma": "Polymaker", "PolyTerra": "Polymaker", "PolyLite": "Polymaker", "Fiberon": "Polymaker"}


# Reihenfolge im Regal: eigene Marke des Druckers und die verbreiteten zuerst.
SHELF = ["Anycubic", "Bambu Lab", "Generic", "Polymaker", "eSUN", "SUNLU", "Elegoo", "Overture"]


def shelf_key(e):
    return (SHELF.index(e["brand"]) if e["brand"] in SHELF else 99, e["brand"].lower(), e["name"].lower())


def ftype(r):
    return str(first(r.get("filament_type")) or "PLA")


def filaments(pid):
    out = {}

    def add(e):
        out.setdefault(e["id"], e)  # erste Quelle gewinnt: stock vor derived

    if pid == "kobra-s1":
        for (vend, tail, origin, why) in (
            ("Anycubic", " @Anycubic Kobra S1 0.4 nozzle", "stock", "Anycubic-Profil für den Kobra S1"),
            ("Anycubic", " @Anycubic Kobra S1 Max 0.4 nozzle", "sister", "Anycubic-Profil für den Kobra S1 Max"),
        ):
            for (t, n) in sorted(VENDORS[vend]):
                if t == "filament" and n.endswith(tail) and n.startswith("Anycubic"):
                    r = resolve(vend, t, n)
                    add(entry(pid, "Anycubic", n[9:-len(tail)], ftype(r), values_from_orca(r), origin, why))
    else:
        for sec in sorted(PRUSA):
            m = re.match(r"filament:(Prusament|Buddy3D|Generic) (.+) @MINIIS$", sec)
            if not m:
                continue
            r = prusa(sec[9:])
            pa = re.search(r"==0\.4\}([\d.]+)", r.get("start_filament_gcode", ""))
            g = lambda k, d=0: float(r.get(k) or d) if r.get(k) != "nil" else d
            typ = r.get("filament_type", "PLA")
            first_t, t = g("first_layer_temperature"), g("temperature")
            add(entry(pid, m[1], m[2], typ, {
                "nozzleFirst": first_t, "nozzle": t, "bed": g("bed_temperature"),
                "maxFlow": g("filament_max_volumetric_speed"), "ratio": g("extrusion_multiplier", 1),
                "pa": float(pa[1]) if pa else 0, "fanMin": g("min_fan_speed"), "fanMax": g("max_fan_speed"),
                "layerTime": g("slowdown_below_layer_time"), "retract": g("filament_retract_length") or None,
                "density": g("filament_density", 1.24), "low": t - 20, "high": min(t + 20, 280),
                "softening": 0, "hrc": 3,
            }, "stock", "Prusa-Profil für den MINI+ mit Input Shaper"))
        for n, typ in (("Generic TPU @Prusa MINIIS", "TPU"), ("Generic PC @Prusa MINIIS", "PC"),
                       ("Generic PA @Prusa MINIIS", "PA"), ("Generic PVA @Prusa MINIIS", "PVA"),
                       ("Generic PLA-CF @Prusa MINIIS", "PLA-CF"), ("Generic ASA @Prusa MINIIS", "ASA")):
            add(entry(pid, "Generic", n.split(" @")[0][8:], typ,
                      values_from_orca(resolve("Prusa", "filament", n)), "stock", "Orca-Profil für den MINI+"))
        for (t, n) in sorted(VENDORS["Anycubic"]):
            tail = " @Anycubic Kobra S1 0.4 nozzle"
            if t == "filament" and n.endswith(tail) and n.startswith("Anycubic"):
                r = resolve("Anycubic", t, n)
                add(entry(pid, "Anycubic", n[9:-len(tail)], ftype(r), values_from_orca(r), "derived",
                          "Temperaturen von Anycubic, Grenzwerte vom MINI+"))
    for (t, n) in sorted(VENDORS["BBL"]):
        if t == "filament" and re.match(r"Bambu .+ @base$", n):
            r = resolve("BBL", t, n)
            add(entry(pid, "Bambu Lab", n[6:-6], ftype(r), values_from_orca(r), "derived",
                      f"Temperaturen von Bambu Lab, Grenzwerte vom {PRINTERS[pid]['short']}"))
    for (t, n) in sorted(VENDORS["OrcaFilamentLibrary"]):
        if t != "filament" or not n.endswith(" @System"):
            continue
        base = n[:-8]
        brand = next((b for b in BRANDS if base.startswith(b + " ")), None)
        if not brand:
            continue
        r = resolve("OrcaFilamentLibrary", t, n)
        label = base[len(brand) + 1:] if brand not in MAKER else base
        add(entry(pid, MAKER.get(brand, brand), label, ftype(r), values_from_orca(r), "derived",
                  f"Temperaturen aus der Orca-Filamentbibliothek, Grenzwerte vom {PRINTERS[pid]['short']}"))
    if pid == "prusa-mini":
        return sorted(out.values(), key=lambda e: (e["brand"] not in ("Prusament", "Buddy3D"),
                                                 e["brand"] != "Prusament", shelf_key(e)))
    return sorted(out.values(), key=shelf_key)


# --- Rezepte -----------------------------------------------------------------
# Drei Eckpunkte; die App mischt sie stufenlos. Tempo ist das Herstellerprofil,
# Schoenheit senkt Tempo und Beschleunigung an sichtbaren Flaechen, Festigkeit
# baut Material dort auf, wo Last laeuft: in Waende statt in Fuellung.
ANCHORS = {
    "kobra-s1": {
        "speed": dict(outer_wall_speed=200, inner_wall_speed=300, sparse_infill_speed=270, internal_solid_infill_speed=250,
                      top_surface_speed=200, gap_infill_speed=250, outer_wall_acceleration=5000, inner_wall_acceleration=6000,
                      top_surface_acceleration=2000, default_acceleration=10000, wall_loops=2, top_shell_layers=4,
                      bottom_shell_layers=3, sparse_infill_density=10),
        "beauty": dict(outer_wall_speed=90, inner_wall_speed=180, sparse_infill_speed=220, internal_solid_infill_speed=180,
                       top_surface_speed=90, gap_infill_speed=100, outer_wall_acceleration=2500, inner_wall_acceleration=4000,
                       top_surface_acceleration=1500, default_acceleration=6000, wall_loops=3, top_shell_layers=6,
                       bottom_shell_layers=4, sparse_infill_density=12),
        "strength": dict(outer_wall_speed=120, inner_wall_speed=180, sparse_infill_speed=180, internal_solid_infill_speed=180,
                         top_surface_speed=150, gap_infill_speed=120, outer_wall_acceleration=3000, inner_wall_acceleration=4000,
                         top_surface_acceleration=2000, default_acceleration=6000, wall_loops=5, top_shell_layers=6,
                         bottom_shell_layers=5, sparse_infill_density=35),
    },
    "prusa-mini": {
        "speed": dict(outer_wall_speed=140, inner_wall_speed=140, sparse_infill_speed=140, internal_solid_infill_speed=140,
                      top_surface_speed=80, gap_infill_speed=80, outer_wall_acceleration=2000, inner_wall_acceleration=2500,
                      top_surface_acceleration=1000, default_acceleration=2000, wall_loops=2, top_shell_layers=4,
                      bottom_shell_layers=3, sparse_infill_density=10),
        "beauty": dict(outer_wall_speed=40, inner_wall_speed=70, sparse_infill_speed=110, internal_solid_infill_speed=110,
                       top_surface_speed=60, gap_infill_speed=50, outer_wall_acceleration=1200, inner_wall_acceleration=1800,
                       top_surface_acceleration=800, default_acceleration=2000, wall_loops=3, top_shell_layers=6,
                       bottom_shell_layers=4, sparse_infill_density=12),
        "strength": dict(outer_wall_speed=45, inner_wall_speed=80, sparse_infill_speed=100, internal_solid_infill_speed=110,
                         top_surface_speed=80, gap_infill_speed=60, outer_wall_acceleration=1500, inner_wall_acceleration=2000,
                         top_surface_acceleration=1000, default_acceleration=2000, wall_loops=5, top_shell_layers=6,
                         bottom_shell_layers=5, sparse_infill_density=35),
    },
}
COMMON = {"wall_sequence": "inner wall/outer wall", "precise_outer_wall": "1", "elefant_foot_compensation": "0.15"}

# id, Name, Satz, (Tempo, Schoenheit, Festigkeit), Schichthoehe, feste Werte
RECIPES = [
    ("alltag", "Alltag", "Der ausgewogene Start für fast alles.", (.4, .4, .2), .20, {}),
    ("schnell", "Schneller Entwurf", "Passt es? In kurzer Zeit wissen.", (1, 0, 0), .28, {"lamina_slopes": "0"}),
    ("flott", "Flott und ordentlich", "Tempo, ohne dass man es sofort sieht.", (.75, .25, 0), .24, {}),
    ("schaustueck", "Schaustück", "Ruhige Flächen, unauffällige Naht.", (0, 1, 0), .16,
     {"seam_slope_type": "external", "seam_slope_conditional": "1", "slowdown_for_curled_perimeters": "1"}),
    ("miniatur", "Miniatur", "Feine Schichten für Gesichter und Falten.", (0, 1, 0), .08,
     {"wall_generator": "arachne", "support_type": "tree(auto)", "slowdown_for_curled_perimeters": "1"}),
    ("fein", "Feine Details", "Schrift, Logos und kleine Radien.", (.1, .9, 0), .12, {"wall_generator": "arachne"}),
    ("funktion", "Funktionsteil", "Halter, Haken, Werkzeug. Hält was aus.", (0, .15, .85), .20,
     {"sparse_infill_pattern": "gyroid"}),
    ("panzer", "Maximal belastbar", "Viel Wand, viel Material, wenig Eile.", (0, 0, 1), .24,
     {"sparse_infill_pattern": "gyroid", "wall_loops": "6", "sparse_infill_density": "45%"}),
    ("passgenau", "Passgenau", "Gewinde, Deckel und Steckverbindungen.", (0, .6, .4), .16, {"xy_hole_compensation": "0.05"}),
    ("vase", "Vase", "Eine einzige Spirale ohne Naht.", (.1, .9, 0), .20,
     {"spiral_mode": "1", "wall_loops": "1", "top_shell_layers": "0", "sparse_infill_density": "0%",
      "enable_support": "0", "detect_thin_wall": "0", "timelapse_type": "0", "lamina_slopes": "0"}),
    ("gross", "Großes Teil", "Breiter Rand gegen hochziehende Ecken.", (.5, .2, .3), .24,
     {"brim_type": "outer_only", "brim_width": "8", "initial_layer_speed": "30"}),
    ("leise", "Leise", "Sanfte Bewegungen für nachts nebenan.", (.1, .7, .2), .20, {"_quiet": "1"}),
    ("lithophanie", "Lithophanie", "Voll gefüllt, damit Licht das Bild macht.", (0, 1, 0), .12,
     {"sparse_infill_density": "100%", "wall_loops": "8", "lamina_slopes": "0"}),
    ("mehrfarbig", "Mehrfarbig", "Saubere Übergänge mit Reinigungsturm.", (.3, .6, .1), .20,
     {"enable_prime_tower": "1", "_printers": ["kobra-s1"]}),
]

QUIET = {"kobra-s1": {"outer_wall_speed": "80", "inner_wall_speed": "120", "sparse_infill_speed": "120",
                      "internal_solid_infill_speed": "120", "travel_speed": "180", "default_acceleration": "3000",
                      "travel_acceleration": "3000", "inner_wall_acceleration": "2500", "outer_wall_acceleration": "2000"},
         "prusa-mini": {"travel_speed": "150", "travel_acceleration": "1250", "default_acceleration": "1250",
                        "sparse_infill_acceleration": "1250", "internal_solid_infill_acceleration": "1250",
                        "inner_wall_acceleration": "1200", "outer_wall_acceleration": "1000"}}


def recipes(pid):
    out = []
    for rid, name, line, mix, layer, fixed in RECIPES:
        fixed = dict(fixed)
        if pid not in fixed.pop("_printers", [pid]):
            continue
        if fixed.pop("_quiet", None):
            fixed.update(QUIET[pid])
        out.append({"id": rid, "name": name, "line": line, "mix": list(mix), "layer": layer, "fixed": fixed})
    return out


def dump(name, obj):
    with open(os.path.join(OUT, name), "w", encoding="utf-8", newline="\n") as fh:
        json.dump(obj, fh, ensure_ascii=False, indent=1)
        fh.write("\n")


os.makedirs(OUT, exist_ok=True)
index = {"engine": ENGINE, "printers": []}
for pid, p in PRINTERS.items():
    fil = filaments(pid)
    vendor, pick = BASE_FILAMENT[pid]
    bases = {}
    for cls in CLASS[pid]:
        b = flat(vendor, "filament", pick(cls), "Lamina " + cls)
        for k in [k for k in b if k.startswith("adaptive_pressure_advance")]:
            del b[k]  # Kennlinien gelten nur fuer das gemessene Filament
        bases[cls] = b
    index["printers"].append({"id": pid, **p, "layers": [.08, .12, .16, .20, .24, .28]})
    dump(f"{pid}.machine.json", MACHINE[pid])
    dump(f"{pid}.process.json", {**PROCESS[pid], **COMMON})
    dump(f"{pid}.bases.json", bases)
    dump(f"{pid}.materials.json", fil)
    dump(f"{pid}.recipes.json", {"anchors": ANCHORS[pid], "recipes": recipes(pid)})
    lv = {k: sum(e["level"] == k for e in fil) for k in ("ok", "care", "no")}
    og = {k: sum(e["origin"] == k for e in fil) for k in ("stock", "sister", "derived")}
    print(pid, len(fil), "Materialien", lv, og, len(recipes(pid)), "Rezepte")
dump("index.json", index)
