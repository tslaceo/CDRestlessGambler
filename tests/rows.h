#pragma once
// Test data: tests/data/NAME.txt, one row of plain numbers per line.
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

inline std::vector<std::vector<double>> rowsOf(const std::string& name) {
    std::vector<std::vector<double>> rows;
    std::ifstream file("tests/data/" + name + ".txt");
    for (std::string line; std::getline(file, line);) {
        std::istringstream text(line);
        std::vector<double>& row = rows.emplace_back();
        for (double v; text >> v;) row.push_back(v);
    }
    return rows;
}

// Takes the numbers of a row one after another.
struct Row {
    const std::vector<double>& numbers;
    size_t at = 0;
    template <class T = int>
    T next() { return static_cast<T>(numbers.at(at++)); }
    bool finished() const { return at == numbers.size(); }
};
