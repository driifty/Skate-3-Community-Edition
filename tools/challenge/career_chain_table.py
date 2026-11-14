# SPDX-License-Identifier: GPL-3.0-only
"""Rewrites the generated challenge list of research/CAREER_CHAIN.md from a sweep of the game-side challenge flow.

    skate3_challenge_bridge_check "<game data folder>" --all --tsv > sweep.tsv
    python -B tools/challenge/career_chain_table.py sweep.tsv [research/CAREER_CHAIN.md]

The sweep (tools/deck_viewer/challenge_bridge_check.cpp) runs every challenge of the run-time catalogue through the deck
viewer's MissionHost + ChallengeBridge without the renderer: sign up (or a direct start), the retail state graph, the owned
objectives completed by force, the end dialog answered with Continue. Its rows are tab separated: id, family, district,
vault (the `challenges` record's vault: the base bank or a DLC pack's), graph, outcome, end state, frames, script errors.
Nothing from the game's data is written: ids, families and vault names only.
"""
import sys
from collections import OrderedDict

BEGIN = "<!-- BEGIN GENERATED CHALLENGE LIST (tools/challenge/career_chain_table.py) -->"
END = "<!-- END GENERATED CHALLENGE LIST -->"

PACKS = OrderedDict([
    ("challengebanks/main", "Base game"),
    ("dlc_mmcn", "Maloof Money Cup 2010 NYC"),
    ("dlc_dwgh", "Danny Way's Hawaiian Dream"),
    ("dlc_player1", "After Dark"),
    ("dlc_play", "San Van Party Pack"),
    ("dlc_creator", "Skate.Create Upgrade Pack"),
])


def pack_of(vault):
    for key, name in PACKS.items():
        if vault.endswith(key):
            return name
    return vault or "(no challenges record)"


def status_of(outcome, state, errors):
    direct = outcome.endswith("(no sign-up poster)")
    base = outcome.replace(" (no sign-up poster)", "")
    if base in ("owned", "killed"):
        text = "retail graph runs start to finish (objectives forced)"
    elif base == "running":
        text = "retail graph stops in `%s`: the game does not send what it waits for yet" % state
    elif base == "abandoned":
        text = "retail graph ends Abandoned"
    elif base == "no graph":
        text = "no state graph started"
    else:
        text = base
    if direct:
        text += "; no walk-up sign-up in the host (started directly)"
    if errors not in ("", "0"):
        text += "; %s script error(s)" % errors
    return text


def main():
    sweep = sys.argv[1]
    doc = sys.argv[2] if len(sys.argv) > 2 else "research/CAREER_CHAIN.md"
    rows = []
    summary = ""
    with open(sweep, encoding="utf-8-sig") as handle:
        for line in handle:
            line = line.rstrip("\r\n")
            if line.startswith("CHALLENGE_BRIDGE sweep:"):
                summary = line
                continue
            cells = line.split("\t")
            if len(cells) >= 9:
                rows.append(cells[:9])
    groups = OrderedDict()
    for name in PACKS.values():
        groups[name] = OrderedDict()
    for cells in rows:
        ident, family, district, vault, graph, outcome, state, _frames, errors = cells
        groups.setdefault(pack_of(vault), OrderedDict()).setdefault(family, []).append((ident, district, graph, status_of(outcome, state, errors)))
    out = [BEGIN, "", "## Every challenge (generated)", ""]
    out.append("Source of every row: the `challenges` record of that name in the vault of its group (db.big `data/db/challengebanks/main`, or the")
    out.append("pack's own bank), its `StateGraph` (column Graph: `data/db/challenge_stategraph/<graph>`), read at run time. Status = the outcome of")
    out.append("`skate3_challenge_bridge_check <data> --all` (the game-side flow without the renderer; objectives completed by force), i.e. how far")
    out.append("the retail graph gets with what the game answers today. Test = that sweep for every row; `<id> --expect owned` for one.")
    out.append("")
    if summary:
        out.append("Last sweep: `%s`" % summary)
        out.append("")
    for pack, families in groups.items():
        count = sum(len(v) for v in families.values())
        if not count:
            continue
        out.append("### %s (%d)" % (pack, count))
        out.append("")
        out.append("| Challenge | Family | District | Graph | Status |")
        out.append("|---|---|---|---|---|")
        for family, items in families.items():
            for ident, district, graph, status in items:
                out.append("| `%s` | %s | %s | %s | %s |" % (ident, family, district, graph or "-", status))
        out.append("")
    out.append(END)
    block = "\n".join(out) + "\n"
    with open(doc, encoding="utf-8", newline="") as handle:
        text = handle.read()
    newline = "\r\n" if "\r\n" in text else "\n"
    block = block.replace("\n", newline)
    if BEGIN in text and END in text:
        head = text[: text.index(BEGIN)]
        tail = text[text.index(END) + len(END):].lstrip("\r\n")
        text = head + block + tail
    else:
        text = text.rstrip("\r\n") + newline + newline + block
    with open(doc, "w", encoding="utf-8", newline="") as handle:
        handle.write(text)
    print("career_chain_table: %d challenges in %d groups -> %s" % (len(rows), sum(1 for g in groups.values() if g), doc))


if __name__ == "__main__":
    main()
