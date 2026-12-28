#pragma once

#include <chrono>

int RunRegistryBenchmark(const std::filesystem::path& scratch, int rowCount = 10000) {
    using Clock = std::chrono::steady_clock;
    constexpr int repeats = 7;
    const auto path = scratch / L"registry.sqlite3";
    const auto fixture = scratch / L"benchmark.csv";

    auto measure = [](auto&& run) {
        const auto start = Clock::now();
        if (!run()) throw std::runtime_error("Benchmark verification failed");
        return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    };
    auto median = [](std::vector<double> samples) {
        std::sort(samples.begin(), samples.end());
        return samples[samples.size() / 2];
    };
    auto report = [](const char* name, double elapsed) {
        std::cout << name << "=" << std::fixed << std::setprecision(2) << elapsed << '\n';
    };

    try {
        if (rowCount < 2 || rowCount > 1000000) throw std::runtime_error("Invalid benchmark size");
        if (!std::filesystem::is_empty(scratch)) throw std::runtime_error("Scratch directory must be empty");
        {
            std::ofstream file(fixture, std::ios::binary);
            for (int id = 1; id < rowCount; ++id) {
                file << "Design sheet " << id << " section " << (id % 100)
                     << ";Demo engineering team;2026-01;drawings/sheet-" << id << ".pdf\n";
            }
            file << "Sediment Trap Detail;Demo engineering team;2026-01;drawings/sediment.pdf\n";
            file.close();
            if (!file) throw std::runtime_error("Could not write benchmark input");
        }

        {
            DocumentStorage registry;
            if (!registry.openDatabase(path.wstring())) throw std::runtime_error("Could not open database");
            report("import_ms", measure([&] {
                return registry.loadFromFile(fixture.wstring()) && registry.getTotalDocumentCount() == rowCount;
            }));
        }
        std::vector<double> opens, searches, edits, fullTextCold, fullTextWarm;
        for (int run = 0; run < repeats; ++run) {
            DocumentStorage registry;
            opens.push_back(measure([&] {
                return registry.openDatabase(path.wstring()) && registry.getTotalDocumentCount() == rowCount;
            }));
            auto fullTextSearch = [&] {
                registry.searchDocuments(L"fts:Sediment Trap Detail");
                return registry.getDocumentCount() == 1 &&
                    registry.getDocument(0).getName() == L"Sediment Trap Detail";
            };
            fullTextCold.push_back(measure(fullTextSearch));
            fullTextWarm.push_back(measure(fullTextSearch));
            searches.push_back(measure([&] {
                registry.searchDocuments(L"SEDIMANT TRAP DETAIL");
                return registry.getDocumentCount() == 1 &&
                    registry.getDocument(0).getName() == L"Sediment Trap Detail";
            }));
            const auto card = registry.getDocument(0);
            edits.push_back(measure([&] {
                return registry.editDocument(0, Document(card.getName(), card.getAuthor(),
                    L"Revision " + std::to_wstring(run + 1), card.getFilePath()));
            }));
        }

        DocumentStorage reopened;
        if (!reopened.openDatabase(path.wstring()) || reopened.getTotalDocumentCount() != rowCount)
            throw std::runtime_error("Could not reopen all rows");
        reopened.searchDocuments(L"SEDIMANT TRAP DETAIL");
        if (reopened.getDocument(0).getDate() != L"Revision 7")
            throw std::runtime_error("Last edit was not persisted");
        report("reopen_ms_median", median(opens));
        report("typo_search_ms_median", median(searches));
        report("fts_cold_ms_median", median(fullTextCold));
        report("fts_warm_ms_median", median(fullTextWarm));
        report("edit_ms_median", median(edits));
        std::cout << "verified_rows=" << rowCount << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
