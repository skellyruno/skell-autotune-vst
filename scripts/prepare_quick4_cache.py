#!/usr/bin/env python3
"""Export exact, source-only dependencies for offline Quick4 builds."""
import hashlib
import json
import pathlib
import subprocess
import sys
import tempfile

PINS = {
    "juce": ("juce-framework/JUCE", "51d11a2be6d5c97ccf12b4e5e827006e19f0555a"),
    "skellcore": ("skellyruno/skellcore-vst-template", "4c499c58cb3b2791eed2d5dcef6d8d543fcaea8d"),
    "playground": ("skellyruno/skelltune-playground", "9cfbaa6c2e5cd8025788b1035d4096355ae02eb2"),
    "meta25": ("skellyruno/MetaTuneInspiredvst", "73d759307ce9536e522b2cf78dc1da943afc8f3d"),
    "rack": ("skellyruno/skelliere-rack", "11270be7ed2a0ad5852087fad4f6c5f1ddc1a107"),
    "quick4": ("skellyruno/quick4", "b0c9aebdb07f7aee6b9b76fb8e0b03b93e757547"),
}

def run(*args, **kw):
    return subprocess.check_output(args, text=True, **kw).strip()

def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()

def main():
    out = pathlib.Path(sys.argv[1]).resolve()
    out.mkdir(parents=True, exist_ok=True)
    cmake = pathlib.Path("CMakeLists.txt").read_text()
    meta = pathlib.Path("cmake/SkellyMeta25.cmake").read_text()
    workflow = pathlib.Path(".github/workflows/build.yml").read_text()
    assert "set(JUCE_VERSION 8.0.4 CACHE" in cmake
    for name in ("skellcore", "rack"):
        assert PINS[name][1] in cmake, f"{name} pin changed"
    for name in ("meta25", "playground"):
        assert PINS[name][1] in meta, f"{name} pin changed"
    assert PINS["quick4"][1] in workflow
    manifest_path = out / "dependencies.json"
    previous = json.loads(manifest_path.read_text()) if manifest_path.exists() else {}
    manifest = {}
    for name, (repo, commit) in PINS.items():
        archive = out / f"{name}-{commit}.tar.gz"
        old = previous.get(name, {})
        if not archive.exists() or old.get("sha256") != digest(archive):
            with tempfile.TemporaryDirectory() as temp:
                run("git", "init", "-q", temp)
                run("git", "-C", temp, "remote", "add", "origin", f"https://github.com/{repo}.git")
                run("git", "-C", temp, "fetch", "--depth=1", "origin", commit)
                actual = run("git", "-C", temp, "rev-parse", "FETCH_HEAD")
                assert actual == commit, (name, actual)
                # Archive tracked source and licenses only; no compiled objects.
                run("git", "-C", temp, "archive", "--format=tar.gz", f"--output={archive}", commit)
        manifest[name] = {"repo": repo, "commit": commit, "archive": archive.name,
                          "sha256": digest(archive), "bytes": archive.stat().st_size}
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n")
    print(manifest_path.read_text())

if __name__ == "__main__":
    main()
