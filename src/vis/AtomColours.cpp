#include "AtomColours.h"
#include <algorithm>
#include <cmath>

namespace AtomColours {

namespace {

struct Stop {
    double at;
    MoleculeScene::Colour colour;
};

MoleculeScene::Colour blend(const Stop* stops, int count, double value) {
    if (value <= stops[0].at) return stops[0].colour;
    for (int i = 1; i < count; ++i) {
        if (value <= stops[i].at) {
            float x = float((value - stops[i - 1].at) / (stops[i].at - stops[i - 1].at));
            MoleculeScene::Colour c;
            for (int k = 0; k < 3; ++k) c[k] = stops[i - 1].colour[k] + x * (stops[i].colour[k] - stops[i - 1].colour[k]);
            return c;
        }
    }
    return stops[count - 1].colour;
}

// One hue each, from dark to light: more of the quantity is brighter, as a
// hotter thing glows brighter.  The dark end is light enough to be seen on black.
const Stop SPEED[] = {{0.00, {0.07f, 0.17f, 0.36f}},      // slow: deep blue
                      {0.30, {0.06f, 0.42f, 0.74f}},
                      {0.60, {0.10f, 0.78f, 1.00f}},      // the blue of the display
                      {1.00, {0.94f, 0.99f, 1.00f}}};     // fast: white
const Stop DENSITY[] = {{0.0, {0.22f, 0.25f, 0.31f}},     // alone: grey
                        {0.5, {0.52f, 0.58f, 0.68f}},
                        {1.0, {0.96f, 0.98f, 1.00f}}};    // twelve neighbours: white
const Stop MOTION[] = {{0.00, {0.16f, 0.20f, 0.28f}},     // staying where it is: dark
                       {0.35, {0.12f, 0.50f, 0.66f}},
                       {0.70, {0.20f, 0.86f, 0.96f}},
                       {1.00, {0.96f, 1.00f, 1.00f}}};    // gone far: white

// the value from 0 to 1 that goes with a measured quantity
const double FASTEST = 2.7;      // v^2 / 3 at the white end (the mean of v^2 / 3 is T*)
const double CROWDED = 12.0;     // neighbours at the white end
const double FARTHEST = 1.5;     // sigma travelled at the white end

}   // namespace

MoleculeScene::Colour scale(Colouring mode, double value) {
    value = std::clamp(value, 0.0, 1.0);
    switch (mode) {
    case Colouring::SPEED: return blend(SPEED, 4, value);
    case Colouring::DENSITY: return blend(DENSITY, 3, value);
    case Colouring::MOTION: return blend(MOTION, 4, value);
    case Colouring::PLAIN: break;
    }
    return {0.55f, 0.65f, 0.85f};
}

const char* lowLabel(Colouring mode) {
    switch (mode) {
    case Colouring::SPEED: return "low speed";
    case Colouring::DENSITY: return "isolated";
    case Colouring::MOTION: return "localised";
    case Colouring::PLAIN: break;
    }
    return "";
}

const char* highLabel(Colouring mode) {
    switch (mode) {
    case Colouring::SPEED: return "high speed";
    case Colouring::DENSITY: return "fully coordinated";
    case Colouring::MOTION: return "diffusing";
    case Colouring::PLAIN: break;
    }
    return "";
}

const char* name(Colouring mode) {
    switch (mode) {
    case Colouring::SPEED: return "speed";
    case Colouring::DENSITY: return "neighbours";
    case Colouring::MOTION: return "motion";
    case Colouring::PLAIN: break;
    }
    return "plain";
}

std::vector<MoleculeScene::Colour> of(const Frame& frame, Colouring mode) {
    const size_t n = frame.positions.size();
    std::vector<MoleculeScene::Colour> colours;
    if (mode == Colouring::SPEED && frame.speed2.size() == n) {
        colours.reserve(n);
        for (float v2 : frame.speed2) colours.push_back(scale(mode, v2 / 3.0 / FASTEST));
    } else if (mode == Colouring::DENSITY && frame.neighbours.size() == n) {
        colours.reserve(n);
        for (unsigned char count : frame.neighbours) colours.push_back(scale(mode, count / CROWDED));
    } else if (mode == Colouring::MOTION && frame.travel.size() == n) {
        colours.reserve(n);
        for (float d : frame.travel) colours.push_back(scale(mode, d / FARTHEST));
    }
    return colours;
}

}   // namespace AtomColours
