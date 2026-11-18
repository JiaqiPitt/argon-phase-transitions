#include "GifWriter.h"
#include <QRect>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace {

const int TRANSPARENT = 255;   // the place in every palette that stands for "as before"
const int COLOURS = 255;

inline uint32_t binOf(QRgb colour) {
    return (uint32_t(qRed(colour)) >> 2) << 12 | (uint32_t(qGreen(colour)) >> 2) << 6 | (uint32_t(qBlue(colour)) >> 2);
}

inline int channel(uint32_t bin, int which) {   // 0 red, 1 green, 2 blue
    return int(bin >> (12 - 6 * which)) & 63;
}

}   // namespace

GifWriter::GifWriter(const QString& path, double picturesPerSecond, double restAtEnd)
    : _out(path.toStdString(), std::ios::binary),
      _pause(std::max(2, int(std::lround(100.0 / std::max(0.1, picturesPerSecond))))),
      _rest(std::max(2, int(std::lround(100.0 * restAtEnd)))),
      _bins(1 << 18),
      _slot(1 << 18),
      _seen(1 << 18, 0),
      _next(4096 * 256) {
    if (!_out) throw std::runtime_error("cannot write " + path.toStdString());
}

GifWriter::~GifWriter() {
    try {
        finish();
    } catch (...) {   // a destructor has nobody to tell
    }
}

void GifWriter::put16(int value) {
    _out.put(char(value & 0xff));
    _out.put(char((value >> 8) & 0xff));
}

void GifWriter::add(const QImage& picture) {
    if (_finished) throw std::logic_error("the film is finished");
    if (picture.isNull()) throw std::invalid_argument("a picture of a film cannot be empty");
    const QImage next = picture.convertToFormat(QImage::Format_RGB32);
    if (_count == 0) {
        if (next.width() > 65535 || next.height() > 65535) throw std::invalid_argument("the picture is too large for a GIF");
        _out.write("GIF89a", 6);
        put16(next.width());
        put16(next.height());
        _out.put(char(0x70));   // no palette for the whole film: every picture brings its own
        _out.put(0);
        _out.put(0);
        // play it again without end
        _out.write("\x21\xff\x0bNETSCAPE2.0\x03\x01", 16);
        put16(0);
        _out.put(0);
    } else {
        if (next.size() != _waiting.size()) throw std::invalid_argument("all pictures of a film have the same size");
        write(_waiting, _pause);
    }
    _waiting = next;
    ++_count;
}

void GifWriter::finish() {
    if (_finished) return;
    _finished = true;
    if (_count > 0) {
        write(_waiting, _rest);
        _out.put(char(0x3b));
    }
    _out.close();
    if (!_out) throw std::runtime_error("the film could not be written to the end");
}

// One picture: the rectangle in which it differs from what is shown, with the
// pixels that have not changed left transparent
void GifWriter::write(const QImage& picture, int hundredths) {
    const int width = picture.width(), height = picture.height();
    const bool first = _shown.isNull();
    QRect box(0, 0, width, height);
    if (!first) {
        int left = width, right = -1, top = height, bottom = -1;
        for (int y = 0; y < height; ++y) {
            const QRgb* now = reinterpret_cast<const QRgb*>(picture.constScanLine(y));
            const QRgb* before = reinterpret_cast<const QRgb*>(_shown.constScanLine(y));
            for (int x = 0; x < width; ++x)
                if ((now[x] ^ before[x]) & 0xffffff) {
                    left = std::min(left, x);
                    right = std::max(right, x);
                    top = std::min(top, y);
                    bottom = y;
                }
        }
        box = right < 0 ? QRect(0, 0, 1, 1) : QRect(left, top, right - left + 1, bottom - top + 1);   // nothing changed: one pixel, left as it is
    }

    // which pixels of the rectangle carry a colour
    std::vector<uint8_t> wanted(size_t(box.width()) * size_t(box.height()), 1);
    if (!first) {
        size_t i = 0;
        for (int y = box.top(); y <= box.bottom(); ++y) {
            const QRgb* now = reinterpret_cast<const QRgb*>(picture.constScanLine(y));
            const QRgb* before = reinterpret_cast<const QRgb*>(_shown.constScanLine(y));
            for (int x = box.left(); x <= box.right(); ++x, ++i) wanted[i] = ((now[x] ^ before[x]) & 0xffffff) ? 1 : 0;
        }
    }
    const std::vector<uint8_t> colours = palette(picture, box, wanted);
    std::vector<uint8_t> pixels(wanted.size());
    size_t i = 0;
    // the pattern of the dithering: sixteen thresholds, spread evenly over 4 x 4 pixels
    static const int PATTERN[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    for (int y = box.top(); y <= box.bottom(); ++y) {
        const QRgb* now = reinterpret_cast<const QRgb*>(picture.constScanLine(y));
        for (int x = box.left(); x <= box.right(); ++x, ++i) {
            if (!wanted[i]) {
                pixels[i] = uint8_t(TRANSPARENT);
                continue;
            }
            uint8_t slot = _slot[binOf(now[x])];
            const uint8_t* spread = _spread[slot];
            if (spread[0] | spread[1] | spread[2]) {
                // moved by up to half the width of its place in the palette, and looked up again
                const int push = 2 * PATTERN[y & 3][x & 3] - 15;   // -15 ... 15
                const QRgb moved = qRgb(std::clamp(qRed(now[x]) + push * spread[0] / 30, 0, 255),
                                        std::clamp(qGreen(now[x]) + push * spread[1] / 30, 0, 255),
                                        std::clamp(qBlue(now[x]) + push * spread[2] / 30, 0, 255));
                const uint32_t bin = binOf(moved);
                if (_seen[bin] == _picture) slot = _slot[bin];   // only to colours this picture has
            }
            pixels[i] = slot;
        }
    }

    // how long it stays, and that it stays when the next one comes
    _out.write("\x21\xf9\x04", 3);
    _out.put(char(first ? 0x04 : 0x05));
    put16(hundredths);
    _out.put(char(TRANSPARENT));
    _out.put(0);
    // where it goes, and its palette
    _out.put(char(0x2c));
    put16(box.left());
    put16(box.top());
    put16(box.width());
    put16(box.height());
    _out.put(char(0x87));
    _out.write(reinterpret_cast<const char*>(colours.data()), std::streamsize(colours.size()));
    compress(pixels);
    _shown = picture;
}

// Median cut.  The colours in use are sorted into bins of 6 bits a channel.
// All bins start in one box; the box with the most pixels spread over the
// widest range is cut in two at the median of its longest side, until there
// are 255 boxes.  Each box becomes one colour, the mean of its pixels.
std::vector<uint8_t> GifWriter::palette(const QImage& picture, const QRect& box, const std::vector<uint8_t>& wanted) {
    std::vector<uint32_t> used;
    size_t i = 0;
    for (int y = box.top(); y <= box.bottom(); ++y) {
        const QRgb* line = reinterpret_cast<const QRgb*>(picture.constScanLine(y));
        for (int x = box.left(); x <= box.right(); ++x, ++i) {
            if (!wanted[i]) continue;
            const uint32_t bin = binOf(line[x]);
            Bin& b = _bins[bin];
            if (b.count == 0) used.push_back(bin);
            ++b.count;
            b.red += uint32_t(qRed(line[x]));
            b.green += uint32_t(qGreen(line[x]));
            b.blue += uint32_t(qBlue(line[x]));
        }
    }

    struct Box {
        size_t from, to;      // a stretch of `used`
        uint64_t pixels;
        int side, range;      // its longest side and how long that is
    };
    auto measure = [&](size_t from, size_t to) {
        Box b{from, to, 0, 0, 0};
        int low[3] = {64, 64, 64}, high[3] = {-1, -1, -1};
        for (size_t k = from; k < to; ++k) {
            b.pixels += _bins[used[k]].count;
            for (int c = 0; c < 3; ++c) {
                low[c] = std::min(low[c], channel(used[k], c));
                high[c] = std::max(high[c], channel(used[k], c));
            }
        }
        for (int c = 0; c < 3; ++c)
            if (high[c] - low[c] > b.range) {
                b.range = high[c] - low[c];
                b.side = c;
            }
        return b;
    };
    std::vector<Box> boxes;
    if (!used.empty()) boxes.push_back(measure(0, used.size()));
    while (boxes.size() < size_t(COLOURS)) {
        // the box most worth cutting
        size_t best = boxes.size();
        double most = 0;
        for (size_t k = 0; k < boxes.size(); ++k) {
            const double weight = double(boxes[k].pixels) * boxes[k].range;
            if (boxes[k].range > 0 && weight > most) {
                most = weight;
                best = k;
            }
        }
        if (best == boxes.size()) break;   // every box holds one colour
        const Box cut = boxes[best];
        std::sort(used.begin() + long(cut.from), used.begin() + long(cut.to),
                  [&](uint32_t a, uint32_t b) { return channel(a, cut.side) < channel(b, cut.side); });
        // the median by pixels, with a bin at least on either side
        uint64_t seen = 0;
        size_t middle = cut.from + 1;
        for (size_t k = cut.from; k + 1 < cut.to; ++k) {
            seen += _bins[used[k]].count;
            middle = k + 1;
            if (2 * seen >= cut.pixels) break;
        }
        boxes[best] = measure(cut.from, middle);
        boxes.push_back(measure(middle, cut.to));
    }

    std::vector<uint8_t> colours(768, 0);
    ++_picture;
    for (size_t k = 0; k < boxes.size(); ++k) {
        uint64_t red = 0, green = 0, blue = 0;
        int low[3] = {64, 64, 64}, high[3] = {-1, -1, -1};
        for (size_t j = boxes[k].from; j < boxes[k].to; ++j) {
            const Bin& b = _bins[used[j]];
            red += b.red;
            green += b.green;
            blue += b.blue;
            _slot[used[j]] = uint8_t(k);
            _seen[used[j]] = _picture;
            for (int c = 0; c < 3; ++c) {
                low[c] = std::min(low[c], channel(used[j], c));
                high[c] = std::max(high[c], channel(used[j], c));
            }
        }
        // the width of this place in the palette, in levels of 0 ... 255: a
        // place with one colour in it has none
        for (int c = 0; c < 3; ++c) _spread[k][c] = uint8_t(std::min(255, 4 * (high[c] - low[c]) * 2));
        const uint64_t n = std::max<uint64_t>(1, boxes[k].pixels);
        colours[3 * k] = uint8_t((red + n / 2) / n);
        colours[3 * k + 1] = uint8_t((green + n / 2) / n);
        colours[3 * k + 2] = uint8_t((blue + n / 2) / n);
    }
    for (uint32_t bin : used) _bins[bin] = Bin();   // empty again for the next picture
    return colours;
}

// LZW as GIF wants it: codes of 9 to 12 bits, the low bits first, in blocks of
// at most 255 bytes.  Codes 0 to 255 are the pixels, 256 clears the
// dictionary, 257 ends the picture, and from 258 on every code stands for a
// string of pixels that has been seen before.
void GifWriter::compress(const std::vector<uint8_t>& pixels) {
    const int CLEAR = 256, END = 257;
    _out.put(char(8));
    uint8_t block[255];
    int filled = 0;
    uint32_t bits = 0;
    int held = 0;
    auto flush = [&] {
        if (filled == 0) return;
        _out.put(char(filled));
        _out.write(reinterpret_cast<const char*>(block), filled);
        filled = 0;
    };
    auto send = [&](int code, int size) {
        bits |= uint32_t(code) << held;
        held += size;
        while (held >= 8) {
            block[filled++] = uint8_t(bits & 0xff);
            bits >>= 8;
            held -= 8;
            if (filled == 255) flush();
        }
    };

    std::fill(_next.begin(), _next.end(), uint16_t(0));
    int size = 9, last = END;
    send(CLEAR, size);
    if (!pixels.empty()) {
        int string = pixels[0];
        for (size_t i = 1; i < pixels.size(); ++i) {
            uint16_t& longer = _next[size_t(string) * 256 + pixels[i]];
            if (longer) {   // this string and the next pixel are in the dictionary already
                string = longer;
                continue;
            }
            send(string, size);
            longer = uint16_t(++last);
            if (last >= (1 << size)) ++size;
            if (last == 4095) {   // the dictionary is full: start a new one
                send(CLEAR, size);
                std::fill(_next.begin(), _next.end(), uint16_t(0));
                size = 9;
                last = END;
            }
            string = pixels[i];
        }
        send(string, size);
    }
    send(END, size);
    if (held > 0) send(0, 8 - held);   // fill the last byte
    flush();
    _out.put(0);
}
