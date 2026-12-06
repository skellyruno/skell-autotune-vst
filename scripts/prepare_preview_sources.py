#!/usr/bin/env python3
"""Capture corresponding build inputs from the already populated Git checkouts."""
import argparse
import hashlib
import json
import pathlib
import shutil
import subprocess
from prepare_quick4_cache import PINS


def git(repo, *args):
    return subprocess.check_output(["git", "-C", str(repo), *args], text=True).strip()


def archive(repo, target, expected=None):
    actual = git(repo, "rev-parse", "HEAD")
    if expected is not None and actual != expected:
        raise RuntimeError(f"Dependency revision mismatch: {repo}: {actual} != {expected}")
    subprocess.run(["git", "-C", str(repo), "archive", "--format=tar.gz",
                    f"--output={target.resolve()}", actual], check=True)
    with target.open("rb") as stream:
        checksum = hashlib.file_digest(stream, "sha256").hexdigest()
    return {"commit": actual, "archive": target.name, "sha256": checksum}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", type=pathlib.Path, required=True)
    parser.add_argument("--output", type=pathlib.Path, required=True)
    args = parser.parse_args()
    root = pathlib.Path.cwd()
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    manifest = {"project": archive(root, out / "SkellyTune-source.tar.gz")}
    deps = {
        "juce": "juce-src",
        "skellcore": "skellcoreshared-src",
        "playground": "skellymeta25playground-src",
        "meta25": "skellymeta25native-src",
        "rack": "skellieredialart-src",
    }
    for name, directory in deps.items():
        repository, commit = PINS[name]
        record = archive(args.build / "_deps" / directory, out / f"{name}-{commit}.tar.gz", commit)
        record["repository"] = repository
        manifest[name] = record
    repository, commit = PINS["quick4"]
    manifest["quick4"] = archive(root / ".quick4", out / f"quick4-{commit}.tar.gz", commit)
    manifest["quick4"]["repository"] = repository
    artwork = root / "Assets" / "Blender"
    if not (artwork / "atlas.png").is_file():
        raise RuntimeError("Missing generated artwork used by the build")
    shutil.make_archive(str(out / "validated-Blender-assets"), "gztar", artwork)
    with (out / "validated-Blender-assets.tar.gz").open("rb") as stream:
        manifest["artwork"] = {"archive": "validated-Blender-assets.tar.gz",
                               "sha256": hashlib.file_digest(stream, "sha256").hexdigest()}
    shutil.copy2(root / "third_party" / "MetaTune25-AGPL.txt", out / "MetaTune25-AGPL.txt")
    (out / "source-manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    (out / "README.txt").write_text(
        "Owner-authorized engineering preview, not a commercial release.\n"
        "The project and linked dependency source archives match the build checkouts.\n"
        "Original license and copyright notices remain in the source archives.\n"
        "The MetaTune AGPL text is supplied separately for convenience.\n"
        "Commercial licensing and publisher approval remain pending; this package does not certify them.\n"
        "Nothing in the engineering-preview designation restricts rights granted by applicable open-source licenses.\n",
        encoding="utf-8")


if __name__ == "__main__":
    main()
