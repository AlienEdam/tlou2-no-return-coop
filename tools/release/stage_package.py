"""Package the guarded commit and build a source ZIP using git archive."""
import argparse
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
import re
import subprocess
import struct
from zipfile import ZipFile, ZIP_DEFLATED


def digest(data):
    return sha256(data).hexdigest()


def stamp_version(data, revision):
    if b"@VERSION@" not in data:
        raise ValueError("Missing @VERSION@ in release template")
    return data.replace(b"@VERSION@", revision.encode("ascii"))


def upgrade_history(parent, upgrade):
    # The authenticated parent ZIP carries its own previously accepted releases.
    history = dict(parent["installedUpgrade"].get("predecessors", {}))
    additions = list(upgrade.get("predecessors", {}).items())
    additions.append((parent["version"].removeprefix("standalone-"), parent["pluginSha256"]))
    for revision, plugin in additions:
        if history.setdefault(revision, plugin) != plugin:
            raise ValueError(f"Conflicting predecessor fingerprint for {revision}")
    if not all(re.fullmatch(r"r[1-9][0-9]*", name) and re.fullmatch(r"[0-9a-f]{64}", value)
               for name, value in history.items()):
        raise ValueError("Invalid predecessor revision or fingerprint")
    return dict(upgrade, predecessors=history)


def imported_dlls(image):
    """Read the import directory of the linked 64-bit plugin."""
    pe, = struct.unpack_from("<I", image, 0x3c)
    machine, count = struct.unpack_from("<HH", image, pe + 4)
    optional_size, = struct.unpack_from("<H", image, pe + 20)
    optional = pe + 24
    if image[pe:pe + 4] != b"PE\0\0" or machine != 0x8664 or struct.unpack_from("<H", image, optional)[0] != 0x20b:
        raise ValueError("Expected an x64 PE plugin")
    sections = [struct.unpack_from("<4I", image, optional + optional_size + i * 40 + 8) for i in range(count)]
    def offset(rva):
        for _, virtual, raw_size, raw in sections:
            if virtual <= rva < virtual + raw_size:
                return raw + rva - virtual
        raise ValueError("Unmapped PE import address")
    directory, size = struct.unpack_from("<II", image, optional + 120)
    names = set()
    for index in range(size // 20):
        row = struct.unpack_from("<5I", image, offset(directory + index * 20))
        if not any(row):
            if names:
                return sorted(names)
            break
        begin = offset(row[3])
        end = image.index(0, begin, begin + 256)
        names.add(image[begin:end].decode("ascii").lower())
    raise ValueError("Incomplete PE import directory")


ELLIE_MARKS = "mods/No Return Ellie Marks.psarc"
ELLIE_MARKS_SHA256 = "66f5cfaf6e2bc15e326070ebfc13455787f53196aa229af488d264030183dee0"


def package(parent, parent_digest, receipt_path, output, upgrade, ellie_marks=None, without_ellie_marks=False):
    receipt = json.loads(receipt_path.read_bytes())
    version = receipt["revision"]
    if (not receipt["passed"] or not re.fullmatch(r"(?:r[1-9][0-9]*|r559d)", version)
            or Path("VERSION").read_text(encoding="ascii").rstrip("\n") != version):
        raise ValueError("Invalid guarded build receipt")
    def git(*args):
        return subprocess.check_output(["git", *args])
    head = git("rev-parse", "HEAD").decode().strip()
    if head != receipt["commit"] or git("branch", "--show-current").decode().strip() != version or git("status", "--porcelain").strip():
        raise ValueError("The worktree differs from the guarded commit")
    if not output.name.startswith("NoReturn-Coop-" + version + "-") or output.exists():
        raise ValueError("A new versioned output name is required")
    if digest(parent.read_bytes()) != parent_digest:
        raise ValueError("Parent package fingerprint mismatch")
    with ZipFile(parent) as z:
        old = json.loads(z.read("MANIFEST.json"))
        legacy = "NoReturnStandalone.asi" in z.namelist()
        prefix = "NoReturnStandalone" if legacy else "NoReturnCoop"
        installer = "Install-Standalone.ps1" if legacy else "Install-Coop.ps1"
        source = ("NoReturn-Standalone-" if legacy else "NoReturn-Coop-") + old["version"].removeprefix("standalone-") + "-source.zip"
        fixed = {installer, "Set-Runner-Practice.ps1", "README.txt", "LICENSE.txt",
                 "Method6-THIRD-PARTY-NOTICES.txt", "MinHook-LICENSE.txt", "Twelve-Weeks-LICENSE.txt",
                 "Twelve-Weeks-NOTICE.txt", "NoReturnFreezeCapture-r206.exe", prefix + ".asi",
                 "loader/LICENSE.txt", "loader/winmm.dll"}
        if ELLIE_MARKS in z.namelist():
            if digest(z.read(ELLIE_MARKS)) != old.get("ellieMarksSha256"):
                raise ValueError("Parent Ellie mark bank differs from its manifest")
            fixed.add(ELLIE_MARKS)
        notice = "licenses/miniupnpc.txt"
        if prefix + ".ini" in z.namelist():
            fixed.add(prefix + ".ini")
        if "NoReturnCoopEncounters.ini" in z.namelist():
            fixed.add("NoReturnCoopEncounters.ini")
        if notice in z.namelist():
            fixed.add(notice)
        if sorted(z.namelist()) != sorted(fixed | {"MANIFEST.json", source}):
            raise ValueError("Unexpected parent package membership")
        files = {name: z.read(name) for name in fixed}
        if legacy:
            files["NoReturnCoop.asi"] = files.pop(prefix + ".asi")
            files.pop(prefix + ".ini", None)
            files.pop(installer)
        if digest(files["NoReturnCoop.asi"]) != old["pluginSha256"] or digest(files["loader/winmm.dll"]) != old["loaderSha256"]:
            raise ValueError("Parent manifest mismatch")
    if upgrade["sourceParent"] != old["pluginSha256"] or receipt["retailSha256"] != old["gameSha256"]:
        raise ValueError("Upgrade receipts differ from selected parent or retail image")
    if without_ellie_marks:
        files.pop(ELLIE_MARKS, None)
        old.pop("ellieMarksSha256", None)
    else:
        if ellie_marks is not None:
            files[ELLIE_MARKS] = ellie_marks.read_bytes()
        if ELLIE_MARKS not in files or digest(files[ELLIE_MARKS]) != ELLIE_MARKS_SHA256:
            raise ValueError("Supply the verified Ellie mark bank with --ellie-marks")
        old["ellieMarksSha256"] = ELLIE_MARKS_SHA256
    upgrade = upgrade_history(old, upgrade)
    files["NoReturnCoopEncounters.ini"] = Path("NoReturnCoopEncounters.ini").read_bytes()
    old["encounterIniSha256"] = digest(files["NoReturnCoopEncounters.ini"])
    files["NoReturnCoop.ini"] = Path("NoReturnCoop.ini").read_bytes()
    old["standaloneIniSha256"] = digest(files["NoReturnCoop.ini"])
    files[notice] = Path("src/third_party/miniupnpc/LICENSE").read_bytes()
    old["thirdParty"]["internetJoin"] = dict(name="miniupnpc", license="BSD-3-Clause", notice=notice)
    for name in ("Install-Coop.ps1", "Set-Runner-Practice.ps1", "README.txt", "LICENSE.txt"):
        files[name] = Path(name).read_bytes()
    for name, key in (("NoReturnCoop.asi", "pluginSha256"), ("NoReturnFreezeCapture-r206.exe", "helperSha256")):
        files[name] = (Path("build") / name).read_bytes()
        if digest(files[name]) != receipt[key]:
            raise ValueError(f"Guarded output differs: {name}")
    if ("standalone-" + version).encode() not in files["NoReturnCoop.asi"]:
        raise ValueError("Missing plugin version")
    archive = git("archive", "--format=zip", head)
    with ZipFile(BytesIO(archive)) as z:
        tracked = set(git("ls-tree", "-r", "--name-only", head).decode().splitlines())
        if z.testzip() or {p for p in z.namelist() if not p.endswith("/")} != tracked or z.comment.decode() != head:
            raise ValueError("Source archive does not match the guarded commit")
        for name in ("Install-Coop.ps1", "Set-Runner-Practice.ps1", "README.txt", "NoReturnCoopEncounters.ini", "NoReturnCoop.ini"):
            if z.read(name).replace(b"\r\n", b"\n") != files[name].replace(b"\r\n", b"\n"):
                raise ValueError(f"Source ZIP and package differ: {name}")
        for name in ("Install-Coop.ps1", "Set-Runner-Practice.ps1", "README.txt"):
            files[name] = stamp_version(files[name], version)
    files["NoReturn-Coop-" + version + "-source.zip"] = archive
    log = receipt_path.parent / "verified-build.log"
    if digest(log.read_bytes()) != receipt["logSha256"]:
        raise ValueError("Build log and receipt differ")
    markers = [s for s in log.read_text(encoding="utf-8-sig").splitlines() if s.startswith("PASS " + version + " ")]
    reports = {name: json.loads((Path("build") / name).read_bytes()) for name in (
        "offline-tests.json", "ordinary-map.json", "ordinary-clicker-trace-map.json", "retail-map.json", "player-shot-loopback.json",
        "r97-animation-fixtures.json", "tw-duplex-comparison.json")}
    ordinary, practice = reports["ordinary-map.json"], reports["retail-map.json"]
    clicker_trace = reports["ordinary-clicker-trace-map.json"]
    if not (markers and reports["offline-tests.json"]["passed"] and len(reports["offline-tests.json"]["cases"]) == 4
            and ordinary["passed"] and ordinary["profile"] == "ordinary" and ordinary["secondRetailImageView"]
            and ordinary["clickerTraceDetours"] == 0 and clicker_trace["clickerTraceDetours"] == 3
            and clicker_trace["passed"] and clicker_trace["profile"] == "ordinary" and clicker_trace["secondRetailImageView"]
            and clicker_trace["practiceOnlySitesLeftStock"] == ordinary["practiceOnlySitesLeftStock"] == 13
            and ordinary["ordinaryWriterSites"] == practice["ordinaryWriterSitesLeftStock"] == 8
            and practice["passed"] and practice["allStartupHooksInstalledAndRemoved"]
            and reports["player-shot-loopback.json"]["passed"]
            and all(row["passed"] for row in reports["r97-animation-fixtures.json"].values())
            and all(reports["tw-duplex-comparison.json"][direction]["status"] == "matched"
                    for direction in ("guestOnHost", "hostOnGuest"))):
        raise ValueError("Incomplete native, retail or loopback evidence")
    feature = output.stem.removeprefix("NoReturn-Coop-" + version + "-")
    topic = version + "".join(word.capitalize() for word in feature.split("-"))
    checks = old["offlineValidation"].copy()
    checks.update(compiledInputTree=receipt["sourceTree"], sourceTreeSha256=receipt["sourceTree"],
                  requiredPassMarkers=receipt["requiredPassMarkers"], passLines=receipt["passLines"],
                  jobPriority=receipt["jobPriority"])
    checks[topic] = dict(requiredMarkers=markers, offlineScorecard=True, faceStreamBanks=receipt["faceStreamBanks"], gameplayMeasured=False)
    log_lines = log.read_text(encoding="utf-8-sig").splitlines()
    checks["r270InternetJoin"] = dict(requiredMarkers=[line for line in log_lines if line.startswith("PASS r270 ")],
                                      realRouterValidated=False)
    audits = {}
    for profile in ("ordinary", "ordinary-clicker-trace", "practice"):
        prefix = "Mapped pin audit " + profile + " "
        records = [json.loads(line[len(prefix):]) for line in log_lines if line.startswith(prefix)]
        if len(records) != 1 or not records[0]["latePatchAuditComplete"] or not records[0]["auditedPinCount"]:
            raise ValueError("Missing mapped pin audit: " + profile)
        audits[profile] = records[0]
    checks[topic]["mappedPinAudits"] = audits
    scaled = reports["offline-tests.json"]["scaledAssault"]
    if (len({tuple(slot) for slot in scaled["slots"]}) != 6 or scaled["deaths"] != 6 or scaled["waveEnds"] != 1):
        raise ValueError("Missing settled mixed Assault wave")
    checks[topic]["scaledAssault"] = scaled
    old.update(version="standalone-" + version, sourceCommit=head, sourceSha256=digest(archive),
               pluginSha256=receipt["pluginSha256"], freezeHelperSha256=receipt["helperSha256"],
               installedUpgrade=upgrade, pluginImports=imported_dlls(files["NoReturnCoop.asi"]), nativeGameplayValidated=False,
               testBuildStatus=dict(feature=feature, gameplayMeasured=False, installedOnEitherPC=False),
               offlineValidation=checks)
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
    voice = p.add_mutually_exclusive_group()
    voice.add_argument("--without-ellie-marks", action="store_true", help="Omit the marking voice bank, including an inherited one")
    voice.add_argument("--ellie-marks", type=Path, help="Verified marking voice PSARC")
    a = p.parse_args()
    package(a.parent, a.parent_sha256, a.receipt, a.output, json.loads(a.upgrade.read_bytes()), a.ellie_marks, a.without_ellie_marks)
