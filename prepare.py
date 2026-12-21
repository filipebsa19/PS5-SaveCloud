"""Reconstruct the project from pinned Garlic revisions in a fresh local tree."""
import json, shutil, subprocess, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parent
SOURCES = {
    "service": ("garlic-savemgr", "c1b43cbd3ad7b1f89a974e521655ecb22051be91"),
    "app": ("garlic-save-companion", "8eadbe82ff9a1bcb1e0f8efd9e3b327bf543de6a"),
}

def prepare(component):
    repo, rev = SOURCES[component]
    target = ROOT / "local" / component
    if target.exists():
        raise SystemExit(f"{target} already exists. Use a fresh checkout.")
    target.mkdir(parents=True)
    def git(*args):
        subprocess.run(["git", "-c", "core.autocrlf=false", *args], cwd=target, check=True)
    git("init", "-q")
    git("fetch", "--depth=1", f"https://github.com/earthonion/{repo}.git", rev)
    git("checkout", "-q", "--detach", rev)
    edits = ROOT / "edits" / component
    for path in sorted(edits.rglob("*.json")):
        dest = target / path.relative_to(edits).with_suffix("")
        lines = dest.read_bytes().decode().splitlines(True)
        for start, end, added in reversed(json.loads(path.read_text(encoding="utf-8"))):
            if not 0 <= start <= end <= len(lines):
                raise ValueError(path)
            lines[start:end] = added
        dest.write_bytes("".join(lines).encode())
    shutil.copytree(ROOT / component, target, dirs_exist_ok=True)
    if component == "app":
        (target / "strings/payloads/garlic-savemgr.elf").unlink(missing_ok=True)
        shutil.copyfile(ROOT / "local/service/build/ps5-savecloud.elf",
                        target / "strings/payloads/ps5-savecloud.elf")
        for asset in ("pic0.dds", "pic1.dds", "snd0.at9"):
            (target / "sce_sys" / asset).unlink(missing_ok=True)
    print(f"Prepared {target}")

if __name__ == "__main__":
    prepare(sys.argv[1] if len(sys.argv) > 1 else "service")
