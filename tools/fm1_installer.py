#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""fm1-base's web installer for one Doodads release: tools/fm1_installer.py BASE APP PACKAGE.fwsc VERSION OUT_DIR.
The page is web/install.html with the script of fm1-base's web/installer.html, put together as its tools/make_site.py does.
The offer to replace the bootloader is left out: Doodads does not need it. Some of the script's words are changed (WORDS), and
the licences of everything in the package go beside the page."""
import base64, hashlib, html as esc, json, re, shutil, sys
from pathlib import Path
base, app, pkg, version, out = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3]), sys.argv[4], Path(sys.argv[5])
sys.path.insert(0, str(base.resolve() / "tools"))
from make_site import product_of, read_conf, strip_module  # noqa: E402
import look  # noqa: E402

conf = read_conf(app / "fm1.toml")
raw = pkg.read_bytes()
product = product_of(raw)
if not re.fullmatch(re.escape(conf["id_prefix"]) + r"\d{6}", product) or b"FELUCCA-LOADER-1" not in raw:
    sys.exit(f"{pkg}: not a release of Doodads ({product})")
web, here = base / "web", Path(__file__).resolve().parents[1]
release = f"{conf['repo']}/releases/tag/v{version}"
for d in ("install", "firmware"):
    shutil.rmtree(out / d, ignore_errors=True)
    (out / d).mkdir(parents=True)

# fm1-base's words that are not true of Doodads: it has no backup tool. The page is in English and Japanese
WORDS = [
    ('If the FM-1 no longer starts, a Mac can put the stock firmware back:',
     'If the FM-1 no longer starts, a Mac or Linux computer can put M-VAVE\'s firmware back:'),
    ('Mac から標準ファームウェアに戻せます:', 'Mac または Linux から標準ファームウェアに戻せます:'),
    ('bakh: "Back up first.", confirmbak: "Installing can lose what {{NAME}} has saved."',
     'bakh: "Save your work first.", confirmbak: "Installing replaces the firmware on your FM-1. Anything saved in that firmware may be lost. Songs already made in {{NAME}} are kept when you update it, but there is no way to copy them off the FM-1 yet."'),
    ('bakok: "I\'ve backed up, or have nothing to keep."', 'bakok: "I\'ve saved my work, or have nothing to keep."'),
    ('confirmbak: "書き込みで {{NAME}} に保存したものが消えることがあります。"',
     'confirmbak: "書き込むと、今のファームウェアは置き換えられ、そこに保存したものは消えることがあります。{{NAME}} の更新では曲は残りますが、曲を FM-1 から取り出す方法はまだありません。"'),
    ('Copy what appears and send it, with what you were doing at the time.',
     'Copy what appears and post it at the address below, with what you were doing at the time.'),
    ('表示された内容をコピーして、何をしていたかと一緒に送ってください。', '表示された内容をコピーして、何をしていたかと一緒に下のページに投稿してください。'),
    ('    back: "To go back to the official firmware, use \\"Back to the stock firmware\\" below, or M-VAVE\'s own updater, M-UPGRADE (Downloads → PC Software → M-UPGRADE). M-UPGRADE 3.11 finds the version on this page, not older ones (it says \\"A USB MIDI device is present but did not answer\\"): use the button below for those."',
     '    back: "You can also use M-VAVE\'s own updater, M-UPGRADE (Downloads → PC Software → M-UPGRADE). M-UPGRADE 3.11 should find Doodads."'),
    ('    back: "公式ファームウェアに戻すには、このページ下の「純正ファームウェアに戻す」か、M-VAVE 公式のアップデーター M-UPGRADE（Downloads → PC Software → M-UPGRADE）を使います。M-UPGRADE 3.11 はこのページのバージョンを見つけますが、それより古いバージョンは見つけられません（「A USB MIDI device is present but did not answer」と表示されます）。その場合はこのページ下のボタンを使ってください。"',
     '    back: "M-VAVE の更新ソフト M-UPGRADE（Downloads → PC Software → M-UPGRADE）でも戻せます。M-UPGRADE 3.11 なら Doodads を見つけられるはずです。"'),
    ('bakh: "先にバックアップを。"', 'bakh: "先にデータの保存を。"'),
    ('bakok: "バックアップを取った（または残したいものはない）"', 'bakok: "保存した（または残したいものはない）"'),
    ('manual: "Back to {{NAME}}"', 'manual: "Play it in your browser"'),
    ('  en: {\n', f"""  en: {{
    heroline: "Write whole songs\\non your FM-1.", goh: "Install it.", testh: "This is a test version.",
    testwhy: "Version {version} has been tried on one FM-1, which was running the H1 firmware before. Nobody has tried installing it over M-VAVE's own firmware yet.",
"""),
    ('  ja: {\n', f"""  ja: {{
    heroline: "FM-1 で曲をまるごと作ろう。", goh: "インストール", testh: "これはテスト版です。",
    testwhy: "バージョン {version} は、H1 ファームウェアが入っていた 1 台の FM-1 でのみ試しています。M-VAVE の標準ファームウェアの上に書き込んだ人は、まだいません。",
"""),
]
# what the package holds: (file here, its name on the site, what it covers)
LICENCES = [
    (here / "LICENSE", "GPL-3.0.txt", "Doodads as a whole, and LOOM-8's 303 and 909 code"),
    (here / "vendor/loom/LICENSE", "MPL-2.0.txt", "most of LOOM-8's sound code, fm1-base and felucca-bsp"),
    (here / "vendor/loom/LICENSING.md", "LOOM-8.txt", "where each part of LOOM-8 comes from, with the MIT licences and their copyright notices"),
    (base / "LICENSES/Apache-2.0.txt", "Apache-2.0.txt", "uboot.boot, cfg_tool.bin and eq_cfg_hw.bin, unchanged, from the AC79 SDK by Zhuhai Jieli Technology"),
    (here / "vendor/terminus/Terminus-LICENSE.txt", "Terminus-OFL.txt", "the font on the screen and on these pages, Terminus by Dimitar Toshkov Zhekov"),
    (base / "LICENSING.md", "fm1-base.txt", "where each part of fm1-base comes from"),
    (base / "NOTICE", "fm1-base-NOTICE.txt", "fm1-base's notices"),
    (base / "bsp/NOTICE", "felucca-bsp-NOTICE.txt", "felucca-bsp's notices"),
]
lic = out / "firmware" / "licences"
lic.mkdir()
for src, name, _ in LICENCES:
    shutil.copyfile(src, lic / name)
items = "\n".join(f'<dt><a href="{n}">{n}</a></dt><dd>{esc.escape(w)}.</dd>' for _, n, w in LICENCES)
def fill(name, **parts):
    page = (here / "web" / name).read_text(encoding="utf-8")
    for key, val in {"LOOK": look.css(), "VERSION": version, "RELEASE": release, **parts}.items():
        page = page.replace(f"@@{key}@@", val)
    return page
(lic / "index.html").write_text(fill("licences.html", ITEMS=items), encoding="utf-8")
(out / "firmware" / pkg.name).write_bytes(raw)
(out / "firmware" / "SHA256SUMS").write_text(f"{hashlib.sha256(raw).hexdigest()}  {pkg.name}\n")
lib = "\n".join(strip_module((web / f).read_text(encoding="utf-8")) for f in ("fm1ports.js", "fm1pkg.js", "fm1ota.js"))
meta = json.dumps({"version": version, "product": product, "pkg": "../firmware/" + pkg.name, "backup": False, "res": None, "boot": None})
theirs = (web / "installer.html").read_text(encoding="utf-8")
html = theirs[theirs.index('<script type="module">'):theirs.rindex("</script>") + 9]
shot = base64.b64encode((app / conf["screenshot"]).read_bytes()).decode()
for old, new in WORDS:
    if html.count(old) != 1:
        sys.exit(f"web/installer.html must contain this once: {old}")
    html = html.replace(old, new)
html = fill("install.html", SCRIPT=html, SHOT=shot)
for i in set(re.findall(r'\$\("([a-z0-9]+)"\)', html)):
    if f'id="{i}"' not in html:
        sys.exit(f"web/install.html has no part with the id {i}, which fm1-base's script uses")
for key, val in (("RES", "{{NAME}}'s data"), ("RES_JA", "{{NAME}} のデータ"), ("NAME", "Doodads"), ("REPO", conf["repo"]),
                 ("REPO_SHORT", conf["repo"].removeprefix("https://")), ("LICENSE", conf["licence"]), ("CREDITS", "")):
    html = html.replace("{{" + key + "}}", val)
for mark, val in (("/*LIB*/", lib), ("/*META*/", meta), ("/*APP*/", "null")):
    if html.count(mark) != 1:
        sys.exit(f"web/installer.html must contain {mark} once")
    html = html.replace(mark, val)
(out / "install" / "index.html").write_text(html, encoding="utf-8")
print(f"{out}/install/index.html: {product}, {len(raw)} bytes")
