import csv
from contextlib import closing
from pathlib import Path
import sqlite3
import tempfile
import unittest

from registry_archive import fingerprint, open_readonly, verified_copy


class ArchiveTests(unittest.TestCase):
    def test_roundtrip(self):
        with tempfile.TemporaryDirectory() as work:
            root=Path(work)
            source,copy,restored=(root/name for name in ("source.sqlite","backup.sqlite","restored.sqlite"))
            with closing(sqlite3.connect(source)) as db:
                db.execute("CREATE TABLE documents(id INTEGER PRIMARY KEY,name TEXT,author TEXT,issued TEXT,file_path TEXT)")
                db.execute("PRAGMA user_version=1")
                with (Path(__file__).resolve().parents[1]/"data/fhwa-fp24.csv").open(encoding="utf-8") as file:
                    db.executemany("INSERT INTO documents(name,author,issued,file_path) VALUES(?,?,?,?)",csv.reader(file,delimiter=";"))
                db.commit()
            expected=verified_copy(source,copy)
            self.assertEqual(expected["cards"],16)
            self.assertEqual(verified_copy(copy,restored),expected)
            with self.assertRaises(FileExistsError): verified_copy(copy,restored)
            with closing(open_readonly(restored)) as db: self.assertEqual(fingerprint(db),expected)
            broken=root/"broken.sqlite";broken.write_bytes(b"not a database")
            with self.assertRaises(sqlite3.DatabaseError): verified_copy(broken,root/"must-not-exist.sqlite")
            self.assertFalse((root/"must-not-exist.sqlite").exists())

if __name__=="__main__": unittest.main()
