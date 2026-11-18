// Visualization: what colour each atom gets, from a frame.
//
//   SPEED     by its kinetic energy: deep blue is slow, white is fast.
//             Temperature becomes visible.
//   DENSITY   by the number of atoms within 1.35 sigma: grey is alone (gas),
//             white has a full shell of twelve (liquid or solid).
//   MOTION    by how far it has travelled over the last few t0: dark stays in
//             its cage (solid), bright wanders (liquid, gas).
// In each the scale is one hue from dark to light: more is brighter.
//   PLAIN     all alike.
#ifndef ATOMCOLOURS_H
#define ATOMCOLOURS_H
#include "Frame.h"
#include "MoleculeScene.h"
#include <vector>

enum class Colouring { SPEED, DENSITY, MOTION, PLAIN };

namespace AtomColours {

// The colour scale of a mode, for a value from 0 (left end) to 1 (right end)
MoleculeScene::Colour scale(Colouring mode, double value);

// What the two ends of that scale stand for
const char* lowLabel(Colouring mode);
const char* highLabel(Colouring mode);
const char* name(Colouring mode);

// One colour per atom.  Empty for PLAIN, or if the frame lacks what the mode
// needs (a frame without memory has no travel).
std::vector<MoleculeScene::Colour> of(const Frame& frame, Colouring mode);

}   // namespace AtomColours

#endif
