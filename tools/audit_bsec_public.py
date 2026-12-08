#!/usr/bin/env python3
"""Check public BSEC placeholders and ensure private build headers are not tracked."""
from pathlib import Path
import re, subprocess
root = Path(__file__).resolve().parents[1]
for name in ("BsecSensorIds.h", "BsecSensorIds.example.h"):
    text = (root / "include" / name).read_text(encoding="utf-8")
    pairs = re.findall(r'constexpr char (\w+)\[\] = "([^"]+)";', text)
    assert len(pairs) == 8 and all(v == f"CONFIGURE_BSEC_{k}_ID" for k,v in pairs), name
if (root / ".git").exists():
    tracked = subprocess.check_output(["git", "ls-files", "--", "include/Secrets.h", "include/BsecSensorIds.local.h"], cwd=root, text=True)
    assert not tracked.strip(), "Private build header tracked by Git"
print("Public BSEC configuration check passed.")
