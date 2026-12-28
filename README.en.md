# DocStorage — Design Documentation Registry

[Русский →](README.md)

A native Windows registry for drawings, estimates, and technical documents. Each record stores the document title, author or organization, issue date, and a file path or link. Search finds documents by partial matches and tolerates typos. The registry persists in local SQLite and is restored after restarting.

![DocStorage: importing FHWA drawings, typo-tolerant search, editing and recovering a record](screenshots/docstorage-demo.gif)

**C++17 · Native Unicode WinAPI · SQLite included with Windows**

[Download Windows x64](https://github.com/DarkSwordman999/construction-doc-storage/releases/latest) · [FHWA catalog](data/) · [Build and verification](#build-and-automated-verification)

## Why pure WinAPI

- **No Qt or Electron.** This registry targets Windows: native ListView, Unicode dialogs, and common controls cover its needs without a separate UI runtime.
- **Simple architecture.** `main.cpp` contains the interface and search algorithm; `registry_db.h` handles SQLite, and separate headers contain checks and benchmarks. There is no additional UI framework.
- **Local database.** The application uses Windows' `winsqlite3.dll`. A separate database server is not required, and the registry persists between launches.

## What I learned

- WinAPI Unicode supports Russian document titles and paths without manual UI encoding conversions.
- Trigram Jaccard similarity finds titles even with typos, while exact matches stay at the top.
- SQLite transactions and validation before import protect the existing registry when a file is malformed.
- Updating one row rather than rewriting the whole registry reduces the cost of saving; a separate benchmark measures the difference.

## Find the right drawing even with a typo

| Search input | First result | Action |
| --- | --- | --- |
| `SEDIMANT TRAP` | **157-4 Sediment Trap** | Open the publisher's PDF |

![DocStorage with 16 official FHWA drawing records](screenshots/registry-preview.png)

Try the example after importing the ready-made registry from the release. Each record contains the drawing number and title, publisher, month of issue, and PDF link. [FHWA catalog](data/)

## Saving a record became 12 times faster

![Save time comparison: 889 ms for rewriting the registry and 73 ms for updating one row](screenshots/registry-save-benchmark.png)

On the same **10,000 synthetic records**, typo-tolerant search took **51 ms**. At the end of the run, the test reopened SQLite and verified the row count and latest edit. [Measurement methodology](#performance-on-10000-records)

## How data flows through the application

```mermaid
flowchart LR
    A["CSV or TXT registry"] --> B["Row and duplicate validation"]
    B --> C[("SQLite")]
    C --> D["Records in the WinAPI window"]
    Q["User query"] --> S["Substring and Jaccard trigrams"]
    D --> S
    S --> R["Relevance-ranked results"]
    D --> E["UTF-8 export"]
```

The query **SEDIMANT TRAP** finds **157-4 Sediment Trap**. Editing a record updates one SQLite row and remains visible after restarting. If an imported file contains an error, the existing registry is preserved.

## Try it with real documents

1. Download the ZIP from the release and unpack it into a separate directory.
2. Run DocStorage.exe and click **Импорт** (Import). Select fhwa-fp24.csv from the archive.
3. Search by drawing number or title. To open the publisher's PDF, select a record and click **Открыть ссылку** (Open link).

The registry contains **16 standard construction drawings** from FHWA, including numbers, issue months, and original PDF links. [Data provenance](data/README.md)

| Search input | First result |
| --- | --- |
| 157-4 Sediment Trap | 157-4 Sediment Trap |
| sediment | 157-4 Sediment Trap |
| SEDIMANT TRAP | 157-4 Sediment Trap |

## How the registry works

- **Search.** Exact matches and occurrences in the title come first, followed by matches in other fields and trigram Jaccard similarity. Search is case-insensitive.
- **Persistence.** Adding, editing, and deleting records are automatically persisted in SQLite. The database lives at %LOCALAPPDATA%\DocStorage\registry.sqlite3. The application prevents concurrent writes to the same registry from a second instance.
- **Import and export.** UTF-8 CSV and TXT files with semicolon delimiters are supported, including the original documents.txt format. Import adds records without exact duplicates or replaces the registry by user choice. A malformed row aborts the import before writing to the database. Export creates a separate copy of the registry.

## Build and automated verification

Windows and MinGW-w64 x64 are required. Build the project [in Code::Blocks](DocStorage.cbp) or from PowerShell with g++ in PATH.

Direct MinGW command from the repository root:

```powershell
g++ -std=c++17 -O2 -s -static -mwindows -o DocStorage.exe main.cpp -lcomctl32 -lcomdlg32 -lgdi32 -lshell32
./tools/verify.ps1 -Exe ./DocStorage.exe
```

Or use the existing scripts:

```powershell
./tools/build.ps1
./tools/verify.ps1
```

The build produces bin/Release/DocStorage.exe. Verification launches the executable with a separate temporary database and tests three search modes, duplicate import, rejection of a malformed file, edits and deletes from search results, persistence after reopening SQLite, and restoring an exported copy. [Verification code](registry_checks.h)

**Clean Windows build:** the command passed on a fresh Windows Server 2025 runner with MinGW-w64 15.2; all verification checks passed. [GitHub Actions log](https://github.com/DarkSwordman999/construction-doc-storage/actions/runs/52162885983).

**Rechecked on 27 December 2026:** all 21 scenarios passed, including importing 16 official drawings, preventing a second writer, rejecting malformed imports, and retaining edits. The GIF shows actual operations in a separate SQLite database; the local demonstration edit does not alter the original FHWA catalog.

## Performance on 10,000 records

The load-test dataset is synthetic. Real FHWA drawings are used in a separate import and search verification. On Windows 11 Pro with Intel Core i5-4200U, the following results were measured.

| Operation | Time |
| --- | ---: |
| Import 10,000 records | 702 ms |
| Reopen SQLite | 179 ms |
| Typo-tolerant search | 51 ms |
| Save one record from search results | 73 ms |

Import was timed once; the other values are medians of seven runs. Timing takes place inside the EXE and excludes window rendering. Saving includes refreshing current search results. Before switching to single-row updates, the same scenario took 889 ms. After timing, the test confirms that all records and the latest edit were persisted.

```powershell
./tools/build.ps1
./tools/verify.ps1 -Benchmark
```

A separate local run on 27 December 2026 (10,000 records): import 380.49 ms; reopen 206.77 ms; typo-tolerant search 43.02 ms; save one row 69.61 ms. This is a new measurement, not a replacement of the original results.

## Project documentation

The main application code is [main.cpp](main.cpp); SQLite handling is in [registry_db.h](registry_db.h). The [first-version architecture](docs/design.md) includes requirements, diagrams, and test scenarios.

Author — Vladislav Furaev.
\n\n**Optional full-text search:** enter fts:Sediment Trap in the search box. Existing typo-tolerant search is unchanged. [Schema versioning, verified archives and 100k/1M benchmarks](docs/design.md).\n