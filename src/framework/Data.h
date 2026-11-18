// Reads back what the programs have written, for analysis afterwards.
//
//   Table series = readTable("results/production/liquid-md/series.dat");
//   const std::vector<double>& pressure = series["P"];                 // every sample
//   std::vector<double> measured = series.where("production", "P");    // without the warm-up
//
//   Table g = readTable("results/production/liquid-md/rdf.dat");       // g["r"], g["g"]
//
//   for (const Record& run : readSummaryTable("results/production/summary.csv"))
//       std::cout << run.name << "  " << run["U"] << " +- " << run["U_err"] << "\n";
//
//   Snapshot last = readConfiguration("results/production/liquid-md/final.xyz");
//   std::vector<Frame> film = readFrames("results/processes/melt/frames.bin");   // see Frame.h
//
// Everything is in Lennard-Jones units; Units.h turns them into those of argon.
// The readers throw std::runtime_error, with the file and the line, when a
// file is missing or not what it should be.
#ifndef DATA_H
#define DATA_H
#include "Run.h"
#include <map>
#include <string>
#include <vector>

// Columns of numbers with names: series.dat, rdf.dat, autocorrelation.dat
class Table {
public:
    Table() = default;
    Table(std::vector<std::string> names, std::vector<std::vector<double>> columns);

    size_t rows() const { return _columns.empty() ? 0 : _columns.front().size(); }
    const std::vector<std::string>& names() const { return _names; }
    const std::vector<std::vector<double>>& columns() const { return _columns; }
    bool has(const std::string& name) const;

    // A column by its name.  A name that is not there throws std::out_of_range
    // with the names that are.
    const std::vector<double>& operator[](const std::string& name) const;

    // The entries of a column in the rows where another column is not zero:
    // where("production", "P") is the pressure without the warm-up.
    std::vector<double> where(const std::string& flag, const std::string& name) const;

private:
    std::vector<std::string> _names;
    std::vector<std::vector<double>> _columns;
};

// A text file of numbers in columns.  Lines that start with # are comments;
// the last of them before the numbers names the columns.
Table readTable(const std::string& path);

// One run in summary.csv: its name, its method, and every number of its row
// under the name the first line of the file gives it (T, T_err, U, U_err, P,
// P_err, Cv, tau, ...).
struct Record {
    std::string name, method;
    std::map<std::string, double> values;

    bool has(const std::string& key) const { return values.count(key) > 0; }
    double operator[](const std::string& key) const;   // throws std::out_of_range naming the key
};

std::vector<Record> readSummaryTable(const std::string& path);
// The run of that name; throws std::out_of_range if there is none
const Record& find(const std::vector<Record>& records, const std::string& name);

// The atoms as writeConfiguration() left them in final.xyz
Snapshot readConfiguration(const std::string& path);

#endif
