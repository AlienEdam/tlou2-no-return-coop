"""Package the guarded commit and build a source ZIP using git archive."""
import argparse
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
import re
import subprocess
from zipfile import ZipFile, ZIP_DEFLATED


def digest(data):
    return sha256(data).hexdigest()


def package(parent, parent_digest, receipt_path, output, upgrade):
    receipt = json.loads(receipt_path.read_bytes())
    version = receipt["revision"]
    if not receipt["passed"] or not re.fullmatch(r"r[1-9][0-9]*", version):
        raise ValueError("Invalid guarded build receipt")
    def git(*args):
        return subprocess.check_output(["git", *args])
    head = git("rev-parse", "HEAD").decode().strip()
    if head != receipt["commit"] or git("branch", "--show-current").decode().strip() != version or git("status", "--porcelain").strip():
        raise ValueError("The worktree differs from the guarded commit")
    if not output.name.startswith("NoReturn-Standalone-" + version + "-") or output.exists():
        raise ValueError("A new versioned output name is required")
    if digest(parent.read_bytes()) != parent_digest:
        raise ValueError("Parent package fingerprint mismatch")
    with ZipFile(parent) as z:
        old = json.loads(z.read("MANIFEST.json"))
        source = "NoReturn-Standalone-" + old["version"].removeprefix("standalone-") + "-source.zip"
        fixed = {"Install-Standalone.ps1", "Set-Runner-Practice.ps1", "README.txt", "LICENSE.txt",
                 "Method6-THIRD-PARTY-NOTICES.txt", "MinHook-LICENSE.txt", "Twelve-Weeks-LICENSE.txt",
                 "Twelve-Weeks-NOTICE.txt", "NoReturnFreezeCapture-r206.exe", "NoReturnStandalone.asi",
                 "loader/LICENSE.txt", "loader/winmm.dll"}
        if sorted(z.namelist()) != sorted(fixed | {"MANIFEST.json", source}):
            raise ValueError("Unexpected parent package membership")
        files = {name: z.read(name) for name in fixed}
        if digest(files["NoReturnStandalone.asi"]) != old["pluginSha256"] or digest(files["loader/winmm.dll"]) != old["loaderSha256"]:
            raise ValueError("Parent manifest mismatch")
    if upgrade["sourceParent"] != old["pluginSha256"] or receipt["retailSha256"] != old["gameSha256"]:
        raise ValueError("Upgrade receipts differ from selected parent or retail image")
    for name in ("Install-Standalone.ps1", "Set-Runner-Practice.ps1", "README.txt", "LICENSE.txt"):
        files[name] = Path(name).read_bytes()
    for name, key in (("NoReturnStandalone.asi", "pluginSha256"), ("NoReturnFreezeCapture-r206.exe", "helperSha256")):
        files[name] = (Path("build") / name).read_bytes()
        if digest(files[name]) != receipt[key]:
            raise ValueError(f"Guarded output differs: {name}")
    if ("standalone-" + version).encode() not in files["NoReturnStandalone.asi"]:
        raise ValueError("Missing plugin version")
    archive = git("archive", "--format=zip", head)
    with ZipFile(BytesIO(archive)) as z:
        tracked = set(git("ls-tree", "-r", "--name-only", head).decode().splitlines())
        if z.testzip() or {p for p in z.namelist() if not p.endswith("/")} != tracked or z.comment.decode() != head:
            raise ValueError("Source archive does not match the guarded commit")
        for name in ("Install-Standalone.ps1", "Set-Runner-Practice.ps1", "README.txt"):
            if z.read(name).replace(b"\r\n", b"\n") != files[name].replace(b"\r\n", b"\n"):
                raise ValueError(f"Source ZIP and package differ: {name}")
    files["NoReturn-Standalone-" + version + "-source.zip"] = archive
    old.update(version="standalone-" + version, sourceCommit=head, sourceSha256=digest(archive),
               pluginSha256=receipt["pluginSha256"], freezeHelperSha256=receipt["helperSha256"],
               installedUpgrade=upgrade, nativeGameplayValidated=False,
               testBuildStatus=dict(feature=output.stem.removeprefix("NoReturn-Standalone-" + version + "-"), gameplayMeasured=False),
               offlineValidation={k: receipt[k] for k in ("sourceTree", "requiredPassMarkers", "passLines", "jobPriority")})
    files["MANIFEST.json"] = (json.dumps(old, indent=2) + "\n").encode()
    output.parent.mkdir(parents=True, exist_ok=True)
    with ZipFile(output, "x", ZIP_DEFLATED, compresslevel=6) as z:
        for name, data in sorted(files.items()):
            z.writestr(name, data)
    with ZipFile(output) as z:
        if z.testzip() or any(z.read(name) != data for name, data in files.items()):
            raise ValueError("Package readback failed")
    validation = dict(passedOffline=True, build=old["version"], packageSha256=digest(output.read_bytes()),
                      pluginSha256=old["pluginSha256"], sourceSha256=old["sourceSha256"], commit=head)
    (receipt_path.parent / "validation.json").write_text(json.dumps(validation, indent=2) + "\n")
    print(output.name, validation["packageSha256"])


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("parent", "receipt", "output", "upgrade"):
        p.add_argument("--" + name, type=Path, required=True)
    p.add_argument("--parent-sha256", required=True)
    a = p.parse_args()
    package(a.parent, a.parent_sha256, a.receipt, a.output, json.loads(a.upgrade.read_bytes()))
