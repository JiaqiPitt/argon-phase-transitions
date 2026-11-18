// Writes pictures into an animated GIF.  Qt reads that format but does not
// write it, so here is what it takes: a palette of 255 colours for every
// picture (median cut), only the part of a picture that differs from the one
// before, and the LZW compression of the format.
//
// 255 colours are few for a shaded sphere: where a smooth shading falls into
// one colour of the palette there would be bands.  So such pixels are moved
// a little up or down before they are given their colour, by a pattern that
// depends only on where the pixel is (ordered dithering).  Neighbouring
// colours then mix across the band.  Flat colours, each alone in its place in
// the palette, are left exactly as they are, and since the pattern does not
// change from picture to picture, nothing flickers.
//
//   GifWriter film("melt.gif", 10);      // ten pictures a second
//   film.add(image);                     // as often as there are pictures
//   film.finish();
#ifndef GIFWRITER_H
#define GIFWRITER_H
#include <QImage>
#include <QString>
#include <cstdint>
#include <fstream>
#include <vector>

class GifWriter {
public:
    // The film starts again by itself, after resting on its last picture for
    // restAtEnd seconds.  Throws std::runtime_error if the file cannot be made.
    GifWriter(const QString& path, double picturesPerSecond, double restAtEnd = 2.5);
    ~GifWriter();   // finishes the file if that has not been done
    GifWriter(const GifWriter&) = delete;
    GifWriter& operator=(const GifWriter&) = delete;

    // All pictures have the size of the first one
    void add(const QImage& picture);
    void finish();
    int pictures() const { return _count; }

private:
    struct Bin {
        uint32_t count = 0, red = 0, green = 0, blue = 0;
    };

    void write(const QImage& picture, int hundredths);
    // Chooses up to 255 colours for the pixels marked in `wanted` and fills
    // _slot, which leads from a colour to its place in the palette
    std::vector<uint8_t> palette(const QImage& picture, const QRect& box, const std::vector<uint8_t>& wanted);
    void compress(const std::vector<uint8_t>& pixels);
    void put16(int value);

    std::ofstream _out;
    QImage _waiting;   // the newest picture, held back until it is known whether it is the last
    QImage _shown;     // what the film shows after the pictures written so far
    int _count = 0;
    int _pause, _rest;   // hundredths of a second
    bool _finished = false;
    std::vector<Bin> _bins;         // the pixels of a picture sorted by colour, 6 bits a channel
    std::vector<uint8_t> _slot;
    std::vector<uint32_t> _seen;    // the picture in which a colour last had a place in the palette
    uint8_t _spread[256][3] = {};   // how wide the colours are that share a place in the palette, per channel
    uint32_t _picture = 0;
    std::vector<uint16_t> _next;    // the dictionary of the compression
};

#endif
