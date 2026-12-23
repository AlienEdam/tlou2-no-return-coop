"""Prepare a release worktree and bump its single VERSION file."""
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
        plugin = sha256(z.read("NoReturnCoop.asi" if "NoReturnCoop.asi" in z.namelist() else "NoReturnStandalone.asi")).hexdigest()
    if manifest["version"] != "standalone-" + parent or manifest["pluginSha256"] != plugin:
        raise ValueError("Invalid parent manifest or plugin")
    path = root / "VERSION"
    if path.read_text(encoding="ascii").rstrip("\n") != parent:
        raise ValueError("VERSION differs from the selected parent")
    path.write_bytes((revision + "\n").encode("ascii"))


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
