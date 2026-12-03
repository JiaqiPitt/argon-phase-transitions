#include "MoleculeScene.h"
#include <algorithm>
#include <Inventor/SoDB.h>
#include <Inventor/nodes/SoBaseColor.h>
#include <Inventor/SbViewportRegion.h>
#include <Inventor/SoPath.h>
#include <Inventor/SoPickedPoint.h>
#include <Inventor/actions/SoRayPickAction.h>
#include <Inventor/nodes/SoComplexity.h>
#include <Inventor/nodes/SoCoordinate3.h>
#include <Inventor/nodes/SoCube.h>
#include <Inventor/nodes/SoDirectionalLight.h>
#include <Inventor/nodes/SoDrawStyle.h>
#include <Inventor/nodes/SoLightModel.h>
#include <Inventor/nodes/SoLineSet.h>
#include <Inventor/nodes/SoPickStyle.h>
#include <Inventor/nodes/SoMaterial.h>
#include <Inventor/nodes/SoPerspectiveCamera.h>
#include <Inventor/nodes/SoScale.h>
#include <Inventor/nodes/SoSeparator.h>
#include <Inventor/nodes/SoSphere.h>
#include <Inventor/nodes/SoTranslation.h>
#include <cmath>

namespace {

const MoleculeScene::Colour PLAIN = {0.55f, 0.65f, 0.85f};
const MoleculeScene::Colour MARKED = {0.95f, 0.45f, 0.10f};

void paint(SoMaterial* material, const MoleculeScene::Colour& c, float glow = 0.0f) {
    material->diffuseColor.setValue(c[0], c[1], c[2]);
    material->ambientColor.setValue(0.35f * c[0], 0.35f * c[1], 0.35f * c[2]);
    material->emissiveColor.setValue(glow * c[0], glow * c[1], glow * c[2]);
}

}   // namespace

MoleculeScene::MoleculeScene() {
    if (!SoDB::isInitialized()) SoDB::init();   // a viewer has done this already; a picture maker has not
    _root = new SoSeparator;
    _root->ref();
    _fit = new SoScale;
    _root->addChild(_fit);

    // the cell: a cube drawn as lines, not lit, and not something to pick
    SoSeparator* box = new SoSeparator;
    SoPickStyle* untouchable = new SoPickStyle;
    untouchable->style = SoPickStyle::UNPICKABLE;
    box->addChild(untouchable);
    SoLightModel* flat = new SoLightModel;
    flat->model = SoLightModel::BASE_COLOR;
    SoDrawStyle* lines = new SoDrawStyle;
    lines->style = SoDrawStyle::LINES;
    lines->lineWidth = 2;
    _boxColour = new SoBaseColor;
    _boxColour->rgb.setValue(0.25f, 0.35f, 0.75f);
    _box = new SoCube;
    box->addChild(flat);
    box->addChild(lines);
    box->addChild(_boxColour);
    box->addChild(_box);
    // a fainter frame for the box together with its images; without them it lies on the first
    SoBaseColor* faint = new SoBaseColor;
    faint->rgb.setValue(0.22f, 0.25f, 0.32f);
    SoDrawStyle* thin = new SoDrawStyle;
    thin->style = SoDrawStyle::LINES;
    thin->lineWidth = 1;
    _outer = new SoCube;
    box->addChild(faint);
    box->addChild(thin);
    box->addChild(_outer);
    _root->addChild(box);

    // the scale bar: three strokes, white, not lit, not to be picked
    SoSeparator* bar = new SoSeparator;
    SoPickStyle* past = new SoPickStyle;
    past->style = SoPickStyle::UNPICKABLE;
    SoLightModel* unlit = new SoLightModel;
    unlit->model = SoLightModel::BASE_COLOR;
    _barColour = new SoBaseColor;
    _barColour->rgb.setValue(0.93f, 0.94f, 0.96f);
    SoDrawStyle* firm = new SoDrawStyle;
    firm->lineWidth = 2.5f;
    _barPoints = new SoCoordinate3;
    _barPoints->point.setNum(0);
    _barStrokes = new SoLineSet;
    _barStrokes->numVertices.setNum(0);   // no lines before there are points: Coin would read past them
    bar->addChild(past);
    bar->addChild(unlit);
    bar->addChild(_barColour);
    bar->addChild(firm);
    bar->addChild(_barPoints);
    bar->addChild(_barStrokes);
    _root->addChild(bar);

    // the way the probed atom has come: a line, empty until there is one
    SoSeparator* trail = new SoSeparator;
    SoPickStyle* through = new SoPickStyle;
    through->style = SoPickStyle::UNPICKABLE;
    SoLightModel* plain = new SoLightModel;
    plain->model = SoLightModel::BASE_COLOR;
    SoBaseColor* signal = new SoBaseColor;
    signal->rgb.setValue(0.0f, 0.77f, 1.0f);
    SoDrawStyle* stroke = new SoDrawStyle;
    stroke->lineWidth = 2.5f;
    _trailPoints = new SoCoordinate3;
    _trailLines = new SoLineSet;
    _trailLines->numVertices.setNum(0);
    trail->addChild(through);
    trail->addChild(plain);
    trail->addChild(signal);
    trail->addChild(stroke);
    trail->addChild(_trailPoints);
    trail->addChild(_trailLines);
    _root->addChild(trail);

    _atoms = new SoSeparator;
    _smoothness = new SoComplexity;
    _smoothness->value = 0.5f;
    _atoms->addChild(_smoothness);
    _root->addChild(_atoms);

    _sphere = new SoSphere;
    _sphere->radius = 0.5f;
    _sphere->ref();
}

MoleculeScene::~MoleculeScene() {
    _sphere->unref();
    _root->unref();
}

// One separator per atom: its material, its place, the shared sphere
void MoleculeScene::rebuild(unsigned int n) {
    while (_atoms->getNumChildren() > 1) _atoms->removeChild(_atoms->getNumChildren() - 1);
    _places.clear();
    _materials.clear();
    for (unsigned int i = 0; i < n; ++i) {
        SoSeparator* atom = new SoSeparator;
        SoMaterial* material = new SoMaterial;
        material->specularColor.setValue(0.45f, 0.45f, 0.45f);
        material->shininess = 0.55f;
        SoTranslation* place = new SoTranslation;
        atom->addChild(material);
        atom->addChild(place);
        atom->addChild(_sphere);
        _atoms->addChild(atom);
        _places.push_back(place);
        _materials.push_back(material);
    }
    _plain = false;
    colourAtoms({});
}

void MoleculeScene::setImages(int boxesASide) {
    unsigned int side = boxesASide < 1 ? 1u : static_cast<unsigned int>(boxesASide);
    if (side % 2 == 0) ++side;   // the box itself sits in the middle
    if (side == _side) return;
    const unsigned int n = atoms();
    _side = side;
    _copies = side * side * side;
    _smoothness->value = side == 1 ? 0.5f : side == 3 ? 0.35f : 0.2f;   // the more spheres, the coarser each
    _boxLength = 0;   // the frames are sized again with the next atoms
    _fitted = 0;
    rebuild(n * _copies);
}

void MoleculeScene::showAtoms(const std::vector<Eigen::Vector3d>& positions, double boxLength) {
    const size_t n = positions.size();
    if (n * _copies != _places.size()) {   // another system: its box sets the scale anew
        rebuild(static_cast<unsigned int>(n * _copies));
        _largest = 0;
    }
    if (boxLength != _boxLength && boxLength > 0) {
        _boxLength = boxLength;
        _box->width = _box->height = _box->depth = static_cast<float>(boxLength);
        _outer->width = _outer->height = _outer->depth = static_cast<float>(_side * boxLength);
    }
    _largest = std::max(_largest, boxLength);
    placeBar();
    const double length = referenceLength() * _side;   // with images there is that much more to see
    if (length > 0 && length != _fitted) {
        _fitted = length;
        const float s = static_cast<float>(1.0 / length);
        _fit->scaleFactor.setValue(s, s, s);
    }
    // the box itself first, then its images, each a whole box length away
    const double half = 0.5 * boxLength;
    size_t place = 0;
    const int reach = int(_side) / 2;
    for (int order = 0; order < 2; ++order)
        for (int dx = -reach; dx <= reach; ++dx)
            for (int dy = -reach; dy <= reach; ++dy)
                for (int dz = -reach; dz <= reach; ++dz) {
                    const bool self = dx == 0 && dy == 0 && dz == 0;
                    if (self != (order == 0)) continue;
                    for (size_t i = 0; i < n; ++i, ++place) {
                        const Eigen::Vector3d& p = positions[i];
                        _places[place]->translation.setValue(float(p[0] - half + dx * boxLength), float(p[1] - half + dy * boxLength),
                                                             float(p[2] - half + dz * boxLength));
                    }
                }
}

void MoleculeScene::colourAtoms(const std::vector<Colour>& colours) {
    const size_t n = _materials.size() / _copies;   // the atoms themselves come first, then their images
    // an image has the colour of its atom, dimmed, so that the box itself stands out
    const float own = float(_brightness), image = 0.42f * own;
    auto shade = [](const Colour& c, float f) { return Colour{f * c[0], f * c[1], f * c[2]}; };
    // with an atom probed, that one is white and glows; the rest stand back
    const bool probing = _selected >= 0 && size_t(_selected) < n;
    auto put = [&](size_t i, const Colour& c) {
        const bool it = probing && i == size_t(_selected);
        const float f = (i < n ? own : image) * (probing && !it ? 0.38f : 1.0f);
        // the probed atom is white and lit from within, whatever its own colour: a slow atom is dark, and would be lost
        if (it) paint(_materials[i], Colour{own, own, own}, 0.6f * own);
        else paint(_materials[i], shade(c, f), 0.0f);
    };
    if (colours.size() == n && n > 0) {
        for (size_t i = 0; i < _materials.size(); ++i) put(i, colours[i % n]);
        _colours = colours;
        _plain = false;
        return;
    }
    if (_plain) return;   // already plain: nothing to redo
    _colours.clear();
    const size_t every = n >= 8 ? n / 8 : 1;
    for (size_t i = 0; i < _materials.size(); ++i) put(i, (i % n) % every == 0 && (i % n) / every < 8 ? MARKED : PLAIN);
    _plain = true;
}

void MoleculeScene::select(int atom) {
    if (atom < 0 || atom >= int(atoms())) atom = -1;
    if (atom == _selected) return;
    _selected = atom;
    if (atom < 0) setTrail({});
    const std::vector<Colour> again = _colours;   // the atoms again, in the colours they had
    _plain = false;
    colourAtoms(again);
}

void MoleculeScene::setTrail(const std::vector<Eigen::Vector3d>& positions) {
    if (positions.size() < 2 || _boxLength <= 0) {
        _trailLines->numVertices.setNum(0);
        return;
    }
    // one line, broken wherever the atom has stepped across the edge of the box and come in on the other side
    const double half = 0.5 * _boxLength;
    std::vector<int32_t> pieces;
    int length = 0;
    _trailPoints->point.setNum(int(positions.size()));
    SbVec3f* points = _trailPoints->point.startEditing();
    for (size_t i = 0; i < positions.size(); ++i) {
        const Eigen::Vector3d& p = positions[i];
        points[i].setValue(float(p[0] - half), float(p[1] - half), float(p[2] - half));
        if (i > 0 && (p - positions[i - 1]).cwiseAbs().maxCoeff() > half) {
            pieces.push_back(length);
            length = 0;
        }
        ++length;
    }
    pieces.push_back(length);
    _trailPoints->point.finishEditing();
    _trailLines->numVertices.setValues(0, int(pieces.size()), pieces.data());
    _trailLines->numVertices.setNum(int(pieces.size()));
}

double MoleculeScene::roundLength(double nanometres) {
    if (!(nanometres > 0)) return 0;
    const double power = std::pow(10.0, std::floor(std::log10(nanometres)));
    const double digits = nanometres / power;
    return (digits >= 5 ? 5 : digits >= 2 ? 2 : 1) * power;
}

// Along the lower front edge of what is shown, a little below it, from the left corner
void MoleculeScene::placeBar() {
    const double SIGMA_NM = 0.3405;
    const double edge = _boxLength * _side;
    if (edge <= 0) return;
    // its length goes by the scale of the picture, not by the box of the moment: while a box
    // is squeezed the picture keeps its scale, and so the bar keeps its length beside it
    const double seen = std::max(edge, referenceLength() * _side);
    _bar = roundLength(0.5 * seen * SIGMA_NM) / SIGMA_NM;
    const float half = float(0.5 * edge), y = -half - float(0.045 * seen), tick = float(0.018 * seen), z = half;
    const float x0 = -half, x1 = -half + float(_bar);
    const float points[6][3] = {{x0, y, z}, {x1, y, z}, {x0, y - tick, z}, {x0, y + tick, z}, {x1, y - tick, z}, {x1, y + tick, z}};
    _barPoints->point.setValues(0, 6, points);
    const int32_t two[3] = {2, 2, 2};
    _barStrokes->numVertices.setValues(0, 3, two);
}

int MoleculeScene::trailPieces() const {
    return _trailLines->numVertices.getNum();
}

int MoleculeScene::pick(SoNode* scene, int width, int height, int x, int y, double radius) const {
    const unsigned int n = atoms();
    if (!scene || n == 0 || width <= 0 || height <= 0) return -1;
    SoRayPickAction ray(SbViewportRegion(static_cast<short>(width), static_cast<short>(height)));
    ray.setPoint(SbVec2s(static_cast<short>(x), static_cast<short>(y)));
    ray.setRadius(float(radius));
    ray.apply(scene);
    const SoPickedPoint* hit = ray.getPickedPoint();
    if (!hit) return -1;
    // the separator of an atom lies on the way to what was hit, right under the group of the atoms
    const SoPath* path = hit->getPath();
    for (int k = 0; k + 1 < path->getLength(); ++k)
        if (path->getNode(k) == _atoms) {
            const int child = _atoms->findChild(path->getNode(k + 1));
            return child >= 1 ? int((child - 1) % int(n)) : -1;   // child 0 is the smoothness of the spheres
        }
    return -1;
}

void MoleculeScene::setBrightness(double brightness) {
    brightness = std::clamp(brightness, 0.0, 1.0);
    if (brightness == _brightness) return;
    _brightness = brightness;
    const float f = float(brightness);
    _boxColour->rgb.setValue(f * _boxShade[0], f * _boxShade[1], f * _boxShade[2]);
    _barColour->rgb.setValue(0.93f * f, 0.94f * f, 0.96f * f);
    // the atoms again, in the colours they had
    const std::vector<Colour> again = _colours;
    _plain = false;
    colourAtoms(again);
}

void MoleculeScene::setAtomRadius(double radius) {
    if (std::fabs(_sphere->radius.getValue() - float(radius)) > 1e-6f) _sphere->radius = static_cast<float>(radius);
}

double MoleculeScene::atomRadius() const {
    return _sphere->radius.getValue();
}

void MoleculeScene::setBoxColour(const Colour& colour) {
    _boxShade = colour;
    const float f = float(_brightness);
    _boxColour->rgb.setValue(f * colour[0], f * colour[1], f * colour[2]);
}

void MoleculeScene::setReferenceLength(double length) {
    _reference = length > 0 ? length : 0;
}

void MoleculeScene::forgetScale() {
    _reference = 0;
    _largest = 0;
}

SoSeparator* MoleculeScene::withCamera(double azimuth, double elevation) const {
    const double a = azimuth * M_PI / 180, e = elevation * M_PI / 180, distance = 3.0;   // as near as the corners of the box allow
    SoSeparator* stage = new SoSeparator;
    stage->ref();
    SoPerspectiveCamera* camera = new SoPerspectiveCamera;
    camera->position.setValue(float(distance * std::cos(e) * std::sin(a)), float(distance * std::sin(e)),
                              float(distance * std::cos(e) * std::cos(a)));
    camera->pointAt(SbVec3f(0, -0.03f, 0));
    camera->heightAngle = 0.52f;
    camera->nearDistance = 0.5f;
    camera->farDistance = 8.0f;
    // the lights come with the camera, like the headlight of a viewer
    SoDirectionalLight* sun = new SoDirectionalLight;
    sun->direction.setValue(float(-std::sin(a + 0.6)), -0.75f, float(-std::cos(a + 0.6)));
    SoDirectionalLight* fill = new SoDirectionalLight;
    fill->direction.setValue(float(-std::sin(a - 0.9)), -0.1f, float(-std::cos(a - 0.9)));
    fill->intensity = 0.4f;
    stage->addChild(camera);
    stage->addChild(sun);
    stage->addChild(fill);
    stage->addChild(_root);
    return stage;
}
