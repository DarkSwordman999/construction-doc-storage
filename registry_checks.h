#pragma once

// Runs with the release EXE and an empty scratch directory supplied by the caller.
int RunRegistryChecks(const std::filesystem::path& source, const std::filesystem::path& scratch) {
    auto check = [](bool condition, const char* message) {
        if (!condition) throw std::runtime_error(message);
        std::cout << "OK: " << message << '\n';
    };

    const auto path = scratch / L"registry.sqlite3";
    const auto bad = scratch / L"broken.csv";
    const auto exported = scratch / L"export.csv";
    const std::wstring url = L"https://highways.fhwa.dot.gov/federal-lands/std-drawings/Std157-4.pdf";
    const Document edited(L"157-4 Sediment Trap", L"FHWA / Federal Lands Highway",
                          L"2024-01 (сверено)", url);
    try {
        check(std::filesystem::is_empty(scratch), "scratch directory is empty");
        {
            DocumentStorage registry;
            check(registry.openDatabase(path.wstring()), "SQLite database opens");
            {
                DocumentStorage second;
                check(!second.openDatabase(path.wstring()), "second writer cannot overwrite the registry");
            }
            check(registry.loadFromFile(source.wstring()), "official catalog imports");
            check(registry.getTotalDocumentCount() == 16, "16 FHWA drawings are stored");
            const Document added(L"Проверка добавления", L"Тест", L"2026-01", L"test.pdf");
            check(registry.addDocument(added) && registry.getTotalDocumentCount() == 17,
                  "single document can be added");
            check(!registry.addDocument(added), "duplicate add is rejected");
            registry.searchDocuments(L"ПРОВЕРКА ДОБАВЛЕНИЯ");
            check(registry.getDocumentCount() == 1 && registry.deleteDocument(0) &&
                  registry.getTotalDocumentCount() == 16, "new document can be found and deleted");
            check(registry.loadFromFile(source.wstring(), false) &&
                  registry.getTotalDocumentCount() == 16, "repeat import adds no duplicates");

            for (const auto& query : {L"157-4 Sediment Trap", L"sediment", L"SEDIMANT TRAP"}) {
                registry.searchDocuments(query);
                check(registry.getDocumentCount() > 0 && registry.getDocument(0).getFilePath() == url,
                      "exact, fragment or typo search finds drawing 157-4 first");
            }
            registry.searchDocuments(L"fts:Sediment Trap");
            check(registry.getDocumentCount() == 1 && registry.getDocument(0).getFilePath() == url,
                  "full-text phrase search finds the official drawing");
            registry.searchDocuments(L"fts:SEDIMANT TRAP");
            check(registry.getDocumentCount() == 0, "full-text mode does not silently match a typo");
            const Document ftsItem(L"Уникальный полнотекстовый тест", L"Тест", L"2026-01", L"fts.pdf");
            check(registry.addDocument(ftsItem), "add after building full-text index");
            registry.searchDocuments(L"fts:полнотекстовый тест");
            check(registry.getDocumentCount() == 1 && registry.deleteDocument(0),
                  "full-text index sees new records and permits deletion");
            check(registry.getDocumentCount() == 0, "full-text index refreshes after deletion");
            registry.searchDocuments(L"query without any matching document");
            check(registry.getDocumentCount() == 0, "unrelated query gives no results");
            registry.searchDocuments(L"SEDIMANT TRAP");
            check(registry.editDocument(0, edited), "edit from filtered results saves the selected row");

            {
                std::ofstream file(bad, std::ios::binary);
                file << edited.toString() << "\nmalformed row\n";
            }
            check(!registry.loadFromFile(bad.wstring()) && registry.getTotalDocumentCount() == 16,
                  "malformed import cannot replace the existing registry");
            check(registry.saveToFile(exported.wstring()), "registry exports as UTF-8");
        }
        {
            DocumentStorage reopened;
            check(reopened.openDatabase(path.wstring()) && reopened.getTotalDocumentCount() == 16,
                  "reopening the database restores all rows");
            reopened.searchDocuments(L"sedimant trap");
            check(reopened.getDocument(0) == edited, "edited Cyrillic field persists after reopening");
            check(reopened.deleteDocument(0) && reopened.getTotalDocumentCount() == 15,
                  "delete from filtered results updates storage");
        }
        {
            DocumentStorage reopened;
            check(reopened.openDatabase(path.wstring()) && reopened.getTotalDocumentCount() == 15,
                  "deleted row stays deleted after reopening");
            check(reopened.loadFromFile(exported.wstring()) && reopened.getTotalDocumentCount() == 16,
                  "export can restore the full catalog");
        }
        {
            const auto corrupt = scratch / L"invalid.sqlite3";
            std::ofstream file(corrupt,std::ios::binary);
            file << "Not a SQLite database";
            file.close();
            DocumentStorage invalid;
            check(!invalid.openDatabase(corrupt.wstring()), "corrupted SQLite is rejected without replacing the file");
            std::ifstream verify(corrupt,std::ios::binary);
            std::string contents((std::istreambuf_iterator<char>(verify)),std::istreambuf_iterator<char>());
            check(contents == "Not a SQLite database", "corrupt file is left intact for recovery");
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
