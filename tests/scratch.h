#pragma once
// A folder for the files of one test, and a journal that can be read back.
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "journal.h"

struct Scratch {
    std::filesystem::path dir;

    explicit Scratch(const std::string& name) : dir(std::filesystem::temp_directory_path() / ("RestlessGambler-test-" + name)) {
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
    }
    ~Scratch() {
        std::error_code ignored;
        std::filesystem::remove_all(dir, ignored);
    }
    Scratch(const Scratch&) = delete;
    Scratch& operator=(const Scratch&) = delete;

    std::vector<std::string> lines(const std::string& file) const {
        std::vector<std::string> all;
        std::ifstream in(dir / file, std::ios::binary);
        for (std::string line; std::getline(in, line);) all.push_back(line);
        return all;
    }
};

// What a test wrote to its journal: the text without the first line and without the times.
struct TestJournal {
    Scratch folder;
    rg::Journal journal;

    explicit TestJournal(const std::string& name) : folder(name) { journal.open(folder.dir.wstring(), "1.2.3.4"); }

    std::vector<std::string> lines() const {
        std::vector<std::string> all = folder.lines("RestlessGambler.log");
        if (!all.empty()) all.erase(all.begin());
        for (std::string& line : all) line.erase(0, std::string("00:00:00.000  ").size());
        return all;
    }
    int count(std::string_view part) const {   // lines with this text in them
        int n = 0;
        for (const std::string& line : lines()) n += line.find(part) != std::string::npos;
        return n;
    }
    std::string last() const {
        const auto all = lines();
        return all.empty() ? "" : all.back();
    }
};
