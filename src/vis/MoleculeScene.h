// Visualization: the atoms in their box as an Open Inventor scene graph.
//
//   root
//    +- fit      a scale that keeps the box the same size on the screen
//    +- box      the edges of the simulation cell
//    +- atoms    one sphere per atom, each with its own colour
//
// The scene is always one unit wide, whatever the box length is: when the
// density changes, the atoms grow or shrink instead of the box.  A camera that
// has been set once therefore stays right.
//
// This class only needs Coin.  Put root() in an SoQtExaminerViewer to look at
// it (MoleculeViewer does that), or render it to a picture (OffscreenRenderer).
//
// It is not thread safe, like all of Open Inventor: call it from the thread
// that draws, with a copy of the positions (Run::snapshot(), Run::lastFrame()).
#ifndef MOLECULESCENE_H
#define MOLECULESCENE_H
#include <Eigen/Dense>
#include <array>
#include <vector>

class SoBaseColor;
class SoComplexity;
class SoCoordinate3;
class SoLineSet;
class SoNode;
class SoCube;
class SoMaterial;
class SoScale;
class SoSeparator;
class SoSphere;
class SoTranslation;

class MoleculeScene {
public:
    using Colour = std::array<float, 3>;   // red, green, blue from 0 to 1

    MoleculeScene();
    ~MoleculeScene();
    MoleculeScene(const MoleculeScene&) = delete;
    MoleculeScene& operator=(const MoleculeScene&) = delete;

    SoSeparator* root() const { return _root; }

    // Shows these positions (0 <= x, y, z < boxLength), centred on the origin.
    // The picture is scaled so that the reference length (below) is one unit.
    void showAtoms(const std::vector<Eigen::Vector3d>& positions, double boxLength);

    // The scale of the picture.  Atoms are drawn at their true size, a sphere
    // of diameter sigma, and the picture is not refitted when the box changes:
    // a box that is squeezed is seen to shrink round atoms that stay as they
    // are.  The picture is fitted to the reference length, which is the
    // largest box shown since forgetScale(), or the length given here (for a
    // film, the largest box of all its frames; 0 goes back to following).
    void setReferenceLength(double length);
    void forgetScale();
    double referenceLength() const { return _reference > 0 ? _reference : _largest; }

    // One colour per atom.  With an empty list the atoms get the plain look:
    // all alike, except eight that are marked so the eye can follow them.
    void colourAtoms(const std::vector<Colour>& colours);

    // Radius of the spheres in sigma.  0.5 makes atoms at r = sigma touch.
    void setAtomRadius(double radius);
    double atomRadius() const;

    void setBoxColour(const Colour& colour);

    // The probe: one atom singled out.  It is drawn white and glows, the
    // others stand back, and the way it has come can be drawn as
    // a line (positions in the box, oldest first; a step across the edge of
    // the box breaks the line).  -1 selects none.
    void select(int atom);
    int selected() const { return _selected; }
    void setTrail(const std::vector<Eigen::Vector3d>& positions);
    int trailPieces() const;   // the number of unbroken lines the trail is drawn as

    // The scale bar: a white line along a lower edge of what is shown, part of
    // the scene, so that it turns and zooms with the atoms and is right at any
    // magnification.  Its length is a round number of nanometres (1, 2, 5, ...
    // times a power of ten), the largest that is at most half of what the
    // picture is scaled to show (so it keeps its length while a box shrinks); here
    // it is given in sigma (0.3405 nm).
    double scaleBar() const { return _bar; }
    static double roundLength(double nanometres);   // the largest of 1, 2, 5 x 10^k that is not more

    // Which atom is drawn at this point of a picture of the given size, seen
    // through the camera in `scene` (this scene with a camera, from
    // withCamera() or from a viewer).  The point is in pixels from the lower
    // left corner.  -1 if there is none; an image counts as its atom.
    int pick(SoNode* scene, int width, int height, int x, int y, double radius = 4.0) const;   // radius: how far off, in pixels, still counts

    // How bright everything is drawn: 1 as it is, less to let the picture
    // stand back (while something else on the page is being pointed at)
    void setBrightness(double brightness);
    double brightness() const { return _brightness; }

    // The periodic images.  The box that is simulated stands for an endless
    // repetition of itself.  With 3 boxes a side the 26 copies that touch it
    // are drawn round it, dimmer, with a second frame round all 27; with 5 a
    // side there are 125 boxes, and so on for any odd number.  Atoms that
    // leave the box on one side are then seen to walk into the copy there,
    // while their own copy comes in from the other side.  1 is the box alone.
    void setImages(int boxesASide);
    int images() const { return int(_side); }

    unsigned int atoms() const { return static_cast<unsigned int>(_places.size() / _copies); }   // not counting images
    double boxLength() const { return _boxLength; }

    // A scene with a camera and two lights around this one, for rendering to
    // a picture.  The camera looks at the box from the given direction
    // (degrees).  The caller unrefs the result.
    SoSeparator* withCamera(double azimuth = 32.0, double elevation = 22.0) const;

private:
    void rebuild(unsigned int n);

    SoSeparator* _root;
    SoScale* _fit;
    SoSeparator* _atoms;
    SoBaseColor* _boxColour;
    SoCube* _box;
    SoCube* _outer;             // the frame round the box and its images
    SoComplexity* _smoothness;
    int _selected = -1;
    SoCoordinate3* _trailPoints;
    SoLineSet* _trailLines;
    SoCoordinate3* _barPoints;  // the scale bar: a line with a tick at each end
    SoLineSet* _barStrokes;     // empty until the bar has its points
    SoBaseColor* _barColour;
    double _bar = 0;            // its length in sigma
    void placeBar();
    double _brightness = 1.0;
    std::vector<Colour> _colours;   // as they were last given, to draw them again at another brightness
    Colour _boxShade = {0.25f, 0.35f, 0.75f};
    unsigned int _side = 1;     // boxes along each side: 1, 3, 5, ...
    unsigned int _copies = 1;   // boxes in all, _side cubed
    SoSphere* _sphere;
    std::vector<SoTranslation*> _places;
    std::vector<SoMaterial*> _materials;
    double _boxLength = 0;
    double _reference = 0;      // the length the picture is fitted to, if it has been given
    double _largest = 0;        // the largest box shown so far
    double _fitted = 0;         // the length the picture is fitted to at this moment
    bool _plain = true;
};

#endif
