#include "http_album_art.h"
#include "esphome/core/application.h"
#include "esphome/core/log.h"

#include "esp_http_client.h"
#include "esp_heap_caps.h"

#include <algorithm>
#include <cstring>

namespace esphome {
namespace http_album_art {

static const char *const TAG = "http_album_art";

// ---------------------------------------------------------------------
// PsramBuffer
// ---------------------------------------------------------------------
PsramBuffer::~PsramBuffer() {
  if (this->data != nullptr) {
    heap_caps_free(this->data);
  }
}

bool PsramBuffer::append(const uint8_t *src, size_t len) {
  if (this->size + len > this->capacity) {
    size_t new_capacity = this->capacity * 2;
    if (new_capacity < this->size + len) {
      new_capacity = this->size + len;
    }
    if (new_capacity < 8192) {
      new_capacity = 8192;  // reasonable starting chunk, avoids tiny repeated reallocs
    }
    auto *new_data =
        static_cast<uint8_t *>(heap_caps_realloc(this->data, new_capacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (new_data == nullptr) {
      // Allocation failed — report it and leave existing data/size untouched
      // rather than throwing (this build runs with C++ exceptions off, so a
      // throw here would just abort the device instead of being catchable).
      return false;
    }
    this->data = new_data;
    this->capacity = new_capacity;
  }
  memcpy(this->data + this->size, src, len);
  this->size += len;
  return true;
}

bool PsramBuffer::resize_zeroed(size_t n) {
  if (n > this->capacity) {
    auto *new_data = static_cast<uint8_t *>(heap_caps_realloc(this->data, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (new_data == nullptr) {
      return false;
    }
    this->data = new_data;
    this->capacity = n;
  }
  memset(this->data, 0, n);
  this->size = n;
  return true;
}

// ---------------------------------------------------------------------
// HTTP download
// ---------------------------------------------------------------------
// Downloads the full response body of url_ into `out`. This uses the raw,
// un-resized entity_picture from Home Assistant, which can be a few
// hundred KB — explicitly allocated from PSRAM via PsramBuffer rather than
// a plain std::vector, since std::vector's default allocator does not use
// PSRAM automatically just because `psram:` is configured in YAML.
bool HttpAlbumArt::download_(PsramBuffer &out) {
  esp_http_client_config_t config = {};
  config.url = this->url_.c_str();
  config.timeout_ms = 10000;
  config.buffer_size = 4096;

  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (client == nullptr) {
    ESP_LOGE(TAG, "Failed to init HTTP client");
    return false;
  }

  esp_err_t err = esp_http_client_open(client, 0);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "HTTP open failed: %s", esp_err_to_name(err));
    esp_http_client_cleanup(client);
    return false;
  }

  int content_length = esp_http_client_fetch_headers(client);
  int status = esp_http_client_get_status_code(client);
  if (status != 200) {
    ESP_LOGE(TAG, "HTTP GET failed, status %d", status);
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return false;
  }

  // Guard against a corrupt/absurd Content-Length header causing a runaway
  // allocation attempt. 4MB is a generous upper bound for a JPEG album
  // cover; anything beyond that is almost certainly a bad header, not a
  // legitimate image.
  constexpr int kMaxReasonableJpegBytes = 4 * 1024 * 1024;
  if (content_length > kMaxReasonableJpegBytes) {
    ESP_LOGE(TAG, "Content-Length %d looks unreasonable, aborting download", content_length);
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return false;
  }

  uint8_t buf[2048];
  int read_len;
  while ((read_len = esp_http_client_read(client, reinterpret_cast<char *>(buf), sizeof(buf))) > 0) {
    if (!out.append(buf, static_cast<size_t>(read_len))) {
      ESP_LOGE(TAG, "PSRAM allocation failed while downloading (at %u bytes) — out of memory",
               (unsigned) out.size);
      esp_http_client_close(client);
      esp_http_client_cleanup(client);
      return false;
    }
    App.feed_wdt();
  }

  esp_http_client_close(client);
  esp_http_client_cleanup(client);

  ESP_LOGD(TAG, "Downloaded %u bytes from %s", (unsigned) out.size, this->url_.c_str());
  return out.size > 0;
}

// ---------------------------------------------------------------------
// JPEGDEC draw callback
// ---------------------------------------------------------------------
// NOTE — VERIFY AGAINST YOUR ACTUAL JPEGDEC.h:
// This assumes setPixelType(RGB565_LITTLE_ENDIAN) so pDraw->pPixels is an
// array of uint16_t RGB565 values, and that JPEGDRAW still exposes x/y/
// iWidth/iHeight/pPixels with these names. bitbank2/JPEGDEC has changed
// field names and pixel-format enum values across versions before —
// double check this compiles cleanly and the colors look right (not
// channel-swapped) once you can actually build against the pinned
// version's header.
int HttpAlbumArt::draw_callback(JPEGDRAW *pDraw) {
  auto *self = static_cast<HttpAlbumArt *>(pDraw->pUser);
  App.feed_wdt();

  for (int y = 0; y < pDraw->iHeight; y++) {
    int dest_y = pDraw->y + y;
    if (dest_y < 0 || dest_y >= self->decode_h_)
      continue;
    for (int x = 0; x < pDraw->iWidth; x++) {
      int dest_x = pDraw->x + x;
      if (dest_x < 0 || dest_x >= self->decode_w_)
        continue;

      uint16_t pixel = pDraw->pPixels[y * pDraw->iWidth + x];
      uint8_t r = ((pixel >> 11) & 0x1F) << 3;
      uint8_t g = ((pixel >> 5) & 0x3F) << 2;
      uint8_t b = (pixel & 0x1F) << 3;

      size_t idx = (static_cast<size_t>(dest_y) * self->decode_w_ + dest_x) * 3;
      self->decode_buffer_.data[idx + 0] = r;
      self->decode_buffer_.data[idx + 1] = g;
      self->decode_buffer_.data[idx + 2] = b;
    }
  }
  return 1;
}

// ---------------------------------------------------------------------
// Center-crop to square, area-average downscale to target size
// ---------------------------------------------------------------------
void HttpAlbumArt::crop_and_scale_(int decoded_w, int decoded_h) {
  int side = std::min(decoded_w, decoded_h);
  int crop_x = (decoded_w - side) / 2;
  int crop_y = (decoded_h - side) / 2;

  this->final_buffer_.assign(static_cast<size_t>(this->target_w_) * this->target_h_, 0);

  // Area-average (box filter) downscale, not nearest-neighbor: each output
  // pixel is the average of every source pixel that falls within its
  // region, rather than just the single closest source pixel. Nearest-
  // neighbor is fast but looks noisy/aliased at this scale, especially on
  // album art with text or fine detail — averaging gives a much cleaner
  // result for a modest, one-time-per-track-change cost.
  for (int ty = 0; ty < this->target_h_; ty++) {
    int y0 = crop_y + (ty * side) / this->target_h_;
    int y1 = crop_y + ((ty + 1) * side) / this->target_h_;
    if (y1 <= y0)
      y1 = y0 + 1;
    if (y1 > crop_y + side)
      y1 = crop_y + side;

    for (int tx = 0; tx < this->target_w_; tx++) {
      int x0 = crop_x + (tx * side) / this->target_w_;
      int x1 = crop_x + ((tx + 1) * side) / this->target_w_;
      if (x1 <= x0)
        x1 = x0 + 1;
      if (x1 > crop_x + side)
        x1 = crop_x + side;

      uint32_t r_sum = 0, g_sum = 0, b_sum = 0, count = 0;
      for (int sy = y0; sy < y1; sy++) {
        for (int sx = x0; sx < x1; sx++) {
          size_t src_idx = (static_cast<size_t>(sy) * decoded_w + sx) * 3;
          r_sum += this->decode_buffer_.data[src_idx + 0];
          g_sum += this->decode_buffer_.data[src_idx + 1];
          b_sum += this->decode_buffer_.data[src_idx + 2];
          count++;
        }
      }

      uint8_t r = static_cast<uint8_t>(r_sum / count);
      uint8_t g = static_cast<uint8_t>(g_sum / count);
      uint8_t b = static_cast<uint8_t>(b_sum / count);

      uint16_t rgb565 = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
      this->final_buffer_[ty * this->target_w_ + tx] = rgb565;
    }
    App.feed_wdt();
  }
}

// ---------------------------------------------------------------------
// Main entry point
// ---------------------------------------------------------------------
void HttpAlbumArt::fetch_and_decode() {
  if (this->url_.empty()) {
    ESP_LOGW(TAG, "fetch_and_decode() called with no URL set");
    return;
  }

  PsramBuffer file_data;  // freed automatically when this goes out of scope
  if (!this->download_(file_data)) {
    ESP_LOGE(TAG, "Download failed, keeping previous image");
    return;
  }

  if (!this->jpeg_.openRAM(file_data.data, static_cast<int>(file_data.size), draw_callback)) {
    ESP_LOGE(TAG, "JPEGDEC openRAM failed: %d", this->jpeg_.getLastError());
    return;
  }

  int src_w = this->jpeg_.getWidth();
  int src_h = this->jpeg_.getHeight();
  ESP_LOGD(TAG, "Source JPEG: %dx%d", src_w, src_h);

  // Pick the coarsest JPEGDEC scale factor that still leaves us at or
  // above target size, so downscaling happens during entropy decoding
  // (cheap) rather than after a full-resolution decode (expensive).
  // Flag values below (1/2/4 for half/quarter/eighth) match the
  // JPEG_SCALE_* enum as of JPEGDEC ~1.8.x — reconfirm against the
  // pinned version's header.
  // Confirmed values (previous guess of 1/2/4 was wrong — one slot off from
  // the real header, which caused us to under-scale: asking for EIGHTH
  // actually decoded at QUARTER size, overflowing decode_buffer_ and
  // getting silently clipped to just the upper-left corner by the bounds
  // check in draw_callback).
  int scale_flag = 0;  // JPEG_SCALE_NONE
  int divisor = 1;
  if (src_w / 8 >= this->target_w_ && src_h / 8 >= this->target_h_) {
    scale_flag = 8;  // JPEG_SCALE_EIGHTH
    divisor = 8;
  } else if (src_w / 4 >= this->target_w_ && src_h / 4 >= this->target_h_) {
    scale_flag = 4;  // JPEG_SCALE_QUARTER
    divisor = 4;
  } else if (src_w / 2 >= this->target_w_ && src_h / 2 >= this->target_h_) {
    scale_flag = 2;  // JPEG_SCALE_HALF
    divisor = 2;
  }

  this->decode_w_ = src_w / divisor;
  this->decode_h_ = src_h / divisor;
  if (!this->decode_buffer_.resize_zeroed(static_cast<size_t>(this->decode_w_) * this->decode_h_ * 3)) {
    ESP_LOGE(TAG, "PSRAM allocation failed for decode buffer (%dx%d) — out of memory", this->decode_w_,
             this->decode_h_);
    this->jpeg_.close();
    return;
  }

  this->jpeg_.setUserPointer(this);
  // LITTLE_ENDIAN, not BIG_ENDIAN: we read pDraw->pPixels as native in-memory
  // uint16_t values and unpack the 5-6-5 bit fields ourselves in
  // draw_callback — we're not pushing bytes out over a serial display bus,
  // which is what BIG_ENDIAN is for. On a little-endian chip (ESP32-S3),
  // using BIG_ENDIAN here byte-swaps every pixel before we read it, which
  // scrambles the bit-field boundaries rather than just swapping R/B.
  this->jpeg_.setPixelType(RGB565_LITTLE_ENDIAN);

  bool ok = this->jpeg_.decode(0, 0, scale_flag);
  this->jpeg_.close();

  if (!ok) {
    ESP_LOGE(TAG, "JPEG decode failed");
    return;
  }

  ESP_LOGD(TAG, "Decoded at %dx%d (1/%d scale), cropping/scaling to %dx%d", this->decode_w_, this->decode_h_,
            divisor, this->target_w_, this->target_h_);

  this->crop_and_scale_(this->decode_w_, this->decode_h_);
  this->has_image_ = true;
}

Color HttpAlbumArt::get_pixel(int x, int y) const {
  if (!this->has_image_ || x < 0 || x >= this->target_w_ || y < 0 || y >= this->target_h_)
    return Color(0, 0, 0);

  uint16_t rgb565 = this->final_buffer_[y * this->target_w_ + x];
  uint8_t r = ((rgb565 >> 11) & 0x1F) << 3;
  uint8_t g = ((rgb565 >> 5) & 0x3F) << 2;
  uint8_t b = (rgb565 & 0x1F) << 3;
  return Color(r, g, b);
}

void HttpAlbumArt::clear() {
  this->has_image_ = false;
  this->final_buffer_.assign(static_cast<size_t>(this->target_w_) * this->target_h_, 0);
}

}  // namespace http_album_art
}  // namespace esphome
