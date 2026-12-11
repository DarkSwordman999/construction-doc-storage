#pragma once

// The SQLite C API is loaded from Windows, so the EXE needs no bundled DLL.
struct sqlite3;
struct sqlite3_stmt;

class RegistryDatabase {
    HMODULE library = LoadLibraryExW(L"winsqlite3.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    sqlite3* db = nullptr;

    template<typename Signature>
    Signature* symbol(const char* name) const {
        return library ? reinterpret_cast<Signature*>(GetProcAddress(library, name)) : nullptr;
    }

    int (*open16)(const void*, sqlite3**) =
        symbol<int(const void*, sqlite3**)>("sqlite3_open16");
    int (*close)(sqlite3*) = symbol<int(sqlite3*)>("sqlite3_close");
    using ExecCallback = int(*)(void*, int, char**, char**);
    int (*exec)(sqlite3*, const char*, ExecCallback, void*, char**) =
        symbol<int(sqlite3*, const char*, ExecCallback, void*, char**)>("sqlite3_exec");
    int (*prepare)(sqlite3*, const char*, int, sqlite3_stmt**, const char**) =
        symbol<int(sqlite3*, const char*, int, sqlite3_stmt**, const char**)>("sqlite3_prepare_v2");
    int (*step)(sqlite3_stmt*) = symbol<int(sqlite3_stmt*)>("sqlite3_step");
    decltype(step) reset = symbol<int(sqlite3_stmt*)>("sqlite3_reset");
    decltype(step) finalize = symbol<int(sqlite3_stmt*)>("sqlite3_finalize");
    using Destructor = void(*)(void*);
    int (*bindText)(sqlite3_stmt*, int, const void*, int, Destructor) =
        symbol<int(sqlite3_stmt*, int, const void*, int, Destructor)>("sqlite3_bind_text16");
    const void* (*column)(sqlite3_stmt*, int) =
        symbol<const void*(sqlite3_stmt*, int)>("sqlite3_column_text16");
    const char* (*errorMessage)(sqlite3*) =
        symbol<const char*(sqlite3*)>("sqlite3_errmsg");

    static constexpr int ok = 0;
    static constexpr int row = 100;
    static constexpr int done = 101;
    std::wstring lastError;

    bool fail() {
        lastError = UTF8ToWString(errorMessage(db));
        return false;
    }

    bool execute(const char* sql) {
        return exec(db, sql, nullptr, nullptr, nullptr) == ok || fail();
    }

    bool bind(sqlite3_stmt* statement, int index, const std::wstring& value) {
        // SQLITE_TRANSIENT makes SQLite copy the supplied UTF-16 string.
        return bindText(statement, index, value.c_str(), -1,
                        reinterpret_cast<Destructor>(-1)) == ok;
    }

    std::wstring readText(sqlite3_stmt* statement, int index) const {
        const auto* value = static_cast<const wchar_t*>(column(statement, index));
        return value ? value : L"";
    }

public:
    RegistryDatabase() = default;
    RegistryDatabase(const RegistryDatabase&) = delete;
    RegistryDatabase& operator=(const RegistryDatabase&) = delete;

    ~RegistryDatabase() {
        if (db) close(db);
        if (library) FreeLibrary(library);
    }

    const std::wstring& error() const { return lastError; }

    bool open(const std::wstring& path, std::vector<Document>& documents) {
        if (!open16 || !close || !exec || !prepare || !step || !reset ||
            !finalize || !bindText || !column || !errorMessage) {
            lastError = L"SQLite Windows недоступна.";
            return false;
        }
        if (open16(path.c_str(), &db) != ok) {
            if (db) return fail();
            lastError = L"Не удалось создать соединение SQLite.";
            return false;
        }

        // The application holds an exclusive lock to prevent stale in-memory
        // registries from overwriting one another in different processes.
        if (!execute("PRAGMA locking_mode=EXCLUSIVE; BEGIN EXCLUSIVE;")) return false;
        if (!execute("CREATE TABLE IF NOT EXISTS documents ("
                     "id INTEGER PRIMARY KEY, name TEXT NOT NULL CHECK(length(name)>0), "
                     "author TEXT NOT NULL, issued TEXT NOT NULL, "
                     "file_path TEXT NOT NULL CHECK(length(file_path)>0), "
                     "UNIQUE(name, author, issued, file_path)); COMMIT;")) {
            exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
            return false;
        }

        sqlite3_stmt* statement = nullptr;
        if (prepare(db, "SELECT name, author, issued, file_path FROM documents ORDER BY id;",
                    -1, &statement, nullptr) != ok) return fail();
        std::vector<Document> loaded;
        int result;
        while ((result = step(statement)) == row) {
            loaded.emplace_back(readText(statement, 0), readText(statement, 1),
                                readText(statement, 2), readText(statement, 3));
        }
        if (result != done) fail();
        finalize(statement);
        if (result != done) return false;
        documents.swap(loaded);
        return true;
    }

    bool replace(const std::vector<Document>& documents) {
        lastError.clear();
        if (!execute("BEGIN IMMEDIATE;")) return false;

        sqlite3_stmt* statement = nullptr;
        bool written = execute("DELETE FROM documents;");
        if (written && prepare(db, "INSERT INTO documents(name, author, issued, file_path) "
                                   "VALUES(?1, ?2, ?3, ?4);", -1, &statement, nullptr) != ok) {
            written = fail();
        }
        if (written) {
            for (const auto& doc : documents) {
                if (!bind(statement, 1, doc.getName()) || !bind(statement, 2, doc.getAuthor()) ||
                    !bind(statement, 3, doc.getDate()) || !bind(statement, 4, doc.getFilePath()) ||
                    step(statement) != done || reset(statement) != ok) {
                    written = fail();
                    break;
                }
            }
        }
        if (statement) finalize(statement);
        if (written && execute("COMMIT;")) return true;
        exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
        return false;
    }
};
