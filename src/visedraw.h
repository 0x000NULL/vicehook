// What a VISE plugin draws besides the simple shapes: canvases (pictures it makes from its own pixels), clips and
// gradients, on the overlay's own functions. visehost.cpp calls it; no VISE type is used here.
// Positions and sizes are the overlay's: 0..1 of the window. Colours are 0xRRGGBBAA.
#pragma once
#include <cstddef>
#include <cstdint>

namespace visedraw {

enum class Result { Ok, BadArg, NotFound, NoRoom };

// Limits for one plugin, ours: VISE's header names none. The bytes are the pixels counted once (in memory they take 2 to
// 3 times that, with the overlay's copies): its pictures, their tinted copies, and those let go but maybe still on screen.
constexpr uint32_t kMaxSide = 4096;
constexpr size_t kMaxCanvases = 64, kMaxBytes = size_t(128) << 20;

// PIXELS are RGBA bytes, not premultiplied, rows from the top, STRIDE bytes from one row to the next (0: no gap). The
// size and the stride are checked before a pixel is read, and no lock is held while reading: the pointer may be bad.
// A canvas belongs to OWNER. Another owner's, an old or a made-up id is NotFound. An id is never used twice.
Result canvasCreate(const void* owner, const void* pixels, uint32_t w, uint32_t h, uint32_t stride, uint32_t* id);
Result canvasUpdate(const void* owner, uint32_t id, const void* pixels, uint32_t w, uint32_t h, uint32_t stride);
// The same for a plugin that makes a canvas first and sends its pixels later: the new one is see-through. An update keeps
// the canvas' size, and BYTES is how many the plugin says are at PIXELS: too few for that size is a BadArg.
Result canvasCreate(const void* owner, uint32_t w, uint32_t h, uint32_t* id);
Result canvasUpdate(const void* owner, uint32_t id, const void* pixels, size_t bytes, uint32_t stride);
Result canvasDraw(const void* owner, uint32_t id, float x, float y, float w, float h, uint32_t tint);
Result canvasDestroy(const void* owner, uint32_t id);
void canvasDropAll(const void* owner);  // the plugin goes
void canvasFrame(const void* owner);    // once a frame, before the owner draws

// The clips of one HUD call. push cuts to the rectangle and to the clips around it. A pop too many does nothing, and
// closeAll closes what the call left open, also after a fault.
class Clips {
public:
    static constexpr int kMaxOpen = 16;  // the software path copies the picture for each open clip
    bool push(float x, float y, float w, float h);  // false: refused, it cuts nothing, but takes its pop like any other
    bool pop();                                     // false: nothing was open
    void closeAll();
private:
    int open_ = 0, refused_ = 0;
};

}  // namespace visedraw
