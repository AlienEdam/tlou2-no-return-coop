"""Exercise the shipped installer and loader in disposable offline profiles."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZipFile


def digest(data):
    return sha256(data).hexdigest()


def check(config, package, receipt):
    cfg = json.loads(config.read_bytes())
    verify = json.loads(receipt.read_bytes())
    temp = Path(cfg["temp"])
    if digest(package.read_bytes()) != verify["packageSha256"]:
        raise ValueError("Unverified package")
    rows = []
    with ZipFile(package) as z, TemporaryDirectory(dir=temp) as folder:
        root = Path(folder)
        setup = root / "setup"
        voice = "mods/No Return Ellie Marks.psarc"
        for name in ("MANIFEST.json", "Install-Coop.ps1", "NoReturnCoop.asi",
                     "NoReturnFreezeCapture-r206.exe", "loader/winmm.dll", "NoReturnCoopEncounters.ini", "NoReturnCoop.ini") + ((voice,) if voice in z.namelist() else ()):
            z.extract(name, setup)
        manifest = json.loads(z.read("MANIFEST.json"))
        feature = manifest["testBuildStatus"]["feature"]
        version = manifest["version"].removeprefix("standalone-")
        topic = version + "".join(word.capitalize() for word in feature.split("-"))
        checks = manifest["offlineValidation"][topic]
        if not checks["requiredMarkers"] or not checks["offlineScorecard"] or checks["gameplayMeasured"]:
            raise ValueError("Package lacks the offline validation for this revision")
        retail = Path(cfg["retail"])
        if digest(retail.read_bytes()) != manifest["gameSha256"]:
            raise ValueError("Offline retail fixture differs")
        loader_results = []
        for index, profile in enumerate(cfg["profiles"]):
            with ZipFile(profile["parent"]) as parent:
                stem = "NoReturnCoop" if "NoReturnCoop.asi" in parent.namelist() else "NoReturnStandalone"
                binary = parent.read(stem + ".asi")
            # Recreate the helper recorded for this profile, including earlier compatible releases.
            with ZipFile(profile.get("helperPackage", profile["parent"])) as source:
                helper = source.read("NoReturnFreezeCapture-r206.exe")
                source_hash = json.loads(source.read("MANIFEST.json"))["freezeHelperSha256"]
                if digest(helper) != source_hash or source_hash != profile.get("helperSha256", source_hash):
                    raise ValueError("Installed freeze helper receipt mismatch")
            loader = Path(profile["loader"]).read_bytes()
            if digest(binary) != profile["pluginSha256"] or digest(loader) != profile["loaderSha256"]:
                raise ValueError("Predecessor or loader receipt mismatch")
            work = root / str(index)
            work.mkdir()
            shutil.copyfile(retail, work / "tlou-ii.exe")
            (work / "winmm.dll").write_bytes(loader)
            (work / (stem + ".asi")).write_bytes(binary)
            (work / "NoReturnFreezeCapture-r206.exe").write_bytes(helper)
            loader_time = (work / "winmm.dll").stat().st_mtime_ns
            settings = work / (stem + ".ini")
            original = f"[{stem}]\r\nJoinFlow=2\r\n".encode()
            settings.write_bytes(original)
            encounters = work / "NoReturnCoopEncounters.ini"
            expected_ini = z.read(encounters.name)
            if digest(expected_ini) != manifest["encounterIniSha256"]:
                raise ValueError("Encounter defaults do not match the package manifest")
            ini_time = None
            if profile.get("existingEncounterIni", True):
                expected_ini = b"; existing player settings\r\n[Encounters]\r\nHuntedSpawnRate=1.5\r\n"
                encounters.write_bytes(expected_ini)
                ini_time = encounters.stat().st_mtime_ns
            installed = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
                                        str(setup / "Install-Coop.ps1"), "-GameDirectory", str(work)],
                                       check=True, stdout=subprocess.PIPE, text=True)
            if installed.stdout.splitlines() != [f"No Return Co-op {version} is ready in {work}"]:
                raise ValueError(f"Unexpected installer output: {installed.stdout}")
            if (digest((work / "NoReturnCoop.asi").read_bytes()) != verify["pluginSha256"]
                    or (work / "winmm.dll").read_bytes() != loader
                    or (work / "winmm.dll").stat().st_mtime_ns != loader_time
                    or digest((work / "NoReturnFreezeCapture-r206.exe").read_bytes()) != manifest["freezeHelperSha256"]
                    or encounters.read_bytes() != expected_ini or (ini_time is not None and encounters.stat().st_mtime_ns != ini_time)
                    or ((work / voice).is_file() != ("ellieMarksSha256" in manifest))
                    or ("ellieMarksSha256" in manifest and digest((work / voice).read_bytes()) != manifest["ellieMarksSha256"])
                    or settings.read_bytes() != original or (work / "NoReturnStandalone.asi").exists()
                    or (work / "NoReturnCoop.ini").read_bytes() != b"[NoReturnCoop]\r\nJoinFlow=2\r\n"):
                raise ValueError("Disposable upgrade readback failed")
            rows.append(dict(profile=profile["name"], predecessor=digest(binary), loader=digest(loader),
                             previousHelper=digest(helper), helper=manifest["freezeHelperSha256"], loaderTimestampPreserved=True, settingsPreserved=True,
                             encounterIni="preserved" if ini_time is not None else "created", encounterIniSha256=digest(expected_ini)))
            if profile.get("smoke"):
                harness = Path(cfg["harness"]).read_bytes()
                if digest(harness) != cfg["harnessSha256"]:
                    raise ValueError("Unexpected synthetic ASI loader harness")
                # The synthetic loader host needs the retail basename for the plugin process check.
                exe = work / "tlou-ii.exe"
                exe.write_bytes(harness)
                subprocess.run([str(exe)], cwd=work, check=True, timeout=20)
                status = json.loads((work / "NoReturnCoop.status.json").read_bytes())
                if status["build"] != manifest["version"] or status["state"] != "unsupported_game":
                    raise ValueError("Loader discovery failed")
                loader_results.append(dict(profile=profile["name"], loader=digest(loader), state=status["state"]))
    report = dict(passed=True, pluginSha256=verify["pluginSha256"], upgrades=rows, loaders=loader_results)
    (receipt.parent / "disposable-checks.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"{len(rows)} disposable upgrades, {len(loader_results)} synthetic loader hosts")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("config", type=Path)
    p.add_argument("package", type=Path)
    p.add_argument("receipt", type=Path)
    a = p.parse_args()
    check(a.config, a.package, a.receipt)
