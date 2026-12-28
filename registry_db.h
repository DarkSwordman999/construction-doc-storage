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

    int (*changes)(sqlite3*) = symbol<int(sqlite3*)>("sqlite3_changes");

    static constexpr int ok = 0;
    static constexpr int row = 100;
    static constexpr int done = 101;
    std::wstring lastError;
    bool fullTextReady = false;
    bool fullTextDirty = true;

    bool scalar(const char* sql, std::wstring& value) {
        sqlite3_stmt* statement = nullptr;
        if (prepare(db,sql,-1,&statement,nullptr) != ok) return fail();
        const int result = step(statement);
        if (result == row) value = readText(statement,0);
        else fail();
        finalize(statement);
        return result == row;
    }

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

    bool bindDocument(sqlite3_stmt* statement, const Document& doc, int first = 1) {
        return bind(statement, first, doc.getName()) &&
            bind(statement, first + 1, doc.getAuthor()) &&
            bind(statement, first + 2, doc.getDate()) &&
            bind(statement, first + 3, doc.getFilePath());
    }

    bool writeDocument(const char* sql, const Document& doc, const Document* previous = nullptr) {
        lastError.clear();
        sqlite3_stmt* statement = nullptr;
        if (prepare(db, sql, -1, &statement, nullptr) != ok) return fail();
        const bool written = bindDocument(statement, doc) &&
            (!previous || bindDocument(statement, *previous, 5)) && step(statement) == done;
        if (!written) fail();
        finalize(statement);
        if (!written) return false;
        if (changes(db) == 1) { fullTextDirty = true; return true; }
        lastError = L"Карточка не найдена в базе.";
        return false;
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
            !finalize || !bindText || !column || !errorMessage || !changes) {
            lastError = L"SQLite Windows недоступна.";
            return false;
        }
        if (open16(path.c_str(), &db) != ok) {
            if (db) return fail();
            lastError = L"Не удалось создать соединение SQLite.";
            return false;
        }

        std::wstring integrity, version;
        if (!scalar("PRAGMA quick_check(1);", integrity)) return false;
        if (integrity != L"ok") {
            lastError = L"SQLite: обнаружено нарушение целостности. Восстановите резервную копию.";
            return false;
        }
        if (!scalar("PRAGMA user_version;", version)) return false;
        if (version != L"0" && version != L"1") {
            lastError = L"Версия схемы SQLite не поддерживается этой версией приложения.";
            return false;
        }

        // The application holds an exclusive lock to prevent stale in-memory
        // registries from overwriting one another in different processes.
        if (!execute("PRAGMA locking_mode=EXCLUSIVE; BEGIN EXCLUSIVE;")) return false;
        if (!execute("CREATE TABLE IF NOT EXISTS documents ("
                     "id INTEGER PRIMARY KEY, name TEXT NOT NULL CHECK(length(name)>0), "
                     "author TEXT NOT NULL, issued TEXT NOT NULL, "
                     "file_path TEXT NOT NULL CHECK(length(file_path)>0), "
                     "UNIQUE(name, author, issued, file_path)); PRAGMA user_version=1; COMMIT;")) {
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

    bool insertDocument(const Document& doc) {
        return writeDocument("INSERT INTO documents(name, author, issued, file_path) "
                             "VALUES(?1, ?2, ?3, ?4);", doc);
    }

    bool updateDocument(const Document& previous, const Document& doc) {
        return writeDocument("UPDATE documents SET name=?1, author=?2, issued=?3, file_path=?4 "
                             "WHERE name=?5 AND author=?6 AND issued=?7 AND file_path=?8;",
                             doc, &previous);
    }

    bool deleteDocument(const Document& doc) {
        return writeDocument("DELETE FROM documents "
                             "WHERE name=?1 AND author=?2 AND issued=?3 AND file_path=?4;", doc);
    }

    // The full-text index is disposable and session-local. Windows SQLite may
    // support FTS4 rather than FTS5; either way the registry schema stays portable.
    bool fullTextSearch(const std::wstring& phrase, std::vector<Document>& results) {
        if (!fullTextReady) {
            if (!execute("CREATE VIRTUAL TABLE temp.search_docs USING fts5(name,author,issued,file_path,tokenize='unicode61');")) {
                if (!execute("CREATE VIRTUAL TABLE temp.search_docs USING fts4(name,author,issued,file_path,tokenize=unicode61);"))
                    return false;
            }
            fullTextReady = true;
        }
        if (fullTextDirty) {
            if (!execute("BEGIN; DELETE FROM temp.search_docs; "
                         "INSERT INTO temp.search_docs(rowid,name,author,issued,file_path) "
                         "SELECT id,name,author,issued,file_path FROM documents; COMMIT;")) {
                exec(db,"ROLLBACK;",nullptr,nullptr,nullptr);
                return false;
            }
            fullTextDirty = false;
        }
        std::wstring quoted = L"\"";
        for (auto ch : phrase) {
            if (ch == L'\"') quoted += L'\"';
            quoted += ch;
        }
        quoted += L'\"';
        sqlite3_stmt* statement = nullptr;
        if (prepare(db, "SELECT name,author,issued,file_path FROM temp.search_docs "
                        "WHERE search_docs MATCH ?1 ORDER BY rowid;",
                    -1,&statement,nullptr) != ok) return fail();
        std::vector<Document> loaded;
        int result = bind(statement,1,quoted) ? step(statement) : -1;
        while (result == row) {
            loaded.emplace_back(readText(statement,0),readText(statement,1),
                                readText(statement,2),readText(statement,3));
            result = step(statement);
        }
        if (result != done) fail();
        finalize(statement);
        if (result != done) return false;
        results.swap(loaded);
        lastError.clear();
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
                if (!bindDocument(statement, doc) ||
                    step(statement) != done || reset(statement) != ok) {
                    written = fail();
                    break;
                }
            }
        }
        if (statement) finalize(statement);
        if (written && execute("COMMIT;")) { fullTextDirty = true; return true; }
        exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
        return false;
    }
};
