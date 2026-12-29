#pragma once

#include "esphome/core/component.h"
#include "esphome/core/color.h"

#include <JPEGDEC.h>

#include <string>
#include <vector>

namespace esphome {
namespace http_album_art {

// Raw-pointer, PSRAM-backed growable buffer for the downloaded JPEG bytes.
// NOT a std::vector on purpose: std::vector's default allocator does not
// place memory in PSRAM just because `psram:` is configured in YAML, and a
// failed allocation there surfaces as operator new throwing — which, on a
// typical ESPHome esp-idf build (C++ exceptions off), becomes an uncaught
// abort and a device reset rather than something we can handle. This struct
// allocates explicitly from PSRAM via heap_caps_malloc/realloc and reports
// failure as a plain bool, so an out-of-memory condition is a logged error
// and a skipped update, not a crash.
struct PsramBuffer {
  uint8_t *data{nullptr};
  size_t size{0};
  size_t capacity{0};

  ~PsramBuffer();

  // Appends len bytes, growing (and possibly relocating) the buffer as
  // needed. Returns false on allocation failure; data already appended
  // before a failure remains valid, `size` just won't grow further.
  bool append(const uint8_t *src, size_t len);

  // Resets the buffer to exactly n bytes, all zeroed, growing/relocating
  // the underlying allocation only if n exceeds current capacity. Used for
  // decode_buffer_, which is sized fresh on each fetch_and_decode() call
  // rather than grown incrementally. Returns false on allocation failure.
  bool resize_zeroed(size_t n);
};

// Fetches a JPEG over HTTP, decodes it using JPEGDEC's built-in decode-time
// downscaling (so we never pay the cost of fully decoding a large source
// image), then does a cheap nearest-neighbor center-crop + resize down to
// the exact target size (default 64x64). Exposes the result as a simple
// get_pixel(x, y) so a `hub75`/other display lambda can blit it directly,
// without going through ESPHome's `online_image` (which decodes at full
// resolution regardless of the configured `resize:`).
class HttpAlbumArt : public Component {
 public:
  void set_target_size(int width, int height) {
    this->target_w_ = width;
    this->target_h_ = height;
  }

  void set_url(const std::string &url) { this->url_ = url; }

  // Blocking: downloads the current url_, decodes, crops/scales to target
  // size. Intended to be triggered explicitly (e.g. from an API service)
  // on track change, not on every display refresh.
  void fetch_and_decode();

  void clear();

  bool has_image() const { return this->has_image_; }

  // Pixel color in the final target_w_ x target_h_ image. Returns black if
  // no image has been successfully decoded yet, or coordinates are out of
  // range.
  Color get_pixel(int x, int y) const;

 protected:
  static int draw_callback(JPEGDRAW *pDraw);

  bool download_(PsramBuffer &out);
  void crop_and_scale_(int decoded_w, int decoded_h);

  std::string url_;
  int target_w_{64};
  int target_h_{64};
  bool has_image_{false};

  // Buffer JPEGDEC's draw callback writes into, sized to whatever
  // resolution JPEGDEC decoded at (post scale-flag, pre our own
  // crop/resize). RGB888, 3 bytes/pixel. PSRAM-backed for the same reason
  // the raw download buffer is — this can be large enough (tens to
  // hundreds of KB) to exceed whatever internal SRAM happens to be free at
  // call time.
  PsramBuffer decode_buffer_;
  int decode_w_{0};
  int decode_h_{0};

  // Final target_w_ x target_h_ buffer, RGB565.
  std::vector<uint16_t> final_buffer_;

  JPEGDEC jpeg_{};
};

}  // namespace http_album_art
}  // namespace esphome
