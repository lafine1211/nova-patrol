#!/usr/bin/env python3
"""日本語化の道具。
  1. src/game.c から、翻訳が必要な文字列(T("...") と、表になっている文字列)を集める
  2. tools/lang_ja.py の翻訳と突き合わせ、抜け・余り・書式(%d など)の食い違いを調べる
  3. src/lang_ja.h(翻訳の表)と src/font_ja.h(使う文字だけの 8x8 フォント)を作る

使い方:
  make_lang.py --check                   検査だけ(フォントは要らない)。make test から呼ぶ
  make_lang.py --list                    翻訳の抜けを、そのまま貼れる形で出す
  make_lang.py <misaki_gothic.bdf>       検査して、src/lang_ja.h と src/font_ja.h を作る

フォントは美咲フォント(© Num Kadoma)。使用・複製・再配布・改変は、商用でも自由(無保証)。
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
LIT = r'"(?:[^"\\\n]|\\.)*"'
ARRAYS = ["MEDAL_NAME", "N", "TXT", "E", "EV_TEXT", "TUT_TEXT", "UP_NAME", "UP_DESC", "MN", "SET_NAME", "ITEMS", "lab_map", "lab_ev", "TAG"]


def unescape(lit):
    return lit[1:-1].replace('\\"', '"').replace("\\\\", "\\").replace("\\n", "\n")


def collect(src):
    keys = []
    for m in re.finditer(r'(?<![A-Za-z0-9_])T\((' + LIT + r')\)', src):
        keys.append(unescape(m.group(1)))
    for name in ARRAYS:
        for m in re.finditer(r'static const char \*(?:const )?' + name + r'\[[^\]]*\]\s*=\s*\{(.*?)\};', src, re.S):
            for lit in re.findall(LIT, m.group(1)):
                keys.append(unescape(lit))
    out = []
    for k in keys:
        if re.fullmatch(r'[a-z_0-9]+', k) or len(k) < 2:   # 音の名前、ランクの文字は、翻訳しない
            continue
        if k and k != "---" and re.search(r'[A-Za-z]', k) and k not in out:
            out.append(k)
    return out


def specs(s):
    return re.findall(r'%[-+ 0#]*\d*(?:\.\d+)?[a-zA-Z%]', s)


def load_ja():
    import lang_ja
    return lang_ja.JA


def main():
    args = sys.argv[1:]
    src = open(os.path.join(ROOT, "src", "game.c"), encoding="utf-8").read()
    keys = collect(src)
    ja = load_ja()
    missing = [k for k in keys if k not in ja]
    unused = [k for k in ja if k not in keys]
    bad = [k for k in keys if k in ja and specs(k) != specs(ja[k])]
    if "--list" in args:
        for k in missing:
            print("    %r: \"\"," % k)
        print("# 抜け %d 件" % len(missing), file=sys.stderr)
        return 0
    ok = True
    if missing:
        ok = False
        print("翻訳の抜け %d 件:" % len(missing))
        for k in missing[:20]:
            print("  ", repr(k))
    if bad:
        ok = False
        print("書式(%d など)の食い違い:")
        for k in bad:
            print("  ", repr(k), "->", repr(ja[k]))
    if unused:
        print("使われていない翻訳 %d 件(警告):" % len(unused))
        for k in unused[:10]:
            print("  ", repr(k))
    long_ = [k for k in keys if k in ja and '|' not in k and len(ja[k].encode('utf-8')) > 150]   # '|' で行を分ける看板は、入れ物にコピーしない   # 画面の文字列の入れ物は 160 バイト
    if long_:
        ok = False
        print('長すぎる翻訳(150 バイト超):', long_[:5])
    empty = [k for k in keys if k in ja and not ja[k].strip()]
    if empty:
        ok = False
        print("空の翻訳:", empty[:10])
    if not ok:
        print("NG")
        return 1
    expected = render_lang_header([(k, ja[k]) for k in keys])
    current = open(os.path.join(ROOT, "src", "lang_ja.h"), encoding="utf-8").read()
    if current != expected and not any(a.endswith(".bdf") for a in args):   # 作り直すときは、古くてよい
        print("src/lang_ja.h が古い。python3 tools/make_lang.py <misaki_gothic.bdf> で作り直す")
        print("NG")
        return 1
    print("lang check: ok (%d strings)" % len(keys))
    bdf = next((a for a in args if a.endswith(".bdf")), None)
    if not bdf:
        return 0
    # --- 表とフォントを作る ---
    pairs = [(k, ja[k]) for k in keys]
    chars = sorted({ord(c) for _, v in pairs for c in v if ord(c) >= 0x80} | {0x3000})
    glyphs = parse_bdf(bdf, set(chars))
    lack = [chr(c) for c in chars if c not in glyphs]
    if lack:
        print("美咲フォントにない文字:", "".join(lack))
        return 1
    with open(os.path.join(ROOT, "src", "lang_ja.h"), "w", encoding="utf-8") as f:
        f.write(render_lang_header(pairs))
    with open(os.path.join(ROOT, "src", "font_ja.h"), "w", encoding="utf-8") as f:
        f.write("/* tools/make_lang.py が作る。美咲フォント(© 2002-2021 Num Kadoma)の、使う文字だけ。ライセンスは assets/font/misaki-LICENSE.txt */\n")
        f.write("#define FJ_N %d\n" % len(chars))
        f.write("static const unsigned FJ_CP[%d] = {%s};\n" % (len(chars), ", ".join("0x%04X" % c for c in chars)))
        f.write("static const uint8_t FJ_BM[%d][8] = {\n" % len(chars))
        for c in chars:
            f.write("    {%s},   /* %s */\n" % (", ".join("0x%02X" % b for b in glyphs[c]), chr(c) if c != 0x3000 else "全角空白"))
        f.write("};\n")
    print("wrote src/lang_ja.h (%d), src/font_ja.h (%d chars)" % (len(pairs), len(chars)))
    return 0


def render_lang_header(pairs):
    out = ["/* tools/make_lang.py が作る。直接は編集しない(翻訳は tools/lang_ja.py) */\n", "static const Tr TR_JA[] = {\n"]
    for k, v in pairs:
        out.append("    {%s, %s},\n" % (cstr(k), cstr(v)))
    out.append("};\n#define TR_JA_N %d\n" % len(pairs))
    return "".join(out)


def cstr(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'


def parse_bdf(path, want):
    """BDF から、必要な文字の 8x8 ビットマップ(上から 8 行、左端が最上位ビット)を読む"""
    glyphs = {}
    ascent = 6
    cur = None
    bitmap = False
    for line in open(path, encoding="latin-1"):
        line = line.strip()
        if line.startswith("FONT_ASCENT"):
            ascent = int(line.split()[1])
        elif line.startswith("STARTCHAR"):
            cur = {"rows": []}
            bitmap = False
        elif line.startswith("ENCODING") and cur is not None:
            cur["cp"] = int(line.split()[1])
        elif line.startswith("BBX") and cur is not None:
            cur["w"], cur["h"], cur["xo"], cur["yo"] = (int(x) for x in line.split()[1:5])
        elif line == "BITMAP":
            bitmap = True
        elif line == "ENDCHAR":
            if cur and cur.get("cp") in want:
                rows = [0] * 8
                for k, hexrow in enumerate(cur["rows"]):
                    y = cur["yo"] + cur["h"] - 1 - k           # ベースラインからの高さ
                    r = ascent - 1 - y                          # 上から何行目か
                    bits = int(hexrow, 16)
                    nbytes = len(hexrow) // 2
                    bits <<= (8 - 8 * nbytes) if nbytes < 1 else 0
                    # 行は左詰めの 8 ビットに置く(xoff 分だけ右へ)
                    val = (bits >> (8 * (nbytes - 1))) if nbytes >= 1 else bits
                    val = (val >> cur["xo"]) & 0xFF
                    if 0 <= r < 8:
                        rows[r] |= val
                glyphs[cur["cp"]] = rows
            cur = None
            bitmap = False
        elif bitmap and cur is not None:
            cur["rows"].append(line)
    # 全角空白は空
    glyphs.setdefault(0x3000, [0] * 8)
    return glyphs


if __name__ == "__main__":
    sys.exit(main())
