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
        for name in ("MANIFEST.json", "Install-Standalone.ps1", "NoReturnStandalone.asi",
                     "NoReturnFreezeCapture-r206.exe", "loader/winmm.dll"):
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
                binary = parent.read("NoReturnStandalone.asi")
            # An upgrade can keep an installed helper from an earlier package.
            with ZipFile(profile.get("helperPackage", profile["parent"])) as helper_package:
                helper = helper_package.read("NoReturnFreezeCapture-r206.exe")
                helper_hash = json.loads(helper_package.read("MANIFEST.json"))["freezeHelperSha256"]
                if digest(helper) != helper_hash or helper_hash != profile.get("helperSha256", helper_hash):
                    raise ValueError("Predecessor freeze helper receipt mismatch")
            loader = Path(profile["loader"]).read_bytes()
            if digest(binary) != profile["pluginSha256"] or digest(loader) != profile["loaderSha256"]:
                raise ValueError("Predecessor or loader receipt mismatch")
            work = root / str(index)
            work.mkdir()
            shutil.copyfile(retail, work / "tlou-ii.exe")
            (work / "winmm.dll").write_bytes(loader)
            (work / "NoReturnStandalone.asi").write_bytes(binary)
            (work / "NoReturnFreezeCapture-r206.exe").write_bytes(helper)
            loader_time = (work / "winmm.dll").stat().st_mtime_ns
            settings = work / "NoReturnStandalone.ini"
            settings.write_bytes(b"[NoReturnStandalone]\r\n")
            installed = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
                                        str(setup / "Install-Standalone.ps1"), "-GameDirectory", str(work)],
                                       check=True, stdout=subprocess.PIPE, text=True)
            if installed.stdout.splitlines() != [f"Standalone {version} is ready in {work}"]:
                raise ValueError(f"Unexpected installer output: {installed.stdout}")
            if (digest((work / "NoReturnStandalone.asi").read_bytes()) != verify["pluginSha256"]
                    or (work / "winmm.dll").read_bytes() != loader
                    or (work / "winmm.dll").stat().st_mtime_ns != loader_time
                    or (work / "NoReturnFreezeCapture-r206.exe").read_bytes() != helper
                    or settings.read_bytes() != b"[NoReturnStandalone]\r\n"):
                raise ValueError("Disposable upgrade readback failed")
            rows.append(dict(profile=profile["name"], predecessor=digest(binary), loader=digest(loader),
                             helper=digest(helper), loaderTimestampPreserved=True, settingsPreserved=True))
            if profile.get("smoke"):
                harness = Path(cfg["harness"]).read_bytes()
                if digest(harness) != cfg["harnessSha256"]:
                    raise ValueError("Unexpected synthetic ASI loader harness")
                # The synthetic loader host needs the retail basename for the plugin process check.
                exe = work / "tlou-ii.exe"
                exe.write_bytes(harness)
                subprocess.run([str(exe)], cwd=work, check=True, timeout=20)
                status = json.loads((work / "NoReturnStandalone.status.json").read_bytes())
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
