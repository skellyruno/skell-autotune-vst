#!/usr/bin/env python3
"""Prepare a stable, incremental Linux build from verified offline archives."""
import argparse
import hashlib
import json
import os
import pathlib
import shutil
import subprocess
import tarfile
import tempfile

from prepare_quick4_cache import PINS, digest

def unpack(archive, target):
    with tarfile.open(archive, "r:gz") as tar:
        tar.extractall(target, filter="data")

def main():
    p = argparse.ArgumentParser()
    p.add_argument("--dependencies", type=pathlib.Path, required=True)
    p.add_argument("--project-snapshot", type=pathlib.Path, required=True)
    p.add_argument("--work", type=pathlib.Path, required=True)
    p.add_argument("--artwork", type=pathlib.Path, required=True,
                   help="Directory of validated Blender atlas and rig assets for this source")
    p.add_argument("--jobs", type=int, default=2)
    p.add_argument("--configure-only", action="store_true")
    a = p.parse_args()
    work = a.work.resolve()
    work.mkdir(parents=True, exist_ok=True)
    deps = work / "deps"
    deps.mkdir(exist_ok=True)
    m = json.loads((a.dependencies / "dependencies.json").read_text())
    # Accept older verified kits that additionally contain the unused rack asset.
    assert set(PINS).issubset(m) and set(m)-set(PINS) <= {"rack"}
    overrides = {}
    for name, (repo, commit) in PINS.items():
        record = m[name]
        assert (record["repo"], record["commit"]) == (repo, commit), name
        archive = a.dependencies / record["archive"]
        assert digest(archive) == record["sha256"], name
        dest = deps / f"{name}-{commit}"
        marker = dest / ".archive-sha256"
        if not marker.exists() or marker.read_text().strip() != record["sha256"]:
            assert not dest.exists(), f"Refusing to overwrite {dest}"
            with tempfile.TemporaryDirectory(dir=deps) as temp:
                stage = pathlib.Path(temp) / "src"
                stage.mkdir()
                unpack(archive, stage)
                (stage / ".archive-sha256").write_text(record["sha256"] + "\n")
                stage.rename(dest)
        overrides[name] = dest

    snap = a.project_snapshot
    archive = snap / "project.tar.gz"
    assert digest(archive) == (snap / "SHA256SUMS").read_text().split()[0]
    commit = (snap / "commit.txt").read_text().strip()
    assert len(commit) == 40 and all(c in "0123456789abcdef" for c in commit)
    source = work / "source"
    source.mkdir(exist_ok=True)
    # Keep the stable checkout/build path and unchanged mtimes. Only tracked
    # paths from the previous snapshot may be deleted. Never touch user files.
    previous = work / "tracked.json"
    old = set(json.loads(previous.read_text())) if previous.exists() else set()
    with tempfile.TemporaryDirectory(dir=work) as temp:
        stage = pathlib.Path(temp)
        unpack(archive, stage)
        tracked = {str(f.relative_to(stage)) for f in stage.rglob("*") if f.is_file()}
        for rel in old - tracked:
            (source / rel).unlink(missing_ok=True)
        for rel in sorted(tracked):
            src, dest = stage / rel, source / rel
            if not dest.is_file() or digest(src) != digest(dest):
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(src, dest)
        previous.write_text(json.dumps(sorted(tracked)))
    (work / "source-commit.txt").write_text(commit + "\n")
    artwork = source / "Assets" / "Blender"
    artwork.mkdir(parents=True, exist_ok=True)
    for src in a.artwork.iterdir():
        if src.is_file():
            dest = artwork / src.name
            if not dest.exists() or digest(src) != digest(dest):
                shutil.copy2(src, dest)
    assert (artwork / "atlas.png").is_file(), "Validated atlas.png required"

    build = work / "build"
    cmd = ["cmake", "-S", str(source), "-B", str(build), "-G", "Ninja",
           "-DCMAKE_BUILD_TYPE=Release", "-DFETCHCONTENT_FULLY_DISCONNECTED=ON",
           "-DSKELLYTUNE_LOCAL_QUICK4=ON",
           "-DJUCE_VERSION=8.0.4", "-DSKELLYTUNE_REQUIRE_BLENDER_ASSETS=ON",
           "-DSKELLYTUNE_ENABLE_3D_RIG=ON",
           f"-DSKELLYTUNE_QUICK4_INCLUDE={overrides['quick4'] / 'include'}"]
    for key, name in (("JUCE","juce"), ("SKELLCORESHARED","skellcore"),
                      ("SKELLYCLASSICSNAP","snap")):
        cmd.append(f"-DFETCHCONTENT_SOURCE_DIR_{key}={overrides[name]}")
    if shutil.which("ccache"):
        cmd.append("-DCMAKE_CXX_COMPILER_LAUNCHER=ccache")
    subprocess.run(cmd, check=True)
    if a.configure_only:
        return
    subprocess.run(["cmake", "--build", str(build), "--target",
                    "skellytune_editor_smoke", "--parallel", str(a.jobs)], check=True)
    exe = build / "skellytune_editor_smoke"
    assert exe.is_file(), exe
    evidence = work / "evidence" / commit
    evidence.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, SKELLYTUNE_SOURCE_COMMIT=commit)
    subprocess.run(["xvfb-run", "-a", str(exe), str(evidence)], env=env, check=True, timeout=180)
    assert (evidence / "quality-native.json").is_file()
    print(f"Real native editor captures: {evidence}")

if __name__ == "__main__":
    main()
