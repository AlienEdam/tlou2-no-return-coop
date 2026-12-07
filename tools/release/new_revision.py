"""Create a topic worktree at a release tag and update its public version fields."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import re
import subprocess
from zipfile import ZipFile


def git(root, *args):
    return subprocess.check_output(["git", "-C", str(root), *args], text=True).strip()


def prepare(root, parent, revision, package, digest, parent_ref=None):
    if not all(re.fullmatch(r"r[1-9][0-9]*", v) for v in (parent, revision)) or parent == revision:
        raise ValueError("Expected distinct release numbers")
    expected = git(root, "rev-parse", (parent_ref or "refs/tags/" + parent) + "^{commit}")
    if git(root, "branch", "--show-current") != revision or git(root, "rev-parse", "HEAD") != expected:
        raise ValueError("Worktree must be on the new branch at its exact parent commit")
    if sha256(package.read_bytes()).hexdigest() != digest:
        raise ValueError("Parent package does not match its delivery receipt")
    with ZipFile(package) as z:
        manifest = json.loads(z.read("MANIFEST.json"))
        plugin = sha256(z.read("NoReturnStandalone.asi")).hexdigest()
    if manifest["version"] != "standalone-" + parent or manifest["pluginSha256"] != plugin:
        raise ValueError("Invalid parent manifest or plugin")
    edits = {}
    for name, old, new in [
        ("README.txt", f"No Return Standalone {parent}", f"No Return Standalone {revision}"),
        ("src/session.inl", "standalone-" + parent, "standalone-" + revision),
        ("src/standalone.cpp", "standalone-" + parent, "standalone-" + revision),
        ("Set-Runner-Practice.ps1", "standalone-" + parent, "standalone-" + revision),
        ("Set-Runner-Practice.ps1", "Use the " + parent + " package.", "Use the " + revision + " package."),
        ("Install-Standalone.ps1", f"Standalone {parent} is ready", f"Standalone {revision} is ready"),
    ]:
        path = root / name
        data = edits.get(path, path.read_bytes())
        if old.encode() not in data:
            raise ValueError(f"Expected parent version in {name}")
        edits[path] = data.replace(old.encode(), new.encode(), 1 if name == "README.txt" else -1)
    path = root / "Install-Standalone.ps1"
    old = edits[path]
    key = b"$previousBuilds=@{"
    if old.count(key) != 1 or plugin.encode() in old:
        raise ValueError("Unexpected predecessor table")
    newline = b"\r\n" if b"\r\n" in old else b"\n"
    edits[path] = old.replace(key, key + newline + f"        '{plugin}'='{parent}'".encode())
    for path, data in edits.items():
        path.write_bytes(data)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("parent")
    parser.add_argument("revision")
    parser.add_argument("worktree", type=Path)
    parser.add_argument("--repo", type=Path, required=True)
    parser.add_argument("--parent-package", type=Path, required=True)
    parser.add_argument("--parent-sha256", required=True)
    parser.add_argument("--parent-ref", help="Explicit local parent ref for an untagged release branch")
    parser.add_argument("--existing", action="store_true", help="Prepare an already registered branch worktree")
    args = parser.parse_args()
    if not args.existing:
        git(args.repo, "worktree", "add", "-b", args.revision, str(args.worktree.resolve()), args.parent_ref or "refs/tags/" + args.parent)
    prepare(args.worktree, args.parent, args.revision, args.parent_package, args.parent_sha256, args.parent_ref)
