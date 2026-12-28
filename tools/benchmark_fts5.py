"""Measure FTS5 in a temporary SQLite DB; real FHWA correctness + synthetic load fixtures only."""
import argparse
import csv
import json
from pathlib import Path
import sqlite3
import tempfile
import time
import statistics

COLUMNS="name,author,issued,file_path"


def quote(phrase):
    return '"'+phrase.replace('"','""')+'"'


def run(rows, source, repetitions):
    with tempfile.TemporaryDirectory() as work:
        path=Path(work)/"benchmark.sqlite"
        db=sqlite3.connect(path)
        try:
            db.execute("CREATE TABLE documents(id INTEGER PRIMARY KEY,name TEXT,author TEXT,issued TEXT,file_path TEXT)")
            if rows is None:
                db.executemany("INSERT INTO documents(name,author,issued,file_path) VALUES(?,?,?,?)",source)
                target="157-4 Sediment Trap"; fixture="official FHWA catalog"
            else:
                db.executemany("INSERT INTO documents(name,author,issued,file_path) VALUES(?,?,?,?)",
                    ((f"Design sheet {i} section {i%100}","Demo engineering team","2026-01",f"drawings/sheet-{i}.pdf") for i in range(1,rows)))
                db.execute("INSERT INTO documents(name,author,issued,file_path) VALUES(?,?,?,?)",
                           ("Sediment Trap Detail","Demo engineering team","2026-01","drawings/sediment.pdf"))
                target="Sediment Trap Detail";fixture="synthetic load fixture, not real project data"
            db.commit()
            baseline_size=path.stat().st_size
            start=time.perf_counter()
            db.execute("CREATE VIRTUAL TABLE search_docs USING fts5(name,author,issued,file_path,content='documents',content_rowid='id',tokenize='unicode61')")
            db.execute("INSERT INTO search_docs(search_docs) VALUES('rebuild')")
            db.commit()
            build=(time.perf_counter()-start)*1000
            result={"fixture":fixture,"rows":db.execute("SELECT count(*) FROM documents").fetchone()[0],
                    "build_ms":build,"index_bytes":path.stat().st_size-baseline_size,"cases":{}}
            for query,match in [("Sediment Trap",True),("SEDIMANT TRAP",False),("unrelated term",False)]:
                values=[]
                for i in range(repetitions+1):
                    t=time.perf_counter()
                    found=db.execute("SELECT name FROM search_docs WHERE search_docs MATCH ?",(quote(query),)).fetchall()
                    if i: values.append((time.perf_counter()-t)*1000)
                    assert found==([(target,)] if match else []),(query,found)
                result["cases"][query]={"matches":len(found),"median_ms":statistics.median(values),"runs_ms":values}
            return result
        finally: db.close()


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--rows",nargs="*",type=int,default=[100000,1000000])
    p.add_argument("--output",required=True,type=Path)
    p.add_argument("--repeats",type=int,default=5)
    a=p.parse_args()
    if any(n<2 or n>1000000 for n in a.rows) or a.repeats<3:p.error("Rows: 2–1000000, at least 3 repeats")
    source=list(csv.reader((Path(__file__).resolve().parents[1]/"data/fhwa-fp24.csv").open(encoding="utf-8"),delimiter=";"))
    results={"sqlite":sqlite3.sqlite_version,"experiments":[run(n,source,a.repeats) for n in [None,*a.rows]]}
    a.output.write_text(json.dumps(results,indent=2)+"\n")
    print([(r["rows"],r["build_ms"]) for r in results["experiments"]])
