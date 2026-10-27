"""Flatten the reference's converted stock vault (private/stock/skater-collections.json)
into a tab-separated listing for the C++ anim_stock_collections check.

Usage: python -I export_collections_listing.py ASSET_ROOT OUT.tsv

One "#C class key parent field-count" record per collection, then one line
per own field: class, key, parent, field, type, kind,
payload, items. kind T = EA::Reflection::Text (payload = hex of the UTF-8
string), R = stored bytes (payload = the converter's data hex). items = the
array elements' hex, comma separated ("-" for a non-array field). The output
holds decoded game data: write it under research/private/ only.
"""
import json
import sys
from pathlib import Path


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    source = Path(sys.argv[1]) / "private" / "stock" / "skater-collections.json"
    data = json.loads(source.read_text(encoding="utf-8"))
    if data["version"] != 1:
        raise SystemExit(f"unsupported collections version {data['version']}")
    out = Path(sys.argv[2])
    out.parent.mkdir(parents=True, exist_ok=True)
    lines = 0
    with out.open("w", encoding="ascii", newline="\n") as f:
        for c in data["collections"]:
            # Collection record (also for collections without own fields).
            f.write("\t".join(["#C", c["class"], c["key"], c["parent"], str(len(c["fields"]))]) + "\n")
            for name, field in c["fields"].items():
                text = field["type"] == "EA::Reflection::Text" and field.get("array") is None
                payload = field["data"].encode("utf-8").hex().upper() if text else field["data"].replace(" ", "")
                array = field.get("array")
                items = ",".join(str(i).upper() for i in array.get("items", [])) if array else "-"
                f.write("\t".join([c["class"], c["key"], c["parent"], name, field["type"], "T" if text else "R",
                                   payload or "-", items or "-"]) + "\n")
                lines += 1
    print(f"{lines} fields from {len(data['collections'])} collections -> {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
