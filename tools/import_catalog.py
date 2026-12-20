# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the offline catalog from a focalnull-data sources/wikidata-details checkout.

Usage: python tools/import_catalog.py /path/to/sources/wikidata-details
The checked-in catalog needs no network access, account or build-time generator.
"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SYSTEMS = {
    "xbox": "Q132020", "dreamcast": "Q184198", "ps1": "Q10677",
    "saturn": "Q200912", "n64": "Q184839", "gamecube": "Q182172",
    "wii": "Q8079", "xbox360": "Q48263", "ps2": "Q10680", "ps3": "Q10683",
}


def release(record, platform):
    platform_years, general_years = [], []
    for date in record.get("release_dates", []):
        if date.get("precision", 0) < 9 or date.get("rank") == "deprecated":
            continue
        value = date.get("time", "").lstrip("+")[:4]
        if not value.isdigit():
            continue
        platforms = (date.get("qualifiers") or {}).get("P400", [])
        if platform in platforms:
            platform_years.append(int(value))
        elif not platforms:
            general_years.append(int(value))
    if platform_years:
        return {"year": min(platform_years)}
    if general_years:
        return {"year": min(general_years), "first_release": len(record["platforms"]) > 1}
    return {}


def main(source):
    labels = json.loads((source / "labels.json").read_bytes())["items"]
    notes = json.loads((ROOT / "tools/catalog-notes.json").read_bytes())
    catalog = {system: {} for system in SYSTEMS}
    files = sorted((source / "games").glob("*.json"))
    if len(files) != 1000:
        raise ValueError("Expected all 1000 Wikidata snapshot files")
    for file in files:
        for record in json.loads(file.read_bytes()):
            names = record.get("labels", {})
            name = names.get("en") or names.get("mul") or names.get("ja")
            if not record.get("is_game") or not name:
                continue
            for system, platform in SYSTEMS.items():
                if platform not in record.get("platforms", []):
                    continue
                entry = {"title": name, **release(record, platform)}
                aliases = record.get("aliases", {}).get("en", [])
                if names.get("ja") and names["ja"] != name and names["ja"] not in aliases:
                    aliases = aliases + [names["ja"]]
                if aliases:
                    entry["aliases"] = aliases
                for dest, key in (("developer", "developers"), ("publisher", "publishers"), ("genre", "genres")):
                    values = [labels.get(q, {}) for q in record.get(key, [])]
                    names_en = [v.get("en") or v.get("mul") for v in values]
                    text = " · ".join(n for n in dict.fromkeys(names_en) if n)
                    if text:
                        entry[dest] = text[0].upper() + text[1:] if dest == "genre" else text
                modes = set(record.get("game_modes", []))
                if modes == {"Q208850"}:
                    entry["players"] = "1"
                elif "Q6895044" in modes:
                    entry["players"] = "Single and multiplayer" if "Q208850" in modes else "Multiplayer"
                if record.get("description_en"):
                    entry["description"] = record["description_en"]
                catalog[system][record["id"]] = entry
    for system, overrides in notes.items():
        for qid, override in overrides.items():
            entry = catalog[system].setdefault(qid, {})
            for k, v in override.items():
                if k == "aliases":
                    entry[k] = sorted(set(entry.get(k, []) + v))
                else:
                    entry[k] = v
            if "year" in override:
                entry.pop("first_release", None)
    # One record per line keeps catalog updates readable in version control.
    sections = []
    for system, records in catalog.items():
        rows = sorted(records.values(), key=lambda e: e["title"].casefold())
        sections.append(f'  "{system}": [\n' + ",\n".join(
            "    " + json.dumps(row, ensure_ascii=False) for row in rows) + "\n  ]")
        print(system, len(rows))
    (ROOT / "assets/game-catalog.json").write_text("{\n" + ",\n".join(sections) + "\n}\n", encoding="utf-8")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
