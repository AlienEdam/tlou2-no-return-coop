"""Deliver a verified release under a distinct filename and read the shared copy back."""
import argparse
from datetime import datetime, timezone
from hashlib import sha256
from io import BytesIO
import json
import os
from pathlib import Path
import shutil
from tempfile import NamedTemporaryFile
from zipfile import ZipFile


def deliver(package, destination, evidence):
    def receipt(name):
        return json.loads((evidence / name).read_bytes())

    build = receipt("build-receipt.json")
    validation = receipt("validation.json")
    upgrades = receipt("disposable-checks.json")
    if not (build["passed"] and validation["passedOffline"] and upgrades["passed"] and upgrades["upgrades"]
            and upgrades["loaders"] and build["commit"] == validation["commit"]
            and build["pluginSha256"] == validation["pluginSha256"] == upgrades["pluginSha256"]):
        raise ValueError("Guard, package and upgrade receipts do not agree")

    def verify(path):
        data = path.read_bytes()
        if sha256(data).hexdigest() != validation["packageSha256"]:
            raise ValueError("Package SHA-256 differs from staging")
        with ZipFile(BytesIO(data)) as archive:
            manifest = json.loads(archive.read("MANIFEST.json"))
            source = archive.read("NoReturn-Standalone-" + build["revision"] + "-source.zip")
            if (archive.testzip() or manifest["sourceCommit"] != build["commit"]
                    or sha256(source).hexdigest() != manifest["sourceSha256"] or manifest["sourceSha256"] != validation["sourceSha256"]
                    or sha256(archive.read("NoReturnStandalone.asi")).hexdigest() != build["pluginSha256"]
                    or manifest["version"] != "standalone-" + build["revision"]):
                raise ValueError("Package member verification failed")
            with ZipFile(BytesIO(source)) as code:
                if code.testzip() or code.comment.decode() != build["commit"]:
                    raise ValueError("Embedded source archive differs from the guarded commit")
                return len(archive.infolist()), sum(not item.is_dir() for item in code.infolist())

    verify(package)
    target = destination / package.name
    if not target.exists():
        with NamedTemporaryFile(dir=destination, prefix="."+build["revision"]+"-", suffix=".partial", delete=False) as out:
            stage = Path(out.name)
        try:
            with package.open("rb") as src, stage.open("wb") as out:
                shutil.copyfileobj(src, out)
                out.flush()
                os.fsync(out.fileno())
            verify(stage)
            # On Windows rename refuses an existing destination, including a concurrent delivery.
            os.rename(stage, target)
        finally:
            stage.unlink(missing_ok=True)
    members, files = verify(target)
    result = dict(utc=datetime.now(timezone.utc).isoformat(), path=str(target), zipSha256=validation["packageSha256"],
                  pluginSha256=build["pluginSha256"], sourceSha256=validation["sourceSha256"], commit=build["commit"],
                  packageFiles=members, sourceFiles=files, crcPassed=True)
    (evidence / "shared-readback.json").write_text(json.dumps(result, indent=2)+"\n", encoding="utf-8")
    print(target, result["zipSha256"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("package", "destination", "evidence"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    deliver(args.package, args.destination, args.evidence)
