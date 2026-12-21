# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the offline catalog from a focalnull-data sources/wikidata-details checkout.

Usage: python tools/import_catalog.py /path/to/sources/wikidata-details
The checked-in catalog needs no network access, account or build-time generator.
"""
from datetime import date as calendar_date
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def systems():
    result = {}
    for file in sorted((ROOT / "consoles").glob("*.json")):
        definition = json.loads(file.read_bytes())
        qid = definition.get("wikidata_platform", "")
        if definition["id"] != file.stem or not re.fullmatch(r"Q[1-9][0-9]*", qid):
            raise ValueError(f"{file}: configure wikidata_platform for the offline catalog")
        result[file.stem] = qid
    return result


def release(record, platform):
    # A precision of 9 means year only. Keep unknown months and days unknown.
    specific, general = [], []
    for date in record.get("release_dates", []):
        precision = date.get("precision", 0)
        if precision < 9 or date.get("rank") == "deprecated":
            continue
        raw = date.get("time", "").lstrip("+")
        if not re.match(r"^[1-9][0-9]{3}-", raw):
            continue
        platforms = (date.get("qualifiers") or {}).get("P400", [])
        value = raw[:10 if precision >= 11 else 7 if precision == 10 else 4]
        if platform in platforms or (not platforms and record.get("platforms") == [platform]):
            specific.append(value)
        elif not platforms:
            general.append(value)
    if not specific and not general:
        return {}
    date = min(specific or general)
    result = {"year": int(date[:4])}
    if not specific:
        result["first_release"] = True
    if len(date) > 4:
        result["release_date"] = date
    return result


def describe(entry):
    text = entry.get("description", "")
    if text and not re.fullmatch(r"(?:[0-9]{4} )?(?:video |computer )?game", text, re.I):
        return text
    genre = entry.get("genre", "").split(" · ")[0]
    developer = entry.get("developer")
    series = entry.get("series")
    subject = entry["title"]
    details = []
    if series and series != subject:
        details.append(f"{subject} belongs to the {series} series.")
    if genre:
        category = genre.lower()
        if category.endswith(" video game"):
            category = category[:-11] + " game"
        article = "an" if category[0] in "aeiou" else "a"
        if not category.endswith(("game", "shooter", "simulator", "platformer", "adventure")):
            article, category = "a", f"game in the {category} genre"
        maker = f" from {developer}" if developer else ""
        name = "It" if details else subject
        details.append(f"{name} is {article} {category}{maker}.")
    return " ".join(details) or text


def unique_fields(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"Duplicate catalog-notes.json key: {key}")
        result[key] = value
    return result


def main(source):
    platforms = systems()
    labels = json.loads((source / "labels.json").read_bytes())["items"]
    notes = json.loads((ROOT / "tools/catalog-notes.json").read_bytes(), object_pairs_hook=unique_fields)
    catalog = {system: {} for system in platforms}
    for file in sorted((source / "games").glob("*.json")):
        for record in json.loads(file.read_bytes()):
            names = record.get("labels", {})
            name = names.get("en") or names.get("mul")
            if not record.get("is_game") or not name:
                continue
            for system, platform in platforms.items():
                # A reviewed platform override can fill a missing platform statement.
                if platform not in record.get("platforms", []) and record["id"] not in notes.get(system, {}):
                    continue
                entry = {"title": name, **release(record, platform)}
                aliases = record.get("aliases", {}).get("en", [])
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
                for series in record.get("series", []):
                    label = labels.get(series, {})
                    if label.get("en") or label.get("mul"):
                        entry["series"] = label.get("en") or label["mul"]
                        break
                if record.get("description_en"):
                    entry["description"] = record["description_en"]
                catalog[system][record["id"]] = entry
    for system, overrides in notes.items():
        for qid, override in overrides.items():
            if override.get("exclude"):
                catalog[system].pop(qid, None)
                continue
            entry = catalog[system].setdefault(qid, {})
            for k, v in override.items():
                if k == "aliases":
                    entry[k] = sorted(set(entry.get(k, []) + v))
                else:
                    entry[k] = v
            if "year" in override:
                entry.pop("first_release", None)
                if "release_date" not in override:
                    entry.pop("release_date", None)
    # One record per line keeps catalog updates readable in version control.
    sections = []
    for system, records in catalog.items():
        for entry in records.values():
            if not entry.get("title"):
                raise ValueError(f"{system}: incomplete record {entry}")
            if "release_date" in entry:
                stamp = entry["release_date"]
                parsed = calendar_date.fromisoformat(stamp + "-01" if len(stamp) == 7 else stamp)
                if parsed.year != entry.get("year"):
                    raise ValueError(f"{system}: inconsistent release date for {entry['title']}")
            description = describe(entry)
            if description:
                entry["description"] = description
            entry.pop("series", None)
        rows = sorted(records.values(), key=lambda e: e["title"].casefold())
        sections.append(f'  "{system}": [\n' + ",\n".join(
            "    " + json.dumps(row, ensure_ascii=False) for row in rows) + "\n  ]")
        print(system, len(rows))
    output = ROOT / "assets/game-catalog.json"
    old = json.loads(output.read_bytes()) if output.exists() else {}
    for system, records in catalog.items():
        baseline = old.get(system, [])
        for field in ("year", "developer", "publisher", "genre", "players", "description"):
            before = sum(bool(row.get(field)) for row in baseline)
            after = sum(bool(row.get(field)) for row in records.values())
            if after * 100 < before * 95:
                raise ValueError(f"{system}: {field} coverage fell from {before} to {after}")
        minimum = max(1, len(baseline) * 95 // 100)
        if len(records) < minimum:
            raise ValueError(f"{system}: only {len(records)} records, expected >= {minimum}")
    pending = output.with_suffix(".json.tmp")
    pending.write_text("{\n" + ",\n".join(sections) + "\n}\n", encoding="utf-8", newline="\n")
    pending.replace(output)


if __name__ == "__main__":
    main(Path(sys.argv[1]))
