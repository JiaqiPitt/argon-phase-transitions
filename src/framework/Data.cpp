#include "Data.h"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace {

std::string at(const std::string& path, size_t line) {
    return path + ", line " + std::to_string(line);
}

// A number, all of the word and nothing else
bool number(const std::string& word, double& value) {
    if (word.empty()) return false;
    char* end = nullptr;
    value = std::strtod(word.c_str(), &end);
    return end == word.c_str() + word.size();
}

std::vector<std::string> words(const std::string& line) {
    std::istringstream in(line);
    std::vector<std::string> result;
    for (std::string word; in >> word;) result.push_back(word);
    return result;
}

std::vector<std::string> split(const std::string& line, char separator) {
    std::vector<std::string> result;
    std::string field;
    for (char c : line) {
        if (c == separator) {
            result.push_back(field);
            field.clear();
        } else if (c != '\r') {
            field += c;
        }
    }
    result.push_back(field);
    return result;
}

}   // namespace

// ------------------------------------------------- Table

Table::Table(std::vector<std::string> names, std::vector<std::vector<double>> columns)
    : _names(std::move(names)), _columns(std::move(columns)) {
    if (_names.size() != _columns.size()) throw std::invalid_argument("a table needs one name for every column");
    for (const std::vector<double>& column : _columns)
        if (column.size() != _columns.front().size()) throw std::invalid_argument("the columns of a table are equally long");
}

bool Table::has(const std::string& name) const {
    return std::find(_names.begin(), _names.end(), name) != _names.end();
}

const std::vector<double>& Table::operator[](const std::string& name) const {
    for (size_t i = 0; i < _names.size(); ++i)
        if (_names[i] == name) return _columns[i];
    std::string known;
    for (const std::string& n : _names) known += (known.empty() ? "" : ", ") + n;
    throw std::out_of_range("there is no column " + name + "; the columns are " + known);
}

std::vector<double> Table::where(const std::string& flag, const std::string& name) const {
    const std::vector<double>& chosen = (*this)[flag];
    const std::vector<double>& values = (*this)[name];
    std::vector<double> result;
    for (size_t i = 0; i < values.size(); ++i)
        if (chosen[i] != 0) result.push_back(values[i]);
    return result;
}

Table readTable(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open " + path);
    std::vector<std::string> names;
    std::vector<std::vector<double>> columns;
    std::string line;
    for (size_t count = 1; std::getline(in, line); ++count) {
        if (line.empty() || line == "\r") continue;
        if (line[0] == '#') {
            if (columns.empty()) names = words(line.substr(1));
            continue;
        }
        const std::vector<std::string> fields = words(line);
        if (columns.empty()) columns.resize(fields.size());
        if (fields.size() != columns.size())
            throw std::runtime_error(at(path, count) + ": " + std::to_string(fields.size()) + " numbers where there should be " +
                                     std::to_string(columns.size()));
        for (size_t c = 0; c < fields.size(); ++c) {
            double value;
            if (!number(fields[c], value)) throw std::runtime_error(at(path, count) + ": " + fields[c] + " is not a number");
            columns[c].push_back(value);
        }
    }
    // a file without a line of names: the columns are called 1, 2, 3, ...
    if (names.size() != columns.size()) {
        names.clear();
        for (size_t c = 0; c < columns.size(); ++c) names.push_back(std::to_string(c + 1));
    }
    return Table(std::move(names), std::move(columns));
}

// ------------------------------------------------- Record

double Record::operator[](const std::string& key) const {
    auto found = values.find(key);
    if (found == values.end()) throw std::out_of_range("the summary of " + name + " has no " + key);
    return found->second;
}

std::vector<Record> readSummaryTable(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open " + path);
    std::string line;
    if (!std::getline(in, line)) throw std::runtime_error(path + " is empty");
    const std::vector<std::string> keys = split(line, ',');
    std::vector<Record> records;
    for (size_t count = 2; std::getline(in, line); ++count) {
        if (line.empty() || line == "\r") continue;
        const std::vector<std::string> fields = split(line, ',');
        if (fields.size() != keys.size())
            throw std::runtime_error(at(path, count) + ": " + std::to_string(fields.size()) + " fields where there should be " +
                                     std::to_string(keys.size()));
        Record record;
        for (size_t i = 0; i < keys.size(); ++i) {
            double value;
            if (keys[i] == "name") record.name = fields[i];
            else if (keys[i] == "method") record.method = fields[i];
            else if (number(fields[i], value)) record.values[keys[i]] = value;
            else throw std::runtime_error(at(path, count) + ": " + keys[i] + " is " + fields[i] + ", not a number");
        }
        records.push_back(record);
    }
    return records;
}

const Record& find(const std::vector<Record>& records, const std::string& name) {
    for (const Record& record : records)
        if (record.name == name) return record;
    throw std::out_of_range("there is no run called " + name + " in the summary");
}

// ------------------------------------------------- final.xyz

Snapshot readConfiguration(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open " + path);
    std::string line;
    if (!std::getline(in, line)) throw std::runtime_error(path + " is empty");
    double count;
    if (!number(words(line).empty() ? "" : words(line)[0], count) || count < 0) throw std::runtime_error(at(path, 1) + ": the number of atoms is missing");

    // the comment line holds the box, Lattice="L 0 0 0 L 0 0 0 L", and the step
    if (!std::getline(in, line)) throw std::runtime_error(at(path, 2) + ": the line with the box is missing");
    Snapshot snapshot;
    const size_t lattice = line.find("Lattice=\"");
    if (lattice == std::string::npos || !number(words(line.substr(lattice + 9))[0], snapshot.boxLength) || snapshot.boxLength <= 0)
        throw std::runtime_error(at(path, 2) + ": the box is missing");
    const size_t step = line.find("step=");
    if (step != std::string::npos) snapshot.step = std::strtoul(line.c_str() + step + 5, nullptr, 10);

    for (size_t i = 0; i < size_t(count); ++i) {
        if (!std::getline(in, line)) throw std::runtime_error(path + " ends after " + std::to_string(i) + " of " + std::to_string(size_t(count)) + " atoms");
        const std::vector<std::string> fields = words(line);
        double x[6] = {0, 0, 0, 0, 0, 0};
        if (fields.size() < 4) throw std::runtime_error(at(path, i + 3) + ": an atom needs a name and three coordinates");
        for (size_t k = 1; k < fields.size() && k <= 6; ++k)
            if (!number(fields[k], x[k - 1])) throw std::runtime_error(at(path, i + 3) + ": " + fields[k] + " is not a number");
        snapshot.positions.push_back(System::Vector(x[0], x[1], x[2]));
        snapshot.velocities.push_back(System::Vector(x[3], x[4], x[5]));
    }
    return snapshot;
}
