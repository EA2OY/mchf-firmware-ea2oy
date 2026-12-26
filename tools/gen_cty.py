#!/usr/bin/env python3
"""
EA2OY fork - Generate compact C DXCC prefix lookup tables from AD1C cty.dat.

Usage:
    python tools/gen_cty.py [--input third_party/cty/cty.dat] [--outdir mchf-eclipse/drivers/digimodes/ftx]

Parses the official AD1C cty.dat file (skipping WAEDC-only '*' entities so all
340 DXCC entities are represented cleanly), applies lossless longest-prefix
pruning, buckets prefixes by initial character (0-9, A-Z) for fast binary
search, and generates ftx_cty.h and ftx_cty.c.
"""

import argparse
import os
import sys

BUCKETS = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"


def strip_overrides(tok: str) -> str:
    for sep in "([<{~":
        idx = tok.find(sep)
        if idx >= 0:
            tok = tok[:idx]
    return tok.strip().upper()


def parse_cty_dat(path: str):
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        text = f.read()

    records = [r.strip() for r in text.split(";") if r.strip()]
    entities = []      # list of (name, main_pfx)
    pfx_map = {}       # prefix -> ent_idx
    exact_map = {}     # exact call -> ent_idx
    ent_has_pfx = set()

    for rec in records:
        lines = rec.splitlines()
        if not lines:
            continue
        hdr = [x.strip() for x in lines[0].split(":")]
        if len(hdr) < 8:
            continue
        name = hdr[0]
        main_pfx = hdr[7]
        if main_pfx.startswith("*"):
            # WAEDC-only entity (e.g. *4U1V, *GM/s, *IT9, *TA1); skip for DXCC table
            continue

        ent_idx = len(entities)
        entities.append((name, main_pfx))

        body = "".join(lines[1:])
        for raw_tok in body.split(","):
            tok = raw_tok.strip()
            if not tok:
                continue
            is_exact = tok.startswith("=")
            if is_exact:
                tok = tok[1:]
            base = strip_overrides(tok)
            if not base or base == "VERSION":
                continue
            if is_exact:
                exact_map[base] = ent_idx
            else:
                if not base.isalnum():
                    raise ValueError(f"Unexpected non-alphanumeric prefix {base!r} in {name}")
                pfx_map[base] = ent_idx
                ent_has_pfx.add(ent_idx)

    # Lossless longest-prefix pruning
    kept = {}
    for pfx in sorted(pfx_map.keys(), key=lambda s: (len(s), s)):
        ent = pfx_map[pfx]
        parent_ent = None
        for l in range(len(pfx) - 1, 0, -1):
            sub = pfx[:l]
            if sub in kept:
                parent_ent = kept[sub]
                break
        if parent_ent != ent:
            kept[pfx] = ent

    # Self-verify equivalence on every raw prefix
    for pfx, ent in pfx_map.items():
        found = None
        for l in range(len(pfx), 0, -1):
            sub = pfx[:l]
            if sub in kept:
                found = kept[sub]
                break
        if found != ent:
            raise AssertionError(f"Pruning mismatch for {pfx}: got {found}, expected {ent}")

    # Keep exact calls only for prefixless DXCC entities (e.g. 4U1UN, 3D2CCC, BS7H, VK0EK)
    exact_list = sorted(
        (call, ent) for call, ent in exact_map.items() if ent not in ent_has_pfx
    )

    return entities, kept, exact_list


def c_escape(s: str) -> str:
    return s.replace("\\", "\\\\").replace('"', '\\"')


def format_byte_array_c(items, per_line=16):
    lines = []
    for i in range(0, len(items), per_line):
        lines.append("    " + ", ".join(str(x) for x in items[i:i + per_line]))
    return ",\n".join(lines)


def format_str_pool_c(s: str, width=76):
    if not s:
        return '    ""'
    lines = []
    for i in range(0, len(s), width):
        chunk = s[i:i + width]
        lines.append(f'    "{c_escape(chunk)}"')
    return "\n".join(lines)


def generate_files(input_path: str, outdir: str):
    entities, kept, exact_list = parse_cty_dat(input_path)

    # Bucket prefixes by first character
    buckets = {ch: [] for ch in BUCKETS}
    for pfx, ent in kept.items():
        buckets[pfx[0]].append((pfx[1:], ent))
    for ch in BUCKETS:
        buckets[ch].sort(key=lambda x: x[0])

    bucket_start = []
    pfx_str_parts = []
    pfx_off = [0]
    pfx_ent = []
    cur_off = 0
    max_pfx_len = max(len(p) for p in kept)

    for ch in BUCKETS:
        bucket_start.append(len(pfx_ent))
        for tail, ent in buckets[ch]:
            pfx_str_parts.append(tail)
            cur_off += len(tail)
            pfx_off.append(cur_off)
            pfx_ent.append(ent)
    bucket_start.append(len(pfx_ent))
    pfx_str = "".join(pfx_str_parts)

    # Exact calls pool (NUL-terminated)
    exact_str_parts = []
    exact_off = []
    exact_ent = []
    e_off = 0
    for call, ent in exact_list:
        exact_off.append(e_off)
        exact_ent.append(ent)
        exact_str_parts.append(call + "\0")
        e_off += len(call) + 1
    exact_str = "".join(exact_str_parts)

    # Entity code & name pools (NUL-terminated)
    code_str_parts = []
    code_off = []
    c_off = 0
    name_str_parts = []
    name_off = []
    n_off = 0
    for name, code in entities:
        code_off.append(c_off)
        code_str_parts.append(code + "\0")
        c_off += len(code) + 1
        name_off.append(n_off)
        name_str_parts.append(name + "\0")
        n_off += len(name) + 1
    code_str = "".join(code_str_parts)
    name_str = "".join(name_str_parts)

    assert len(pfx_str) < 65536
    assert len(entities) < 65536

    flash_bytes = (
        len(bucket_start) * 2
        + len(pfx_str)
        + len(pfx_off) * 2
        + len(pfx_ent) * 2
        + len(exact_str)
        + len(exact_off) * 2
        + len(exact_ent) * 2
        + len(code_str)
        + len(code_off) * 2
        + len(name_str)
        + len(name_off) * 2
    )

    os.makedirs(outdir, exist_ok=True)
    h_path = os.path.join(outdir, "ftx_cty.h")
    c_path = os.path.join(outdir, "ftx_cty.c")

    h_content = """/* GENERATED by tools/gen_cty.py from third_party/cty/cty.dat - do not edit. GPLv3. */
#ifndef FTX_CTY_H
#define FTX_CTY_H

#include <stdbool.h>
#include <stddef.h>

/* Looks up the short DXCC primary prefix (e.g. "EA", "DL", "K", "JA") for callsign.
 * Handles <CALL> wrappers, portable prefixes (EA8/DL1ABC), and suffixes (/P, /M, /EA8).
 * Writes a NUL-terminated string to code_out (at most max bytes).
 * Returns true if a DXCC entity matched, false otherwise (code_out set to ""). */
bool Ftx_LookupCountry(const char* callsign, char* code_out, size_t max);

/* Same lookup, writing the full DXCC entity name (e.g. "Spain", "United States"). */
bool Ftx_LookupCountryName(const char* callsign, char* name_out, size_t max);

/* Number of the DXCC entity (0..Ftx_CountryCount()-1), -1 if there is none. Same lookup. */
int Ftx_LookupEntity(const char* callsign);

/* Returns the number of DXCC entities in the compiled table. */
uint16_t Ftx_CountryCount(void);

#endif
"""
    # Include <stdint.h> in ftx_cty.h for uint16_t
    h_content = h_content.replace("#include <stddef.h>\n", "#include <stddef.h>\n#include <stdint.h>\n")

    # Format pools with 3-digit octal \000 so following digits ('0'..'7') never merge into the escape
    exact_str_escaped = exact_str.replace("\0", "\\000")
    code_str_escaped = code_str.replace("\0", "\\000")
    name_str_escaped = name_str.replace("\0", "\\000")

    def format_escaped_pool(esc_s: str, width=72):
        # Split on \\000 boundaries so we never split inside an escape sequence
        tokens = esc_s.split("\\000")
        lines = []
        cur = ""
        for i, tok in enumerate(tokens):
            piece = c_escape(tok) + ("\\000" if i < len(tokens) - 1 else "")
            if not piece:
                continue
            if len(cur) + len(piece) > width and cur:
                lines.append(f'    "{cur}"')
                cur = piece
            else:
                cur += piece
        if cur:
            lines.append(f'    "{cur}"')
        return "\n".join(lines) if lines else '    ""'

    c_content = f"""/* GENERATED by tools/gen_cty.py from third_party/cty/cty.dat - do not edit. GPLv3.
 * Entities: {len(entities)}, Pruned prefixes: {len(pfx_ent)}, Exact overrides: {len(exact_ent)}, Table bytes: ~{flash_bytes}. */
#include "ftx_cty.h"
#include <string.h>

#define CTY_ENT_COUNT    {len(entities)}u
#define CTY_PFX_COUNT    {len(pfx_ent)}u
#define CTY_EXACT_COUNT  {len(exact_ent)}u
#define CTY_MAX_PFX_LEN  {max_pfx_len}u

static const uint16_t cty_bucket_start[37] = {{
{format_byte_array_c(bucket_start, 16)}
}};

static const char cty_pfx_str[] =
{format_str_pool_c(pfx_str)};

static const uint16_t cty_pfx_off[CTY_PFX_COUNT + 1u] = {{
{format_byte_array_c(pfx_off, 16)}
}};

static const uint16_t cty_pfx_ent[CTY_PFX_COUNT] = {{
{format_byte_array_c(pfx_ent, 16)}
}};

static const char cty_exact_str[] =
{format_escaped_pool(exact_str_escaped)};

static const uint16_t cty_exact_off[CTY_EXACT_COUNT] = {{
{format_byte_array_c(exact_off, 16)}
}};

static const uint16_t cty_exact_ent[CTY_EXACT_COUNT] = {{
{format_byte_array_c(exact_ent, 16)}
}};

static const char cty_code_str[] =
{format_escaped_pool(code_str_escaped)};

static const uint16_t cty_code_off[CTY_ENT_COUNT] = {{
{format_byte_array_c(code_off, 16)}
}};

static const char cty_name_str[] =
{format_escaped_pool(name_str_escaped)};

static const uint16_t cty_name_off[CTY_ENT_COUNT] = {{
{format_byte_array_c(name_off, 16)}
}};

static char up_char(char c)
{{
    return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
}}

static int bucket_index(char c)
{{
    if (c >= '0' && c <= '9') {{
        return (int)(c - '0');
    }}
    if (c >= 'A' && c <= 'Z') {{
        return 10 + (int)(c - 'A');
    }}
    return -1;
}}

static int cmp_pfx_entry(const char* tail, size_t tail_len, uint16_t idx)
{{
    const char* s = cty_pfx_str + cty_pfx_off[idx];
    size_t slen = (size_t)(cty_pfx_off[idx + 1u] - cty_pfx_off[idx]);
    size_t min_len = (tail_len < slen) ? tail_len : slen;
    for (size_t i = 0; i < min_len; i++) {{
        if (tail[i] != s[i]) {{
            return ((unsigned char)tail[i] < (unsigned char)s[i]) ? -1 : 1;
        }}
    }}
    if (tail_len == slen) {{
        return 0;
    }}
    return (tail_len < slen) ? -1 : 1;
}}

static int lookup_exact(const char* call)
{{
    int lo = 0;
    int hi = (int)CTY_EXACT_COUNT - 1;
    while (lo <= hi) {{
        int mid = lo + (hi - lo) / 2;
        int cmp = strcmp(call, cty_exact_str + cty_exact_off[mid]);
        if (cmp == 0) {{
            return (int)cty_exact_ent[mid];
        }}
        if (cmp < 0) {{
            hi = mid - 1;
        }} else {{
            lo = mid + 1;
        }}
    }}
    return -1;
}}

static int lookup_prefix(const char* s)
{{
    size_t len = strlen(s);
    if (len == 0u) {{
        return -1;
    }}
    int b = bucket_index(s[0]);
    if (b < 0) {{
        return -1;
    }}
    uint16_t b_lo = cty_bucket_start[b];
    uint16_t b_hi = cty_bucket_start[b + 1];
    if (b_lo >= b_hi) {{
        return -1;
    }}

    size_t max_l = (len < CTY_MAX_PFX_LEN) ? len : CTY_MAX_PFX_LEN;
    const char* tail = s + 1;
    for (size_t l = max_l; l >= 1u; l--) {{
        size_t tlen = l - 1u;
        int lo = (int)b_lo;
        int hi = (int)b_hi - 1;
        while (lo <= hi) {{
            int mid = lo + (hi - lo) / 2;
            int cmp = cmp_pfx_entry(tail, tlen, (uint16_t)mid);
            if (cmp == 0) {{
                return (int)cty_pfx_ent[mid];
            }}
            if (cmp < 0) {{
                hi = mid - 1;
            }} else {{
                lo = mid + 1;
            }}
        }}
    }}
    return -1;
}}

static bool is_non_dxcc_suffix(const char* s)
{{
    static const char* const suffixes[] = {{
        "P", "M", "MM", "AM", "QRP", "R", "B", "A", "LH", "FF", "J", "T",
        "AG", "AE", "KT"
    }};
    if (!s || !s[0]) {{
        return true;
    }}
    if (s[1] == '\\0' && s[0] >= '0' && s[0] <= '9') {{
        return true;
    }}
    for (size_t i = 0; i < sizeof(suffixes) / sizeof(suffixes[0]); i++) {{
        if (strcmp(s, suffixes[i]) == 0) {{
            return true;
        }}
    }}
    return false;
}}

static int normalize_call(const char* in, char* out, size_t out_cap)
{{
    if (!in || out_cap == 0u) {{
        return -1;
    }}
    while (*in == ' ' || *in == '\\t') {{
        in++;
    }}
    if (*in == '<') {{
        in++;
    }}
    size_t n = 0u;
    while (*in && *in != ' ' && *in != '\\t' && *in != '>' && *in != '\\r' && *in != '\\n') {{
        char c = up_char(*in++);
        bool ok = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/';
        if (!ok || n + 1u >= out_cap) {{
            if (c == '.') {{
                /* e.g. "<...>" unknown hashed callsign */
                return -1;
            }}
            return -1;
        }}
        out[n++] = c;
    }}
    out[n] = '\\0';
    return (n >= 2u) ? (int)n : -1;
}}

static int lookup_entity(const char* callsign)
{{
    char buf[24];
    if (normalize_call(callsign, buf, sizeof(buf)) < 0) {{
        return -1;
    }}

    int ent = lookup_exact(buf);
    if (ent >= 0) {{
        return ent;
    }}

    /* Split on '/' (at most 3 parts) */
    char* seg[3];
    int nseg = 0;
    char* p = buf;
    seg[nseg++] = p;
    while (*p) {{
        if (*p == '/') {{
            *p = '\\0';
            if (nseg < 3) {{
                seg[nseg++] = p + 1;
            }}
        }}
        p++;
    }}

    if (nseg == 1) {{
        return lookup_prefix(seg[0]);
    }}

    if (nseg == 3 && is_non_dxcc_suffix(seg[2])) {{
        nseg = 2;
    }}

    if (nseg >= 2) {{
        if (is_non_dxcc_suffix(seg[1])) {{
            return lookup_prefix(seg[0]);
        }}
        size_t l0 = strlen(seg[0]);
        size_t l1 = strlen(seg[1]);
        if (l0 < l1) {{
            ent = lookup_prefix(seg[0]);
            if (ent >= 0) {{
                return ent;
            }}
            return lookup_prefix(seg[1]);
        }}
        if (l1 <= 4u) {{
            ent = lookup_prefix(seg[1]);
            if (ent >= 0) {{
                return ent;
            }}
        }}
        return lookup_prefix(seg[0]);
    }}

    return -1;
}}

static void copy_str(char* dst, size_t max, const char* src)
{{
    if (!dst || max == 0u) {{
        return;
    }}
    if (!src) {{
        dst[0] = '\\0';
        return;
    }}
    size_t n = strlen(src);
    if (n >= max) {{
        n = max - 1u;
    }}
    memcpy(dst, src, n);
    dst[n] = '\\0';
}}

bool Ftx_LookupCountry(const char* callsign, char* code_out, size_t max)
{{
    int ent = lookup_entity(callsign);
    if (ent < 0) {{
        copy_str(code_out, max, "");
        return false;
    }}
    copy_str(code_out, max, cty_code_str + cty_code_off[ent]);
    return true;
}}

bool Ftx_LookupCountryName(const char* callsign, char* name_out, size_t max)
{{
    int ent = lookup_entity(callsign);
    if (ent < 0) {{
        copy_str(name_out, max, "");
        return false;
    }}
    copy_str(name_out, max, cty_name_str + cty_name_off[ent]);
    return true;
}}

int Ftx_LookupEntity(const char* callsign)
{{
    return lookup_entity(callsign);
}}

uint16_t Ftx_CountryCount(void)
{{
    return CTY_ENT_COUNT;
}}
"""

    with open(h_path, "w", encoding="utf-8", newline="\n") as f:
        f.write(h_content)
    with open(c_path, "w", encoding="utf-8", newline="\n") as f:
        f.write(c_content)

    print(
        f"Generated {h_path} and {c_path}: "
        f"{len(entities)} entities, {len(pfx_ent)} pruned prefixes, "
        f"{len(exact_ent)} exact overrides, {flash_bytes} table bytes"
    )


def main():
    ap = argparse.ArgumentParser(description="Generate compact C DXCC prefix table from AD1C cty.dat")
    ap.add_argument("--input", default="third_party/cty/cty.dat")
    ap.add_argument("--outdir", default="mchf-eclipse/drivers/digimodes/ftx")
    args = ap.parse_args()
    generate_files(args.input, args.outdir)


if __name__ == "__main__":
    main()
