"""mua-nx gold: move Renut's device offsets from the base disc's XDK 2.0.3424 layout to the Gold Edition's 2.0.4929.

Every `mua-nx: A->B (basis)` tag in app/src names a device offset B of the base port. This script maps B to Gold by the
zones and hand-read fields in docs/gold-device-layout.md (votes: tools/d3d_field_votes.py over out/gmap2's 1,337 Direct3D
pairs; hand: the paired functions' instructions read side by side), replaces B in the line's code with the Gold value
and appends `gold: B->G (basis)`. Offsets in Renut's own tail (past the game's device) move with kDevicePrivateTail.
Lines whose B is unchanged in Gold are left alone. --dry-run prints the changes and writes nothing.
usage: python -I tools/gold_device_remap.py app/src [--dry-run]
"""
import os
import re
import sys

BASE_TAIL, GOLD_TAIL = 0x5000, 0x5680  # the first byte past each game's own device (Direct3D_CreateDevice: li r3,size)

# Hand-read fields and the head of the device (docs/gold-device-layout.md, "Hand").
EXACT = {
    0x28: (0x30, "hand: BeginVertices 82674158"),  # m_pRing (the second predicated mask is back at 0x28)
    0x2C: (0x34, "hand"),  # m_pRingLimit
    0x30: (0x38, "hand"),  # m_pRingGuarantee
    0x34: (0x3C, "hand"),  # m_ReferenceCount
    0x38: (0x40, "hand: InitializeApiState 8248C420, 100 render states"),  # SetRenderStateCall
    0x1BC: (0x1D0, "hand: InitializeApiState"),  # SetSamplerStateCall
    0x20C: (0x220, "hand: InitializeApiState"),  # GetRenderStateCall
    0x390: (0x3B0, "hand: InitializeApiState"),  # GetSamplerStateCall
    0x2A28: (0x2A28, "hand"),
    0x2D10: (0x2DA4, "hand: SetVertexDeclaration 8248F378"),
    0x2D18: (0x2DA8, "hand"),
    0x2F9C: (0x3024, "hand: SetStreamSource 82487220"),
    0x2FF0: (0x3078, "hand: SetTexture 8248A0A0"),
    0x3058: (0x30E0, "hand: SetViewport 824876F8"),
    0x3070: (0x30FC, "hand: SetScissorRect 82487120"),
    0x31AC: (0x3238, "hand: BeginTiling 824A15E8"),
    0x33D0: (0x34B0, "hand: Swap 82498340"),
    0x4FC0: (0x5678, "hand: Direct3D_CreateDevice 82484A90"),
    # The second predicated pending mask is the game's own again (Resolve 824A2CB8 ld r11,40(r31)), not Renut's tail.
    0x5008: (0x28, "hand: Resolve 824A2CB8, the game's own field again"),
    # The private render state the setters store: 0x2D38-0x2DF8 -> 0x2DC0-0x2E80 (+136); the range starts 0x2CEC+136.
    0x2CEC: (0x2D74, "hand: the setters' stores 0x2DC0-0x2E80"),
    # Global data (out/gmap2/data_map.json, each checked by its bytes or its reader).
    0x82891FA0: (0x828C2D68, "hand: InitializeApiState 8248C420, 100 records"),
    0x82892430: (0x828C3218, "hand: InitializeApiState"),
    0x82892520: (0x828C3308, "rule: the qword after the sampler table, 00020000 13414000"),
    0x82049ED8: (0x82048E38, "data map 7 votes, its 128 bytes equal"),
    0x82049E60: (0x82048DC0, "0x78 before the format table as in the base; {0, 0, 0xFFFF, 0xFFFF, 0.0, 1.0}"),
    0x8204B088: (0x8204A1C0, "data map, bytes equal"),
    0x820005B0: (0x820005BC, "data map 10 votes; the import table +0xC here"),
    0x82BC13D8: (0x82BF4788, "hand: XPhysicalAlloc 8247F790"),
    0x82BC13E4: (0x82BF4794, "data map 3 votes, +0xC from the flag as in the base"),
}

# Zones: [lo, hi) of base offsets and their delta, from the votes and the hand-read functions.
ZONES = [
    (0x0400, 0x2A2C, 0, "rule"),
    (0x2A2C, 0x2A80, 4, "zone"),
    (0x2D14, 0x2D38, 144, "zone"),
    (0x2D38, 0x3070, 136, "zone"),
    (0x3070, 0x3260, 140, "zone"),
    (0x3260, 0x32A4, 144, "zone"),
    (0x32B4, 0x3454, 224, "zone"),
    (0x345C, 0x3514, 1268, "zone"),
    (0x3B24, 0x3B34, 1424, "zone"),
    (0x4DF4, 0x4E0C, 1424, "zone"),
    (0x4E10, 0x4E20, 1420, "zone"),
    (0x4E24, 0x4E80, 1416, "zone"),
]


def gold(b):
    if b in EXACT:
        return EXACT[b]
    if BASE_TAIL <= b < BASE_TAIL + 0x1000:
        return b - BASE_TAIL + GOLD_TAIL, "priv"
    for lo, hi, d, why in ZONES:
        if lo <= b < hi:
            return b + d, why
    return None, "UNMAPPED"


PAIR = re.compile(r"(?<![0-9A-Za-z_])((?:0x)?[0-9A-Fa-f]+)->((?:0x)?[0-9A-Fa-f]+)(?![0-9A-Za-z_])")


def mua_pairs(line):
    """Every A->B pair in the line's `mua-nx:` comment (up to the next `//`)."""
    at = line.find("mua-nx:")
    if at < 0:
        return []
    end = line.find("//", at)
    seg = line[at:end if end >= 0 else len(line)]
    return [m[2] for m in PAIR.finditer(seg)]


def fmt(v, like):
    if like.lower().startswith("0x"):
        digits = len(like) - 2
        return "0x%0*X" % (digits, v)
    return str(v)


def main():
    src = sys.argv[1]
    dry = "--dry-run" in sys.argv
    unmapped, changed = [], 0
    for root, _, files in os.walk(src):
        for f in files:
            if not f.endswith((".h", ".cpp")):
                continue
            path = os.path.join(root, f)
            text = open(path, encoding="utf-8", newline="").read()
            eol = "\r\n" if "\r\n" in text else "\n"  # keep the file's own line endings
            lines = text.replace("\r\n", "\n").split("\n")
            dirty = False
            for i, line in enumerate(lines):
                tags = list(dict.fromkeys(mua_pairs(line)))
                if not tags:
                    continue
                cut = line.find("//")
                code, comment = line[:cut], line[cut:]
                notes = []
                swap = {}
                for new in tags:
                    b = int(new, 16) if new.lower().startswith("0x") else int(new)
                    if b < 0x28:
                        continue  # not a device offset (field-relative)
                    g, why = gold(b)
                    if g is None:
                        unmapped.append("%s:%d %s" % (os.path.relpath(path, src), i + 1, new))
                        continue
                    if g == b:
                        continue
                    pat = re.compile(r"(?<![0-9A-Za-z_])" + re.escape(new) + r"(?![0-9A-Za-z_])")
                    if not pat.search(code):
                        unmapped.append("%s:%d %s (value not in the code part)" % (os.path.relpath(path, src), i + 1, new))
                        continue
                    swap[new] = fmt(g, new)
                    notes.append("%s->%s (%s)" % (new, fmt(g, new), why))
                if swap:  # all at once, so a Gold value equal to another base value on the line is not moved twice
                    alt = re.compile(r"(?<![0-9A-Za-z_])(" + "|".join(map(re.escape, swap)) + r")(?![0-9A-Za-z_])")
                    code = alt.sub(lambda m: swap[m[1]], code)
                if notes:
                    lines[i] = code + comment + "  // gold: " + ", ".join(notes)
                    dirty = True
                    changed += 1
                    if dry:
                        print("%s:%d\n  - %s\n  + %s" % (os.path.relpath(path, src), i + 1, line.strip()[:150],
                                                       lines[i].strip()[:150]))
            if dirty and not dry:
                open(path, "w", encoding="utf-8", newline="").write(eol.join(lines))
    print("lines changed: %d" % changed)
    for u in unmapped:
        print("UNMAPPED " + u)


main()
