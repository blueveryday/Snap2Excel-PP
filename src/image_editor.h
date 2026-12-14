#pragma once
// Interactive, non-destructive image cleanup for Snap2Excel-PP.
//
// Designed for human-in-the-loop preprocessing with live preview:
// - Eyedropper color sampling in CIE Lab space (handles colored/gray/diagonal watermarks
//   and red/blue/purple official seals).
// - Channel-recovery seal removal: for high-chroma stamps (red/blue/green seals), recovers
//   dark text strokes underneath translucent ink using the most-transparent color channel
//   rather than painting over them with white.
// - Grid-line & dark-ink protection so thin gray table rules survive watermark removal.
// - Normalized [0, 1] brush strokes (direct erase & scope-limit mask) and ROI crop so edits
//   transfer cleanly between preview resolution, full-resolution OCR, and multi-page PDFs.
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace tr {

struct ColorSample {
  float normX = 0.0f;  // sampled position in rotated image normalized [0, 1]
  float normY = 0.0f;
  uint8_t b = 200;
  uint8_t g = 200;
  uint8_t r = 200;
  float labL = 200.0f;  // OpenCV 8-bit Lab scale: L in [0,255], a/b in [0,255] (128 neutral)
  float labA = 128.0f;
  float labB = 128.0f;
  float chroma = 0.0f;  // hypot(labA - 128, labB - 128)
  int bestChannel = 2;  // BGR channel index with highest reflectance (R=2 for red, B=0 for blue)

  bool operator==(const ColorSample& o) const {
    return std::fabs(normX - o.normX) < 1e-4f && std::fabs(normY - o.normY) < 1e-4f &&
           b == o.b && g == o.g && r == o.r;
  }
  bool operator!=(const ColorSample& o) const { return !(*this == o); }
};

struct CleanupStroke {
  std::vector<cv::Point2f> pts;  // normalized [0, 1] coordinates in rotated image
  float radiusNorm = 0.018f;     // radius relative to min(width, height)
  bool isScope = false;          // false = direct erase brush, true = scope mask for color/stamp

  bool operator==(const CleanupStroke& o) const {
    if (isScope != o.isScope || std::fabs(radiusNorm - o.radiusNorm) > 1e-5f ||
        pts.size() != o.pts.size())
      return false;
    for (size_t i = 0; i < pts.size(); ++i) {
      if (std::fabs(pts[i].x - o.pts[i].x) > 1e-4f ||
          std::fabs(pts[i].y - o.pts[i].y) > 1e-4f)
        return false;
    }
    return true;
  }
  bool operator!=(const CleanupStroke& o) const { return !(*this == o); }
};

struct ImageCleanupConfig {
  std::vector<ColorSample> colorSamples;
  std::vector<CleanupStroke> strokes;
  bool autoWatermark = false;
  bool autoRedStamp = false;
  float tolerance = 32.0f;  // 10..80 (Lab distance / strength)
  bool protectText = true;
  bool hasCrop = false;
  float cropX0 = 0.0f;
  float cropY0 = 0.0f;
  float cropX1 = 1.0f;
  float cropY1 = 1.0f;
  int rotateQuarter = 0;  // 0, 1 (90 CW), 2 (180), 3 (270 CW)
  bool applyToAllPdfPages = false;
  int targetPdfPage = -1;  // 0-based page edited in GUI (-1 = N/A or all)

  bool hasScopeStrokes() const {
    for (const auto& s : strokes) {
      if (s.isScope && !s.pts.empty()) return true;
    }
    return false;
  }

  bool hasEraseStrokes() const {
    for (const auto& s : strokes) {
      if (!s.isScope && !s.pts.empty()) return true;
    }
    return false;
  }

  bool hasValidCrop() const {
    return hasCrop && (cropX1 - cropX0) >= 0.02f && (cropY1 - cropY0) >= 0.02f &&
           !(cropX0 <= 0.002f && cropY0 <= 0.002f && cropX1 >= 0.998f && cropY1 >= 0.998f);
  }

  bool isActive() const {
    return !colorSamples.empty() || hasEraseStrokes() || autoWatermark || autoRedStamp ||
           hasValidCrop() || (rotateQuarter % 4) != 0;
  }

  bool operator==(const ImageCleanupConfig& o) const {
    return colorSamples == o.colorSamples && strokes == o.strokes &&
           autoWatermark == o.autoWatermark && autoRedStamp == o.autoRedStamp &&
           std::fabs(tolerance - o.tolerance) < 1e-3f && protectText == o.protectText &&
           hasCrop == o.hasCrop && std::fabs(cropX0 - o.cropX0) < 1e-4f &&
           std::fabs(cropY0 - o.cropY0) < 1e-4f && std::fabs(cropX1 - o.cropX1) < 1e-4f &&
           std::fabs(cropY1 - o.cropY1) < 1e-4f && (rotateQuarter % 4) == (o.rotateQuarter % 4) &&
           applyToAllPdfPages == o.applyToAllPdfPages && targetPdfPage == o.targetPdfPage;
  }
  bool operator!=(const ImageCleanupConfig& o) const { return !(*this == o); }
};

namespace editor_detail {

inline cv::Mat applyQuarterRotation(const cv::Mat& src, int quarter) {
  const int q = ((quarter % 4) + 4) % 4;
  if (q == 0 || src.empty()) return src;
  cv::Mat dst;
  if (q == 1)
    cv::rotate(src, dst, cv::ROTATE_90_CLOCKWISE);
  else if (q == 2)
    cv::rotate(src, dst, cv::ROTATE_180);
  else
    cv::rotate(src, dst, cv::ROTATE_90_COUNTERCLOCKWISE);
  return dst;
}

inline cv::Mat estimateLocalPaperBg(const cv::Mat& bgr) {
  const int h = bgr.rows, w = bgr.cols;
  const double scale = (std::max(h, w) > 240) ? (240.0 / (double)std::max(h, w)) : 1.0;
  cv::Mat scaled;
  if (scale < 1.0) {
    cv::resize(bgr, scaled,
               cv::Size(std::max(1, (int)std::lround(w * scale)),
                        std::max(1, (int)std::lround(h * scale))),
               0, 0, cv::INTER_AREA);
  } else {
    scaled = bgr;
  }
  // Wide morphological dilation reaches true paper background even across large watermark blocks.
  const int k = std::clamp(((std::min(scaled.rows, scaled.cols) / 4) | 1), 21, 55);
  cv::Mat dilated, blurred, bg;
  cv::dilate(scaled, dilated,
             cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(k, k)));
  cv::GaussianBlur(dilated, blurred, cv::Size(15, 15), 0);
  if (scale < 1.0) {
    cv::resize(blurred, bg, cv::Size(w, h), 0, 0, cv::INTER_LINEAR);
  } else {
    bg = blurred;
  }
  return bg;
}

inline cv::Mat rasterizeStrokesMask(const std::vector<CleanupStroke>& strokes, bool scopeOnly,
                                    int w, int h) {
  cv::Mat mask = cv::Mat::zeros(h, w, CV_8U);
  const float minDim = (float)std::min(w, h);
  for (const auto& st : strokes) {
    if (st.isScope != scopeOnly || st.pts.empty()) continue;
    const int radius = std::max(2, (int)std::lround(st.radiusNorm * minDim));
    if (st.pts.size() == 1) {
      const cv::Point p((int)std::lround(st.pts[0].x * (float)(w - 1)),
                        (int)std::lround(st.pts[0].y * (float)(h - 1)));
      cv::circle(mask, p, radius, cv::Scalar(255), cv::FILLED, cv::LINE_AA);
    } else {
      for (size_t i = 1; i < st.pts.size(); ++i) {
        const cv::Point p0((int)std::lround(st.pts[i - 1].x * (float)(w - 1)),
                           (int)std::lround(st.pts[i - 1].y * (float)(h - 1)));
        const cv::Point p1((int)std::lround(st.pts[i].x * (float)(w - 1)),
                           (int)std::lround(st.pts[i].y * (float)(h - 1)));
        cv::line(mask, p0, p1, cv::Scalar(255), radius * 2, cv::LINE_AA);
      }
    }
  }
  return mask;
}

// Builds a protection mask for dark text strokes and thin horizontal/vertical table rules.
inline cv::Mat buildTextAndGridGuard(const cv::Mat& bgr, const cv::Mat& gray) {
  const int h = bgr.rows, w = bgr.cols;
  cv::Mat guard = cv::Mat::zeros(h, w, CV_8U);

  // 1) Dark low-chroma ink pixels (black/dark-gray text and table borders).
  for (int y = 0; y < h; ++y) {
    const uchar* p = bgr.ptr<uchar>(y);
    const uchar* gRow = gray.ptr<uchar>(y);
    uchar* dst = guard.ptr<uchar>(y);
    for (int x = 0; x < w; ++x) {
      const int b = p[3 * x];
      const int g = p[3 * x + 1];
      const int r = p[3 * x + 2];
      const int spread = std::max({r, g, b}) - std::min({r, g, b});
      if (gRow[x] < 95 && spread < 48) {
        dst[x] = 255;
      }
    }
  }

  // 2) Thin straight horizontal / vertical grid lines (even when light gray).
  // Subtract thick blobs (>= 7x7) first so large gray watermarks are never mistaken for rules.
  cv::Mat invGray = 255 - gray;
  cv::Mat lineBin;
  cv::threshold(invGray, lineBin, 22, 255, cv::THRESH_BINARY);
  cv::Mat thickBlobs;
  cv::morphologyEx(lineBin, thickBlobs, cv::MORPH_OPEN,
                   cv::getStructuringElement(cv::MORPH_RECT, cv::Size(7, 7)));
  cv::Mat thinOnly;
  cv::subtract(lineBin, thickBlobs, thinOnly);
  const int hk = std::max(28, w / 16);
  const int vk = std::max(28, h / 14);
  cv::Mat hLines, vLines;
  cv::morphologyEx(thinOnly, hLines, cv::MORPH_OPEN,
                   cv::getStructuringElement(cv::MORPH_RECT, cv::Size(hk, 1)));
  cv::morphologyEx(thinOnly, vLines, cv::MORPH_OPEN,
                   cv::getStructuringElement(cv::MORPH_RECT, cv::Size(1, vk)));
  cv::bitwise_or(guard, hLines, guard);
  cv::bitwise_or(guard, vLines, guard);
  return guard;
}

// Replaces high-chroma stamp pixels using the most-transparent BGR channel so dark text
// underneath a translucent red/blue/green seal is cleanly preserved instead of erased.
inline void cleanChromaStampChannelRecovery(cv::Mat& img, const cv::Mat& bg, const cv::Mat& mask,
                                            int bestChannel) {
  if (cv::countNonZero(mask) == 0) return;
  const int h = img.rows, w = img.cols;
  // Soften mask edges slightly to avoid jagged colored halos around stamp boundaries.
  cv::Mat softMask;
  cv::GaussianBlur(mask, softMask, cv::Size(3, 3), 0);

  for (int y = 0; y < h; ++y) {
    uchar* p = img.ptr<uchar>(y);
    const uchar* bgp = bg.ptr<uchar>(y);
    const uchar* mp = softMask.ptr<uchar>(y);
    for (int x = 0; x < w; ++x) {
      const int m = mp[x];
      if (m == 0) continue;
      const float alpha = (float)m / 255.0f;
      // The channel where the stamp is nearly transparent preserves black ink strokes!
      const int chVal = p[3 * x + bestChannel];
      const int bgCh = std::max(1, (int)bgp[3 * x + bestChannel]);
      // Normalize reflectance relative to local paper background in that channel.
      const float ratio = std::clamp((float)chVal / (float)bgCh, 0.0f, 1.0f);
      // Slight gamma lift suppresses faint residual stamp tint while keeping dark ink crisp.
      const float lifted = (ratio > 0.72f) ? std::min(1.0f, ratio + (ratio - 0.72f) * 0.85f)
                                           : ratio;
      for (int c = 0; c < 3; ++c) {
        const float target = std::clamp(lifted * (float)bgp[3 * x + c], 0.0f, 255.0f);
        const float orig = (float)p[3 * x + c];
        p[3 * x + c] = (uchar)std::clamp((int)std::lround(orig * (1.0f - alpha) + target * alpha),
                                         0, 255);
      }
    }
  }
}

// Blends neutral/gray watermark pixels smoothly toward local paper background while respecting
// the text/grid guard mask.
inline void cleanNeutralWatermarkBlend(cv::Mat& img, const cv::Mat& bg, const cv::Mat& mask,
                                       const cv::Mat& guard) {
  cv::Mat effective = mask.clone();
  if (!guard.empty()) effective.setTo(0, guard);
  if (cv::countNonZero(effective) == 0) return;

  cv::Mat softMask;
  cv::GaussianBlur(effective, softMask, cv::Size(3, 3), 0);
  const int h = img.rows, w = img.cols;
  for (int y = 0; y < h; ++y) {
    uchar* p = img.ptr<uchar>(y);
    const uchar* bgp = bg.ptr<uchar>(y);
    const uchar* mp = softMask.ptr<uchar>(y);
    for (int x = 0; x < w; ++x) {
      const int m = mp[x];
      if (m == 0) continue;
      const float alpha = (float)m / 255.0f;
      for (int c = 0; c < 3; ++c) {
        const float orig = (float)p[3 * x + c];
        const float target = (float)bgp[3 * x + c];
        p[3 * x + c] = (uchar)std::clamp((int)std::lround(orig * (1.0f - alpha) + target * alpha),
                                         0, 255);
      }
    }
  }
}

}  // namespace editor_detail

// Samples a representative color around (normX, normY) in the rotated image using a small
// 5x5 neighborhood median so a single antialiased pixel or JPEG block never skews sampling.
inline bool sampleColorAtNorm(const cv::Mat& srcBgr, int rotateQuarter, float normX, float normY,
                              ColorSample* out) {
  if (srcBgr.empty() || !out) return false;
  const cv::Mat rot = editor_detail::applyQuarterRotation(srcBgr, rotateQuarter);
  const int h = rot.rows, w = rot.cols;
  if (h < 2 || w < 2) return false;

  const float nx = std::clamp(normX, 0.0f, 1.0f);
  const float ny = std::clamp(normY, 0.0f, 1.0f);
  const int cx = std::clamp((int)std::lround(nx * (float)(w - 1)), 0, w - 1);
  const int cy = std::clamp((int)std::lround(ny * (float)(h - 1)), 0, h - 1);

  std::vector<uchar> bs, gs, rs;
  bs.reserve(25);
  gs.reserve(25);
  rs.reserve(25);
  for (int dy = -2; dy <= 2; ++dy) {
    const int y = std::clamp(cy + dy, 0, h - 1);
    const uchar* p = rot.ptr<uchar>(y);
    for (int dx = -2; dx <= 2; ++dx) {
      const int x = std::clamp(cx + dx, 0, w - 1);
      bs.push_back(p[3 * x]);
      gs.push_back(p[3 * x + 1]);
      rs.push_back(p[3 * x + 2]);
    }
  }
  auto med = [](std::vector<uchar>& v) -> uchar {
    const size_t mid = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + (std::ptrdiff_t)mid, v.end());
    return v[mid];
  };

  out->normX = nx;
  out->normY = ny;
  out->b = med(bs);
  out->g = med(gs);
  out->r = med(rs);

  cv::Mat patch(1, 1, CV_8UC3, cv::Scalar(out->b, out->g, out->r));
  cv::Mat lab;
  cv::cvtColor(patch, lab, cv::COLOR_BGR2Lab);
  const cv::Vec3b lv = lab.at<cv::Vec3b>(0, 0);
  out->labL = (float)lv[0];
  out->labA = (float)lv[1];
  out->labB = (float)lv[2];
  out->chroma = std::hypot(out->labA - 128.0f, out->labB - 128.0f);

  if (out->r >= out->g && out->r >= out->b)
    out->bestChannel = 2;
  else if (out->b >= out->g && out->b >= out->r)
    out->bestChannel = 0;
  else
    out->bestChannel = 1;
  return true;
}

// Applies all configured interactive cleanup operations non-destructively.
// Set `applyCrop = false` during live canvas preview (so the user sees the full image with a
// crop overlay) and `applyCrop = true` before feeding the image to OCR / VLM recognition.
inline cv::Mat applyImageCleanup(const cv::Mat& srcBgr, const ImageCleanupConfig& cfg,
                                 bool applyCrop) {
  if (srcBgr.empty()) return srcBgr;
  if (!cfg.isActive()) return srcBgr;

  cv::Mat img = editor_detail::applyQuarterRotation(srcBgr, cfg.rotateQuarter).clone();
  const int h = img.rows, w = img.cols;
  if (h < 8 || w < 8) return img;

  const bool needColorPass = !cfg.colorSamples.empty() || cfg.autoRedStamp || cfg.autoWatermark;
  const bool needErasePass = cfg.hasEraseStrokes();

  cv::Mat bg;
  if (needColorPass || needErasePass) {
    bg = editor_detail::estimateLocalPaperBg(img);
  }

  cv::Mat scopeMask;
  const bool hasScope = cfg.hasScopeStrokes();
  if (needColorPass && hasScope) {
    scopeMask = editor_detail::rasterizeStrokesMask(cfg.strokes, /*scopeOnly=*/true, w, h);
  }

  const float tol = std::clamp(cfg.tolerance, 8.0f, 80.0f);

  if (needColorPass) {
    cv::Mat gray, lab, guard;
    cv::cvtColor(img, gray, cv::COLOR_BGR2GRAY);
    cv::cvtColor(img, lab, cv::COLOR_BGR2Lab);
    if (cfg.protectText) {
      guard = editor_detail::buildTextAndGridGuard(img, gray);
    }

    // 1) Quick intelligent red-stamp removal (channel recovery preserves dark text underneath).
    if (cfg.autoRedStamp) {
      cv::Mat redMask = cv::Mat::zeros(h, w, CV_8U);
      // Higher tolerance lowers the required redness margin so fainter pink/orange seals clear.
      const int minRedDiff = std::clamp((int)std::lround(46.0f - (tol - 28.0f) * 0.6f), 16, 55);
      const int minR = std::clamp((int)std::lround(125.0f - (tol - 28.0f) * 0.7f), 85, 150);
      for (int y = 0; y < h; ++y) {
        const uchar* p = img.ptr<uchar>(y);
        const uchar* sp = hasScope ? scopeMask.ptr<uchar>(y) : nullptr;
        uchar* dst = redMask.ptr<uchar>(y);
        for (int x = 0; x < w; ++x) {
          if (sp && sp[x] == 0) continue;
          const int b = p[3 * x];
          const int g = p[3 * x + 1];
          const int r = p[3 * x + 2];
          const int maxGB = std::max(g, b);
          if (r >= minR && (r - maxGB) >= minRedDiff && maxGB <= 232) {
            dst[x] = 255;
          }
        }
      }
      // Protect straight red table borders unless the user explicitly painted a scope region.
      if (!hasScope && cv::countNonZero(redMask) > 0) {
        const int hk = std::max(36, w / 10);
        const int vk = std::max(36, h / 8);
        cv::Mat rH, rV, rBorders;
        cv::morphologyEx(redMask, rH, cv::MORPH_OPEN,
                         cv::getStructuringElement(cv::MORPH_RECT, cv::Size(hk, 1)));
        cv::morphologyEx(redMask, rV, cv::MORPH_OPEN,
                         cv::getStructuringElement(cv::MORPH_RECT, cv::Size(1, vk)));
        cv::bitwise_or(rH, rV, rBorders);
        if (cv::countNonZero(rBorders) > 0) {
          cv::dilate(rBorders, rBorders, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3)));
          redMask.setTo(0, rBorders);
        }
      }
      if (cv::countNonZero(redMask) > 0) {
        cv::dilate(redMask, redMask, cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(3, 3)));
        if (hasScope) cv::bitwise_and(redMask, scopeMask, redMask);
        editor_detail::cleanChromaStampChannelRecovery(img, bg, redMask, /*bestChannel=*/2);
        // Refresh Lab/gray after red stamp recovery for downstream watermark steps.
        cv::cvtColor(img, gray, cv::COLOR_BGR2GRAY);
        cv::cvtColor(img, lab, cv::COLOR_BGR2Lab);
      }
    }

    // 2) User eyedropper color samples (handles arbitrary watermark & seal colors).
    for (const auto& sample : cfg.colorSamples) {
      cv::Mat sampleMask = cv::Mat::zeros(h, w, CV_8U);
      const bool isChromaStamp = sample.chroma >= 16.0f;
      // Compute squared threshold in weighted CIE Lab space.
      const float maxDist = isChromaStamp ? (tol * 1.15f) : (tol * 0.85f);
      const float maxDistSq = maxDist * maxDist;
      const float lWeight = isChromaStamp ? 0.50f : 0.90f;
      const float abWeight = isChromaStamp ? 1.35f : 1.15f;

      for (int y = 0; y < h; ++y) {
        const uchar* lp = lab.ptr<uchar>(y);
        const uchar* bgp = bg.ptr<uchar>(y);
        const uchar* p = img.ptr<uchar>(y);
        const uchar* sp = hasScope ? scopeMask.ptr<uchar>(y) : nullptr;
        uchar* dst = sampleMask.ptr<uchar>(y);
        for (int x = 0; x < w; ++x) {
          if (sp && sp[x] == 0) continue;
          // Skip pixels already close to paper background so clean white cells stay untouched.
          const int bgDiff = std::abs((int)p[3 * x] - (int)bgp[3 * x]) +
                             std::abs((int)p[3 * x + 1] - (int)bgp[3 * x + 1]) +
                             std::abs((int)p[3 * x + 2] - (int)bgp[3 * x + 2]);
          if (bgDiff < 18) continue;

          const float dL = ((float)lp[3 * x] - sample.labL) * lWeight;
          const float dA = ((float)lp[3 * x + 1] - sample.labA) * abWeight;
          const float dB = ((float)lp[3 * x + 2] - sample.labB) * abWeight;
          const float distSq = dL * dL + dA * dA + dB * dB;
          if (distSq <= maxDistSq) {
            // For chroma stamps, also require noticeable color tint (chroma) so pure black/gray
            // text that happens to have similar L is never grabbed.
            if (isChromaStamp) {
              const float pxChroma =
                  std::hypot((float)lp[3 * x + 1] - 128.0f, (float)lp[3 * x + 2] - 128.0f);
              if (pxChroma < std::min(10.0f, sample.chroma * 0.35f)) continue;
            }
            dst[x] = 255;
          }
        }
      }

      if (cv::countNonZero(sampleMask) > 0) {
        cv::dilate(sampleMask, sampleMask,
                   cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(3, 3)));
        if (hasScope) cv::bitwise_and(sampleMask, scopeMask, sampleMask);
        if (isChromaStamp) {
          editor_detail::cleanChromaStampChannelRecovery(img, bg, sampleMask, sample.bestChannel);
        } else {
          editor_detail::cleanNeutralWatermarkBlend(img, bg, sampleMask, guard);
        }
        cv::cvtColor(img, gray, cv::COLOR_BGR2GRAY);
        cv::cvtColor(img, lab, cv::COLOR_BGR2Lab);
      }
    }

    // 3) Quick intelligent light/gray watermark removal (controlled by tolerance & scope).
    if (cfg.autoWatermark) {
      cv::Mat wmMask = cv::Mat::zeros(h, w, CV_8U);
      // Darker gray floor shifts down slightly as tolerance increases.
      const int minGray = std::clamp((int)std::lround(178.0f - (tol - 20.0f) * 1.15f), 110, 195);
      const int maxChroma = std::clamp((int)std::lround(18.0f + tol * 0.25f), 16, 38);
      for (int y = 0; y < h; ++y) {
        const uchar* gp = gray.ptr<uchar>(y);
        const uchar* lp = lab.ptr<uchar>(y);
        const uchar* bgp = bg.ptr<uchar>(y);
        const uchar* sp = hasScope ? scopeMask.ptr<uchar>(y) : nullptr;
        uchar* dst = wmMask.ptr<uchar>(y);
        for (int x = 0; x < w; ++x) {
          if (sp && sp[x] == 0) continue;
          const int gVal = gp[x];
          const int bgLum = (bgp[3 * x] + bgp[3 * x + 1] * 2 + bgp[3 * x + 2]) >> 2;
          if (gVal >= minGray && gVal <= bgLum - 6) {
            const float pxChroma =
                std::hypot((float)lp[3 * x + 1] - 128.0f, (float)lp[3 * x + 2] - 128.0f);
            if (pxChroma <= (float)maxChroma) {
              dst[x] = 255;
            }
          }
        }
      }
      if (cv::countNonZero(wmMask) > 0) {
        cv::dilate(wmMask, wmMask, cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(3, 3)));
        if (hasScope) cv::bitwise_and(wmMask, scopeMask, wmMask);
        editor_detail::cleanNeutralWatermarkBlend(img, bg, wmMask, guard);
      }
    }
  }

  // 4) Direct erase brush strokes (cover annotations / logos / stray marks with local paper bg).
  if (needErasePass) {
    cv::Mat eraseMask = editor_detail::rasterizeStrokesMask(cfg.strokes, /*scopeOnly=*/false, w, h);
    if (cv::countNonZero(eraseMask) > 0) {
      cv::Mat softMask;
      cv::GaussianBlur(eraseMask, softMask, cv::Size(3, 3), 0);
      for (int y = 0; y < h; ++y) {
        uchar* p = img.ptr<uchar>(y);
        const uchar* bgp = bg.ptr<uchar>(y);
        const uchar* mp = softMask.ptr<uchar>(y);
        for (int x = 0; x < w; ++x) {
          const int m = mp[x];
          if (m == 0) continue;
          const float alpha = (float)m / 255.0f;
          for (int c = 0; c < 3; ++c) {
            const float orig = (float)p[3 * x + c];
            const float target = (float)bgp[3 * x + c];
            p[3 * x + c] = (uchar)std::clamp(
                (int)std::lround(orig * (1.0f - alpha) + target * alpha), 0, 255);
          }
        }
      }
    }
  }

  // 5) Optional ROI crop (applied for recognition output).
  if (applyCrop && cfg.hasValidCrop()) {
    const int x0 = std::clamp((int)std::lround(cfg.cropX0 * (float)w), 0, w - 1);
    const int y0 = std::clamp((int)std::lround(cfg.cropY0 * (float)h), 0, h - 1);
    const int x1 = std::clamp((int)std::lround(cfg.cropX1 * (float)w), x0 + 1, w);
    const int y1 = std::clamp((int)std::lround(cfg.cropY1 * (float)h), y0 + 1, h);
    if ((x1 - x0) >= 16 && (y1 - y0) >= 16) {
      img = img(cv::Rect(x0, y0, x1 - x0, y1 - y0)).clone();
    }
  }

  return img;
}

}  // namespace tr
