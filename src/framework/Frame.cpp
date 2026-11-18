#include "Frame.h"
#include <cstdint>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace {

const char MAGIC[8] = {'A', 'R', 'G', 'O', 'N', 'F', 'R', '1'};

template <class T>
void put(std::ostream& out, const T& value) {
    out.write(reinterpret_cast<const char*>(&value), sizeof value);
}

template <class T>
T get(std::istream& in) {
    T value;
    in.read(reinterpret_cast<char*>(&value), sizeof value);
    if (!in) throw std::runtime_error("the frame file ends too early");
    return value;
}

template <class T>
void putAll(std::ostream& out, const std::vector<T>& values) {
    put<std::uint32_t>(out, static_cast<std::uint32_t>(values.size()));
    if (!values.empty()) out.write(reinterpret_cast<const char*>(values.data()), std::streamsize(values.size() * sizeof(T)));
}

template <class T>
std::vector<T> getAll(std::istream& in) {
    std::uint32_t n = get<std::uint32_t>(in);
    if (n > 50000000u) throw std::runtime_error("the frame file is damaged");
    std::vector<T> values(n);
    if (n > 0) in.read(reinterpret_cast<char*>(values.data()), std::streamsize(n * sizeof(T)));
    if (!in) throw std::runtime_error("the frame file ends too early");
    return values;
}

// the numbers of a Sample, in a fixed order
const int SAMPLE_VALUES = 16;

void putSample(std::ostream& out, const Sample& s) {
    const double values[SAMPLE_VALUES] = {double(s.step), s.time, s.temperature, s.kinetic, s.potential, s.virial,
                                          s.pressure, s.energyCorrection, s.pressureCorrection, s.acceptance, s.stepSize,
                                          s.production ? 1.0 : 0.0, s.density, s.wanted, s.order, s.neighbours};
    out.write(reinterpret_cast<const char*>(values), sizeof values);
}

Sample getSample(std::istream& in) {
    double v[SAMPLE_VALUES];
    in.read(reinterpret_cast<char*>(v), sizeof v);
    if (!in) throw std::runtime_error("the frame file ends too early");
    Sample s;
    s.step = static_cast<unsigned long>(v[0]);
    s.time = v[1];
    s.temperature = v[2];
    s.kinetic = v[3];
    s.potential = v[4];
    s.virial = v[5];
    s.pressure = v[6];
    s.energyCorrection = v[7];
    s.pressureCorrection = v[8];
    s.acceptance = v[9];
    s.stepSize = v[10];
    s.production = v[11] > 0.5;
    s.density = v[12];
    s.wanted = v[13];
    s.order = v[14];
    s.neighbours = v[15];
    return s;
}

}   // namespace

void writeFrames(const std::string& path, const std::vector<Frame>& frames) {
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("cannot write " + path);
    out.write(MAGIC, sizeof MAGIC);
    put<std::uint32_t>(out, static_cast<std::uint32_t>(frames.size()));
    for (const Frame& f : frames) {
        putSample(out, f.sample);
        put<double>(out, f.boxLength);
        put<double>(out, f.gBin);
        std::vector<float> xyz;
        xyz.reserve(3 * f.positions.size());
        for (const System::Vector& p : f.positions)
            for (int k = 0; k < 3; ++k) xyz.push_back(static_cast<float>(p[k]));
        putAll(out, xyz);
        putAll(out, f.speed2);
        putAll(out, f.travel);
        putAll(out, f.neighbours);
        putAll(out, f.g);
    }
    if (!out) throw std::runtime_error("cannot write " + path);
}

std::vector<Frame> readFrames(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path);
    char magic[sizeof MAGIC];
    in.read(magic, sizeof magic);
    if (!in || std::memcmp(magic, MAGIC, sizeof MAGIC) != 0) throw std::runtime_error(path + " is not a file of frames");
    std::uint32_t count = get<std::uint32_t>(in);
    if (count > 1000000u) throw std::runtime_error("the frame file is damaged");
    std::vector<Frame> frames(count);
    for (Frame& f : frames) {
        f.sample = getSample(in);
        f.boxLength = get<double>(in);
        f.gBin = get<double>(in);
        std::vector<float> xyz = getAll<float>(in);
        f.positions.resize(xyz.size() / 3);
        for (size_t i = 0; i < f.positions.size(); ++i) f.positions[i] = System::Vector(xyz[3 * i], xyz[3 * i + 1], xyz[3 * i + 2]);
        f.speed2 = getAll<float>(in);
        f.travel = getAll<float>(in);
        f.neighbours = getAll<unsigned char>(in);
        f.g = getAll<float>(in);
    }
    return frames;
}

void writeFramesAsXYZ(const std::string& path, const std::vector<Frame>& frames) {
    std::ofstream out(path);
    if (!out) throw std::runtime_error("cannot write " + path);
    char line[400];
    for (const Frame& frame : frames) {
        const double L = frame.boxLength;
        const size_t n = frame.positions.size();
        std::snprintf(line, sizeof line,
                      "%zu\nLattice=\"%.8f 0 0 0 %.8f 0 0 0 %.8f\" Properties=species:S:1:pos:R:3:travel:R:1:neighbours:I:1 "
                      "pbc=\"T T T\" step=%lu time=%.4f temperature=%.6f density=%.6f order=%.4f units=Lennard-Jones\n",
                      n, L, L, L, frame.sample.step, frame.sample.time, frame.sample.temperature, frame.sample.density, frame.sample.order);
        out << line;
        for (size_t i = 0; i < n; ++i) {
            const System::Vector& r = frame.positions[i];
            std::snprintf(line, sizeof line, "Ar %.5f %.5f %.5f %.4f %d\n", r[0], r[1], r[2],
                          i < frame.travel.size() ? double(frame.travel[i]) : 0.0, i < frame.neighbours.size() ? int(frame.neighbours[i]) : 0);
            out << line;
        }
    }
    if (!out) throw std::runtime_error("cannot write " + path);
}
