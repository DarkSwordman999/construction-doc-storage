"""Non-destructive SQLite archive, integrity verification and recovery to a new file."""
from __future__ import annotations

import argparse
from contextlib import closing
import hashlib
from pathlib import Path
import sqlite3
import os
import json


def open_readonly(path: Path):
    resolved = path.resolve(strict=True)
    return sqlite3.connect(resolved.as_uri()+"?mode=ro", uri=True, timeout=2)


def fingerprint(db: sqlite3.Connection) -> dict:
    checked = db.execute("PRAGMA integrity_check").fetchall()
    if checked != [("ok",)]:
        raise ValueError(f"SQLite integrity check failed: {checked[:3]}")
    version, = db.execute("PRAGMA user_version").fetchone()
    if version not in (0,1):
        raise ValueError(f"Unknown schema version: {version}")
    digest = hashlib.sha256()
    count = 0
    for row in db.execute("SELECT id,name,author,issued,file_path FROM documents ORDER BY id"):
        digest.update((json.dumps(row,ensure_ascii=False,separators=(",",":"))+"\n").encode())
        count += 1
    return {"schema_version":version,"cards":count,"sha256_rows":digest.hexdigest()}


def verified_copy(source: Path, destination: Path) -> dict:
    # Never overwrite an existing registry or archive.
    with closing(open_readonly(source)) as src:
        src.execute("BEGIN")
        expected = fingerprint(src)
        fd = os.open(destination,os.O_CREAT|os.O_EXCL|os.O_WRONLY,0o600)
        os.close(fd)
        try:
            target = sqlite3.connect(destination)
            try:
                src.backup(target)
                if fingerprint(target) != expected:
                    raise ValueError("Restored row digest differs")
            finally:
                target.close()
        except BaseException:
            destination.unlink(missing_ok=True)
            raise
        return expected


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("operation",choices=["verify","backup","restore"])
    parser.add_argument("source",type=Path)
    parser.add_argument("destination",type=Path,nargs="?")
    args=parser.parse_args()
    if (args.operation=="verify") != (args.destination is None):
        parser.error("Provide a destination only for backup/restore")
    try:
        if args.operation=="verify":
            with closing(open_readonly(args.source)) as db:
                result=fingerprint(db)
        else:
            result=verified_copy(args.source,args.destination)
    except (sqlite3.Error,OSError,ValueError) as exc:
        parser.exit(1,f"Registry operation failed: {exc}. Close DocStorage before making a copy.\n")
    print(json.dumps(result,ensure_ascii=False))


if __name__=="__main__":
    main()
