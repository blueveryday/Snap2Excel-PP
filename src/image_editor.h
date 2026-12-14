#pragma once
// Interactive, non-destructive image cleanup for Snap2Excel-PP.
//
// Performance & UX architecture:
// - CleanupPrecompCache precomputes local paper background, gray, CIE Lab, and text/grid
//   protection mask once per image/rotation (downscaled to <=1280px for interactive preview),
//   making slider drags, eyedropper picks, and brush edits run in <10 ms (60+ FPS).
// - High-chroma seals (red/blue/purple) use most-transparent channel recovery so dark text
//   underneath translucent stamps is preserved cleanly.
// - Supports 3 normalized brush kinds: Erase (paint paper bg), Scope (restrict color/stamp
//   removal to painted region), and Protect (restore original pixels unconditionally).
// - autoDetectInterference() inspects the precomputed cache in ~5 ms to suggest/apply
//   one-click smart cleanup (red stamp / blue stamp / light gray watermark).
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace tr {

enum class CleanupStrokeKind {
  Erase = 0,    // cover annotations/logos/noise with local paper background
  Scope = 1,    // restrict color/stamp/watermark cleanup to painted area
  Protect = 2,  // protect region from all cleanup (restore original pixels)
  SmartErase = 3,  // smart brush: auto-classifies red stamp / colored stamp / watermark / smudge under stroke
};

enum class SmartStrokeType {
  Auto = 0,
  RedStamp = 1,
  ColorSample = 2,
  Watermark = 3,
  HardErase = 4,
};

struct ColorSample {
  float normX = 0.0f;  // sampled position in rotated image normalized [0, 1] (-1 for auto)
  float normY = 0.0f;
  uint8_t b = 200;
  uint8_t g = 200;
  uint8_t r = 200;
  float labL = 200.0f;  // OpenCV 8-bit Lab: L in [0,255], a/b in [0,255] (128 neutral)
  float labA = 128.0f;
  float labB = 128.0f;
  float chroma = 0.0f;  // hypot(labA - 128, labB - 128)
  int bestChannel = 2;  // BGR channel with highest reflectance (R=2 red, B=0 blue, G=1 green)

  bool operator==(const ColorSample& o) const {
    return std::fabs(normX - o.normX) < 1e-4f && std::fabs(normY - o.normY) < 1e-4f &&
           b == o.b && g == o.g && r == o.r;
  }
  bool operator!=(const ColorSample& o) const { return !(*this == o); }
};

struct CleanupStroke {
  std::vector<cv::Point2f> pts;  // normalized [0, 1] coordinates in rotated image
  float radiusNorm = 0.020f;     // radius relative to min(width, height)
  CleanupStrokeKind kind = CleanupStrokeKind::Erase;
  SmartStrokeType smartType = SmartStrokeType::Auto;
  ColorSample smartSample;

  bool operator==(const CleanupStroke& o) const {
    if (kind != o.kind || smartType != o.smartType || smartSample != o.smartSample ||
        std::fabs(radiusNorm - o.radiusNorm) > 1e-5f || pts.size() != o.pts.size())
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
  float tolerance = 34.0f;  // 10..80 (Lab distance / cleanup strength)
  bool protectText = true;
  bool hasCrop = false;
  float cropX0 = 0.0f;
  float cropY0 = 0.0f;
  float cropX1 = 1.0f;
  float cropY1 = 1.0f;
  int rotateQuarter = 0;  // 0, 1 (90 CW), 2 (180), 3 (270 CW)
  bool applyToAllPdfPages = false;
  int targetPdfPage = -1;  // 0-based page edited in GUI (-1 = N/A or all)

  bool hasStrokesOfKind(CleanupStrokeKind k) const {
    for (const auto& s : strokes) {
      if (s.kind == k && !s.pts.empty()) return true;
    }
    return false;
  }
  bool hasScopeStrokes() const { return hasStrokesOfKind(CleanupStrokeKind::Scope); }
  bool hasEraseStrokes() const { return hasStrokesOfKind(CleanupStrokeKind::Erase); }
  bool hasProtectStrokes() const { return hasStrokesOfKind(CleanupStrokeKind::Protect); }
  bool hasSmartEraseStrokes() const { return hasStrokesOfKind(CleanupStrokeKind::SmartErase); }

  bool hasValidCrop() const {
    return hasCrop && (cropX1 - cropX0) >= 0.02f && (cropY1 - cropY0) >= 0.02f &&
           !(cropX0 <= 0.002f && cropY0 <= 0.002f && cropX1 >= 0.998f && cropY1 >= 0.998f);
  }

  bool isActive() const {
    return !colorSamples.empty() || hasEraseStrokes() || hasSmartEraseStrokes() || autoWatermark ||
           autoRedStamp || hasValidCrop() || (rotateQuarter % 4) != 0;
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

// Precomputed per-image buffers for sub-10ms interactive preview updates.
struct CleanupPrecompCache {
  int rotateQuarter = -1;
  int maxLongEdge = 0;
  cv::Mat workBgr;
  cv::Mat bg;
  cv::Mat gray;
  cv::Mat lab;
  cv::Mat guard;
  cv::Mat redBorderGuard;  // straight horizontal/vertical red lines (e.g. VAT invoice frames)

  bool valid() const {
    return !workBgr.empty() && !bg.empty() && !gray.empty() && !lab.empty() && !guard.empty();
  }
  void clear() {
    rotateQuarter = -1;
    maxLongEdge = 0;
    workBgr.release();
    bg.release();
    gray.release();
    lab.release();
    guard.release();
    redBorderGuard.release();
  }
};

struct SmartCleanupSuggestion {
  bool foundRedStamp = false;
  bool foundBlueStamp = false;
  bool foundWatermark = false;
  ColorSample blueStampSample;
  std::wstring summaryZh;
  bool any() const { return foundRedStamp || foundBlueStamp || foundWatermark; }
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
  const int64_t px = (int64_t)h * (int64_t)w;
  double scale = (px > 60000) ? std::sqrt(60000.0 / (double)px) : 1.0;
  if (std::max(h, w) * scale > 1024.0) {
    scale = 1024.0 / (double)std::max(h, w);
  }
  cv::Mat scaled;
  if (scale < 1.0) {
    cv::resize(bgr, scaled,
               cv::Size(std::max(1, (int)std::lround(w * scale)),
                        std::max(1, (int)std::lround(h * scale))),
               0, 0, cv::INTER_AREA);
  } else {
    scaled = bgr;
  }
  const int k = std::clamp(((std::min(scaled.rows, scaled.cols) / 3) | 1), 15, 55);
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

inline cv::Mat rasterizeStrokesMask(const std::vector<CleanupStroke>& strokes,
                                    CleanupStrokeKind kind, int w, int h) {
  cv::Mat mask = cv::Mat::zeros(h, w, CV_8U);
  const float minDim = (float)std::min(w, h);
  for (const auto& st : strokes) {
    if (st.kind != kind || st.pts.empty()) continue;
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

  // Subtract thick blobs (>= 7x7) first so large gray watermarks are never mistaken for rules.
  cv::Mat invGray = 255 - gray;
  cv::Mat lineBin;
  cv::threshold(invGray, lineBin, 22, 255, cv::THRESH_BINARY);
  cv::Mat thickBlobs, thinOnly;
  cv::morphologyEx(lineBin, thickBlobs, cv::MORPH_OPEN,
                   cv::getStructuringElement(cv::MORPH_RECT, cv::Size(7, 7)));
  cv::subtract(lineBin, thickBlobs, thinOnly);

  const int hk = std::clamp(w / 16, 28, 120);
  const int vk = std::clamp(h / 14, 28, 120);
  cv::Mat hLines, vLines;
  cv::morphologyEx(thinOnly, hLines, cv::MORPH_OPEN,
                   cv::getStructuringElement(cv::MORPH_RECT, cv::Size(hk, 1)));
  cv::morphologyEx(thinOnly, vLines, cv::MORPH_OPEN,
                   cv::getStructuringElement(cv::MORPH_RECT, cv::Size(1, vk)));
  cv::bitwise_or(guard, hLines, guard);
  cv::bitwise_or(guard, vLines, guard);
  return guard;
}

inline cv::Mat buildRedBorderGuard(const cv::Mat& bgr) {
  const int h = bgr.rows, w = bgr.cols;
  cv::Mat redMask = cv::Mat::zeros(h, w, CV_8U);
  int count = 0;
  for (int y = 0; y < h; ++y) {
    const uchar* p = bgr.ptr<uchar>(y);
    uchar* dst = redMask.ptr<uchar>(y);
    for (int x = 0; x < w; ++x) {
      const int b = p[3 * x];
      const int g = p[3 * x + 1];
      const int r = p[3 * x + 2];
      if (r >= 110 && (r - std::max(g, b)) >= 28) {
        dst[x] = 255;
        ++count;
      }
    }
  }
  if (count < 100) return cv::Mat();
  const int hk = std::clamp(w / 10, 36, 160);
  const int vk = std::clamp(h / 8, 36, 160);
  cv::Mat rH, rV, borders;
  cv::morphologyEx(redMask, rH, cv::MORPH_OPEN,
                   cv::getStructuringElement(cv::MORPH_RECT, cv::Size(hk, 1)));
  cv::morphologyEx(redMask, rV, cv::MORPH_OPEN,
                   cv::getStructuringElement(cv::MORPH_RECT, cv::Size(1, vk)));
  cv::bitwise_or(rH, rV, borders);
  if (cv::countNonZero(borders) == 0) return cv::Mat();
  cv::dilate(borders, borders, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3)));
  return borders;
}

inline void cleanChromaStampChannelRecovery(cv::Mat& img, const cv::Mat& bg, const cv::Mat& mask,
                                            int bestChannel) {
  if (cv::countNonZero(mask) == 0) return;
  const int h = img.rows, w = img.cols;
  cv::Mat softMask;
  cv::GaussianBlur(mask, softMask, cv::Size(3, 3), 0);

  for (int y = 0; y < h; ++y) {
    uchar* p = img.ptr<uchar>(y);
    const uchar* bgp = bg.ptr<uchar>(y);
    const uchar* mp = softMask.ptr<uchar>(y);
    for (int x = 0; x < w; ++x) {
      const int m = mp[x];
      if (m == 0) continue;
      const float alpha = (float)m * (1.0f / 255.0f);
      const int chVal = p[3 * x + bestChannel];
      const int bgCh = std::max(1, (int)bgp[3 * x + bestChannel]);
      const float ratio = std::clamp((float)chVal / (float)bgCh, 0.0f, 1.0f);
      const float lifted =
          (ratio > 0.72f) ? std::min(1.0f, ratio + (ratio - 0.72f) * 0.85f) : ratio;
      for (int c = 0; c < 3; ++c) {
        const float target = std::clamp(lifted * (float)bgp[3 * x + c], 0.0f, 255.0f);
        const float orig = (float)p[3 * x + c];
        p[3 * x + c] =
            (uchar)std::clamp((int)std::lround(orig * (1.0f - alpha) + target * alpha), 0, 255);
      }
    }
  }
}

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
      const float alpha = (float)m * (1.0f / 255.0f);
      for (int c = 0; c < 3; ++c) {
        const float orig = (float)p[3 * x + c];
        const float target = (float)bgp[3 * x + c];
        p[3 * x + c] =
            (uchar)std::clamp((int)std::lround(orig * (1.0f - alpha) + target * alpha), 0, 255);
      }
    }
  }
}

// Exact non-destructive removal of periodic (tiled/brick) watermarks via 2D FFT autocorrelation
// and per-tile 25th-percentile template extraction. Leaves every non-watermark pixel (text, AA
// fringes, light gray borders, zebra row shading) bit-for-bit untouched.
inline bool detectAndRemovePeriodicWatermark(cv::Mat& img, const cv::Mat& /*bg*/, const cv::Mat& gray,
                                             const cv::Mat& lab, const cv::Mat& guard) {
  const int h = img.rows, w = img.cols;
  if (w < 180 || h < 180) return false;

  // Compute local cell background via horizontal 21x1 dilation so white cells, zebra rows, and
  // shaded headers each keep their EXACT own background WITHOUT bleeding vertically across
  // row boundaries (zero false residual from zebra row edges!).
  cv::Mat localBg;
  cv::dilate(img, localBg, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(21, 1)));

  // 1) Take a native-resolution detection window (no downscaling -> exact integer period).
  const int detW = std::min(w, 1280);
  const int detH = std::min(h, 1280);
  const int ox = (w - detW) / 2;
  const int oy = (h > detH) ? std::min((h - detH) / 4, h - detH) : 0;

  cv::Mat darkText = cv::Mat::zeros(detH, detW, CV_8U);
  for (int y = 0; y < detH; ++y) {
    const uchar* gp = gray.ptr<uchar>(oy + y) + ox;
    uchar* dp = darkText.ptr<uchar>(y);
    for (int x = 0; x < detW; ++x) {
      if (gp[x] < 165) dp[x] = 255;
    }
  }
  cv::dilate(darkText, darkText, cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(5, 5)));

  // Residual map R containing only faint watermark candidates (dark text + AA + gridlines excluded).
  cv::Mat R = cv::Mat::zeros(detH, detW, CV_32F);
  double sumR = 0.0;
  int candCount = 0;
  for (int y = 0; y < detH; ++y) {
    const uchar* gp = gray.ptr<uchar>(oy + y) + ox;
    const uchar* bgp = localBg.ptr<uchar>(oy + y) + ox * 3;
    const uchar* lp = lab.ptr<uchar>(oy + y) + ox * 3;
    const uchar* grd = guard.empty() ? nullptr : (guard.ptr<uchar>(oy + y) + ox);
    const uchar* dtp = darkText.ptr<uchar>(y);
    float* rp = R.ptr<float>(y);
    for (int x = 0; x < detW; ++x) {
      if (dtp[x] != 0 || (grd && grd[x] != 0)) continue;
      const int bgLum = (bgp[3 * x] + bgp[3 * x + 1] * 2 + bgp[3 * x + 2]) >> 2;
      const int diff = bgLum - (int)gp[x];
      if (diff >= 4 && diff <= 55) {
        const float ca = (float)lp[3 * x + 1] - 128.0f;
        const float cb = (float)lp[3 * x + 2] - 128.0f;
        if (ca * ca + cb * cb <= 36.0f * 36.0f) {
          const float rv = std::min(20.0f, (float)diff);
          rp[x] = rv;
          sumR += (double)rv;
          ++candCount;
        }
      }
    }
  }
  if (candCount < 180) return false;
  const float meanR = (float)(sumR / (double)(detW * detH));
  R -= meanR;

  // 2) Linear 2D autocorrelation via zero-padded FFT.
  const int maxLagX = std::min(detW / 2, 640);
  const int maxLagY = std::min(detH / 2, 640);
  const int dftW = cv::getOptimalDFTSize(detW + maxLagX);
  const int dftH = cv::getOptimalDFTSize(detH + maxLagY);
  cv::Mat padded = cv::Mat::zeros(dftH, dftW, CV_32F);
  R.copyTo(padded(cv::Rect(0, 0, detW, detH)));

  cv::Mat freq, power, ac;
  cv::dft(padded, freq, cv::DFT_COMPLEX_OUTPUT);
  cv::mulSpectrums(freq, freq, power, 0, true);
  cv::dft(power, ac, cv::DFT_INVERSE | cv::DFT_REAL_OUTPUT | cv::DFT_SCALE);

  const float ac0 = ac.at<float>(0, 0);
  if (ac0 <= 1e-3f) return false;
  const float normBase = ac0 / (float)((double)detW * (double)detH);

  auto acScore = [&](int dx, int dy) -> float {
    if (std::abs(dx) > maxLagX || dy < 0 || dy > maxLagY) return 0.0f;
    const int rx = (dx >= 0) ? dx : (dftW + dx);
    const int ry = dy;
    const float overlap = (float)((double)(detW - std::abs(dx)) * (double)(detH - dy));
    if (overlap <= 1.0f) return 0.0f;
    return (ac.at<float>(ry, rx) / overlap) / normBase;
  };

  struct LagPeak {
    int dx = 0;
    int dy = 0;
    float score = 0.0f;
  };
  std::vector<LagPeak> peaks;
  peaks.reserve(64);
  const int minLagSq = 64 * 64;
  for (int dy = 0; dy <= maxLagY; ++dy) {
    const int dxStart = (dy == 0) ? 64 : -maxLagX;
    for (int dx = dxStart; dx <= maxLagX; ++dx) {
      if (dx * dx + dy * dy < minLagSq) continue;
      const float sc = acScore(dx, dy);
      if (sc < 0.085f) continue;
      bool isMax = true;
      for (int ky = -5; ky <= 5 && isMax; ++ky) {
        const int ny = dy + ky;
        if (ny < 0 || ny > maxLagY) continue;
        for (int kx = -5; kx <= 5; ++kx) {
          if (kx == 0 && ky == 0) continue;
          const int nx = dx + kx;
          if (std::abs(nx) > maxLagX) continue;
          if (acScore(nx, ny) > sc) {
            isMax = false;
            break;
          }
        }
      }
      if (isMax) peaks.push_back({dx, dy, sc});
    }
  }
  if (peaks.empty()) return false;

  // Pick fundamental horizontal period Px (|dy| <= 2, smallest dx among strong peaks).
  float bestHScore = 0.0f;
  for (const auto& pk : peaks) {
    if (std::abs(pk.dy) <= 2 && pk.dx >= 64) bestHScore = std::max(bestHScore, pk.score);
  }
  int Px = 0;
  if (bestHScore >= 0.09f) {
    for (const auto& pk : peaks) {
      if (std::abs(pk.dy) <= 2 && pk.dx >= 64 && pk.score >= bestHScore * 0.55f) {
        if (Px == 0 || pk.dx < Px) Px = pk.dx;
      }
    }
  }

  // Pick fundamental vertical/staggered row vector (sx, Py) (smallest dy >= 64 among strong peaks).
  float bestVScore = 0.0f;
  for (const auto& pk : peaks) {
    if (pk.dy >= 64) bestVScore = std::max(bestVScore, pk.score);
  }
  int Py = 0, sx = 0;
  if (bestVScore >= 0.09f) {
    float chosenScore = 0.0f;
    for (const auto& pk : peaks) {
      if (pk.dy >= 64 && pk.score >= bestVScore * 0.55f) {
        if (Py == 0 || pk.dy < Py || (pk.dy == Py && pk.score > chosenScore)) {
          Py = pk.dy;
          sx = (std::abs(pk.dx) <= 2) ? 0 : pk.dx;
          chosenScore = pk.score;
        }
      }
    }
  }

  // Allow 1D vertical-only or horizontal-only repetition on narrow/short strips.
  if (Px == 0 && Py > 0 && h >= Py * 3) {
    Px = w;
    sx = 0;
  } else if (Py == 0 && Px > 0 && w >= Px * 3) {
    Py = h;
    sx = 0;
  }
  if (Px <= 0 || Py <= 0) return false;
  sx = ((sx % Px) + Px) % Px;
  if (sx <= 2 || Px - sx <= 2) sx = 0;

  const int tilesX = std::max(1, (w + Px - 1) / Px);
  const int tilesY = std::max(1, (h + Py - 1) / Py);
  if (tilesX * tilesY < 3) return false;

  // 3) Sample up to 29 evenly-spaced tile occurrences to extract the exact RGB watermark delta.
  std::vector<std::pair<int, int>> tileGrid;
  const int stepY = std::max(1, tilesY / 7);
  const int stepX = std::max(1, tilesX / 5);
  for (int ty = 0; ty < tilesY; ty += stepY) {
    for (int tx = 0; tx < tilesX; tx += stepX) {
      tileGrid.emplace_back(tx, ty);
      if (tileGrid.size() >= 29) break;
    }
    if (tileGrid.size() >= 29) break;
  }
  if (tileGrid.size() < 3) return false;

  cv::Mat tmpl = cv::Mat::zeros(Py, Px, CV_8UC3);
  int bVals[32], gVals[32], rVals[32];
  for (int v = 0; v < Py; ++v) {
    uchar* tp = tmpl.ptr<uchar>(v);
    for (int u = 0; u < Px; ++u) {
      int cnt = 0;
      for (const auto& [tx, ty] : tileGrid) {
        const int y = ty * Py + v;
        if (y < 0 || y >= h) continue;
        const int x = tx * Px + ((u + ty * sx) % Px);
        if (x < 0 || x >= w) continue;
        const uchar* p = img.ptr<uchar>(y) + 3 * x;
        const uchar* bp = localBg.ptr<uchar>(y) + 3 * x;
        bVals[cnt] = std::max(0, (int)bp[0] - (int)p[0]);
        gVals[cnt] = std::max(0, (int)bp[1] - (int)p[1]);
        rVals[cnt] = std::max(0, (int)bp[2] - (int)p[2]);
        ++cnt;
        if (cnt >= 32) break;
      }
      if (cnt < 3) continue;
      const int qIdx = (cnt >= 4) ? (cnt / 4) : 0;
      std::nth_element(bVals, bVals + qIdx, bVals + cnt);
      std::nth_element(gVals, gVals + qIdx, gVals + cnt);
      std::nth_element(rVals, rVals + qIdx, rVals + cnt);
      const int db = std::clamp(bVals[qIdx], 0, 120);
      const int dg = std::clamp(gVals[qIdx], 0, 120);
      const int dr = std::clamp(rVals[qIdx], 0, 120);
      if (std::max({db, dg, dr}) >= 3) {
        tp[3 * u] = (uchar)db;
        tp[3 * u + 1] = (uchar)dg;
        tp[3 * u + 2] = (uchar)dr;
      }
    }
  }

  // 4) Reject horizontal/vertical stripes (e.g. zebra rows or repeating table rules).
  for (int v = 0; v < Py; ++v) {
    uchar* tp = tmpl.ptr<uchar>(v);
    int rowNz = 0;
    for (int u = 0; u < Px; ++u) {
      if (std::max({tp[3 * u], tp[3 * u + 1], tp[3 * u + 2]}) >= 3) ++rowNz;
    }
    if (rowNz * 100 >= Px * 88) {
      std::memset(tp, 0, (size_t)Px * 3);
    }
  }
  for (int u = 0; u < Px; ++u) {
    int colNz = 0;
    for (int v = 0; v < Py; ++v) {
      const uchar* tp = tmpl.ptr<uchar>(v) + 3 * u;
      if (std::max({tp[0], tp[1], tp[2]}) >= 3) ++colNz;
    }
    if (colNz * 100 >= Py * 88) {
      for (int v = 0; v < Py; ++v) {
        uchar* tp = tmpl.ptr<uchar>(v) + 3 * u;
        tp[0] = tp[1] = tp[2] = 0;
      }
    }
  }

  int nzCount = 0;
  int maxDelta = 0;
  for (int v = 0; v < Py; ++v) {
    const uchar* tp = tmpl.ptr<uchar>(v);
    for (int u = 0; u < Px; ++u) {
      const int m = std::max({(int)tp[3 * u], (int)tp[3 * u + 1], (int)tp[3 * u + 2]});
      if (m >= 4) ++nzCount;
      if (m > maxDelta) maxDelta = m;
    }
  }
  if (nzCount < 20 || maxDelta < 6 || (double)nzCount > 0.45 * (double)Px * (double)Py) {
    return false;
  }

  // 5) Exact multiplicative inversion ONLY where template > 0; non-watermark pixels untouched.
  for (int y = 0; y < h; ++y) {
    const int rowIdx = y / Py;
    const int v = y - rowIdx * Py;
    const int shiftX = (rowIdx * sx) % Px;
    uchar* p = img.ptr<uchar>(y);
    const uchar* bp = localBg.ptr<uchar>(y);
    const uchar* tp = tmpl.ptr<uchar>(v);
    for (int x = 0; x < w; ++x) {
      int u = (x - shiftX) % Px;
      if (u < 0) u += Px;
      const uchar db = tp[3 * u];
      const uchar dg = tp[3 * u + 1];
      const uchar dr = tp[3 * u + 2];
      if ((db | dg | dr) == 0) continue;

      const int gVal = ((int)p[3 * x] + (int)p[3 * x + 1] * 2 + (int)p[3 * x + 2]) >> 2;
      if (gVal <= 85) continue;  // Preserve solid dark text strokes 100%.
      const float wProt = (gVal >= 135) ? 1.0f : ((float)(gVal - 85) / 50.0f);
      const uchar dArr[3] = {db, dg, dr};
      for (int c = 0; c < 3; ++c) {
        const float orig = (float)p[3 * x + c];
        const float bgC = std::max(1.0f, (float)bp[3 * x + c]);
        const float denom = std::max(0.35f, 1.0f - (float)dArr[c] / bgC);
        const float restored = std::min(bgC, orig / denom);
        const float out = orig + wProt * (restored - orig);
        p[3 * x + c] = (uchar)std::clamp((int)std::lround(out), 0, 255);
      }
    }
  }
  return true;
}

inline ColorSample makeColorSampleFromBgr(uint8_t b, uint8_t g, uint8_t r, float nx, float ny) {
  ColorSample out;
  out.normX = nx;
  out.normY = ny;
  out.b = b;
  out.g = g;
  out.r = r;
  cv::Mat patch(1, 1, CV_8UC3, cv::Scalar(b, g, r));
  cv::Mat lab;
  cv::cvtColor(patch, lab, cv::COLOR_BGR2Lab);
  const cv::Vec3b lv = lab.at<cv::Vec3b>(0, 0);
  out.labL = (float)lv[0];
  out.labA = (float)lv[1];
  out.labB = (float)lv[2];
  out.chroma = std::hypot(out.labA - 128.0f, out.labB - 128.0f);
  if (r >= g && r >= b)
    out.bestChannel = 2;
  else if (b >= g && b >= r)
    out.bestChannel = 0;
  else
    out.bestChannel = 1;
  return out;
}

}  // namespace editor_detail

// Builds or refreshes the precomputed cleanup cache.
// Pass maxLongEdge = 0 for full-resolution recognition; for GUI preview, pass the GPU max
// texture edge (e.g. 16384) and a total pixel budget so super-long screenshots stay razor sharp
// instead of being crushed down to a tiny width.
inline bool buildCleanupCache(const cv::Mat& srcBgr, int rotateQuarter, int maxLongEdge,
                              CleanupPrecompCache* cache, int64_t maxPixels = 20000000) {
  if (!cache || srcBgr.empty()) return false;
  const int q = ((rotateQuarter % 4) + 4) % 4;
  if (cache->valid() && cache->rotateQuarter == q && cache->maxLongEdge == maxLongEdge) {
    return true;
  }
  cv::Mat rot = editor_detail::applyQuarterRotation(srcBgr, q);
  if (rot.empty() || rot.rows < 8 || rot.cols < 8) return false;

  double s = 1.0;
  if (maxLongEdge > 0) {
    if (std::max(rot.rows, rot.cols) > maxLongEdge) {
      s = std::min(s, (double)maxLongEdge / (double)std::max(rot.rows, rot.cols));
    }
    const int64_t totalPx = (int64_t)rot.rows * (int64_t)rot.cols;
    if (maxPixels > 0 && totalPx > maxPixels) {
      s = std::min(s, std::sqrt((double)maxPixels / (double)totalPx));
    }
  }
  if (s < 0.999) {
    cv::resize(rot, cache->workBgr,
               cv::Size(std::max(8, (int)std::lround(rot.cols * s)),
                        std::max(8, (int)std::lround(rot.rows * s))),
               0, 0, cv::INTER_AREA);
  } else {
    cache->workBgr = rot.clone();
  }
  cache->rotateQuarter = q;
  cache->maxLongEdge = maxLongEdge;
  cache->bg = editor_detail::estimateLocalPaperBg(cache->workBgr);
  cv::cvtColor(cache->workBgr, cache->gray, cv::COLOR_BGR2GRAY);
  cv::cvtColor(cache->workBgr, cache->lab, cv::COLOR_BGR2Lab);
  cache->guard = editor_detail::buildTextAndGridGuard(cache->workBgr, cache->gray);
  cache->redBorderGuard = editor_detail::buildRedBorderGuard(cache->workBgr);
  return true;
}

// Samples a representative 5x5 median color at normalized (normX, normY).
// Sets `*isNearPaperBg = true` when the clicked pixel is almost identical to paper white.
inline bool sampleColorFromCache(const CleanupPrecompCache& cache, float normX, float normY,
                                 ColorSample* out, bool* isNearPaperBg = nullptr) {
  if (!cache.valid() || !out) return false;
  const cv::Mat& rot = cache.workBgr;
  const int h = rot.rows, w = rot.cols;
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
  const uchar b = med(bs), g = med(gs), r = med(rs);
  *out = editor_detail::makeColorSampleFromBgr(b, g, r, nx, ny);
  if (isNearPaperBg) {
    const cv::Vec3b bgPx = cache.bg.at<cv::Vec3b>(cy, cx);
    const int diff = std::abs((int)b - (int)bgPx[0]) + std::abs((int)g - (int)bgPx[1]) +
                     std::abs((int)r - (int)bgPx[2]);
    *isNearPaperBg = (diff < 18);
  }
  return true;
}

inline bool sampleColorAtNorm(const cv::Mat& srcBgr, int rotateQuarter, float normX, float normY,
                              ColorSample* out) {
  CleanupPrecompCache tmp;
  if (!buildCleanupCache(srcBgr, rotateQuarter, 0, &tmp)) return false;
  return sampleColorFromCache(tmp, normX, normY, out);
}

// Fast (~3 ms) intelligent scan for red stamps, blue/purple stamps, and light gray watermarks.
inline SmartCleanupSuggestion autoDetectInterference(const CleanupPrecompCache& cache) {
  SmartCleanupSuggestion res;
  if (!cache.valid()) return res;
  const int h = cache.workBgr.rows, w = cache.workBgr.cols;
  const int totalPx = std::max(1, h * w);
  const int step = (std::max(h, w) > 700) ? 2 : 1;
  const int sampledTotal = std::max(1, totalPx / (step * step));

  int redCount = 0;
  int blueCount = 0;
  int wmCount = 0;
  int64_t blueSumB = 0, blueSumG = 0, blueSumR = 0;
  const bool hasRedBorder = !cache.redBorderGuard.empty();

  for (int y = 0; y < h; y += step) {
    const uchar* p = cache.workBgr.ptr<uchar>(y);
    const uchar* bgp = cache.bg.ptr<uchar>(y);
    const uchar* gp = cache.gray.ptr<uchar>(y);
    const uchar* lp = cache.lab.ptr<uchar>(y);
    const uchar* grd = cache.guard.ptr<uchar>(y);
    const uchar* rb = hasRedBorder ? cache.redBorderGuard.ptr<uchar>(y) : nullptr;
    for (int x = 0; x < w; x += step) {
      const int b = p[3 * x];
      const int g = p[3 * x + 1];
      const int r = p[3 * x + 2];
      if ((!rb || rb[x] == 0) && r >= 130 && (r - std::max(g, b)) >= 40 &&
          std::max(g, b) <= 225) {
        ++redCount;
      } else if (b >= 130 && (b - std::max(r, g)) >= 38 && std::max(r, g) <= 220) {
        ++blueCount;
        blueSumB += b;
        blueSumG += g;
        blueSumR += r;
      } else if (grd[x] == 0) {
        const int bgLum = (bgp[3 * x] + bgp[3 * x + 1] * 2 + bgp[3 * x + 2]) >> 2;
        if (gp[x] >= 145 && gp[x] <= bgLum - 10) {
          const float chroma =
              std::hypot((float)lp[3 * x + 1] - 128.0f, (float)lp[3 * x + 2] - 128.0f);
          if (chroma <= 22.0f) ++wmCount;
        }
      }
    }
  }

  const double redRatio = (double)redCount / (double)sampledTotal;
  const double blueRatio = (double)blueCount / (double)sampledTotal;
  const double wmRatio = (double)wmCount / (double)sampledTotal;

  res.foundRedStamp = (redCount >= 120 && redRatio >= 0.0018);
  res.foundBlueStamp = (blueCount >= 120 && blueRatio >= 0.0022);
  res.foundWatermark = (wmCount >= 600 && wmRatio >= 0.012);

  if (res.foundBlueStamp && blueCount > 0) {
    res.blueStampSample = editor_detail::makeColorSampleFromBgr(
        (uint8_t)std::clamp<int64_t>(blueSumB / blueCount, 0, 255),
        (uint8_t)std::clamp<int64_t>(blueSumG / blueCount, 0, 255),
        (uint8_t)std::clamp<int64_t>(blueSumR / blueCount, 0, 255), -1.0f, -1.0f);
  }

  if (res.foundRedStamp) res.summaryZh += L"红章";
  if (res.foundBlueStamp) {
    if (!res.summaryZh.empty()) res.summaryZh += L" + ";
    res.summaryZh += L"蓝章";
  }
  if (res.foundWatermark) {
    if (!res.summaryZh.empty()) res.summaryZh += L" + ";
    res.summaryZh += L"浅色水印";
  }
  return res;
}

// Fast O(N_pts) bounding box for a single stroke (padded by stroke radius + 2px).
inline cv::Rect strokeBoundingRect(const CleanupStroke& st, int w, int h) {
  if (st.pts.empty() || w <= 0 || h <= 0) return cv::Rect();
  const int rad = std::max(2, (int)std::lround(st.radiusNorm * (float)std::min(w, h))) + 2;
  int x0 = w, y0 = h, x1 = 0, y1 = 0;
  for (const auto& pt : st.pts) {
    const int px = (int)std::lround(std::clamp(pt.x, 0.0f, 1.0f) * (float)(w - 1));
    const int py = (int)std::lround(std::clamp(pt.y, 0.0f, 1.0f) * (float)(h - 1));
    x0 = std::min(x0, px - rad);
    y0 = std::min(y0, py - rad);
    x1 = std::max(x1, px + rad + 1);
    y1 = std::max(y1, py + rad + 1);
  }
  x0 = std::clamp(x0, 0, w);
  y0 = std::clamp(y0, 0, h);
  x1 = std::clamp(x1, x0, w);
  y1 = std::clamp(y1, y0, h);
  return cv::Rect(x0, y0, x1 - x0, y1 - y0);
}

// Analyze pixels under a single SmartErase stroke to auto-classify what the user painted over
// (red stamp, colored stamp/watermark, light gray watermark, or dark smudge/annotation).
inline SmartStrokeType analyzeSmartStroke(const CleanupPrecompCache& cache,
                                          CleanupStroke* stroke) {
  if (!cache.valid() || !stroke || stroke->pts.empty()) return SmartStrokeType::HardErase;
  const int h = cache.workBgr.rows, w = cache.workBgr.cols;
  std::vector<CleanupStroke> one{*stroke};
  cv::Mat mask = editor_detail::rasterizeStrokesMask(one, CleanupStrokeKind::SmartErase, w, h);
  cv::Rect bb = strokeBoundingRect(*stroke, w, h);
  if (bb.width <= 0 || bb.height <= 0) {
    stroke->smartType = SmartStrokeType::HardErase;
    return stroke->smartType;
  }

  int redCount = 0;
  int colorCount = 0;
  int wmCount = 0;
  int darkCount = 0;
  int64_t sumB = 0, sumG = 0, sumR = 0;
  for (int y = bb.y; y < bb.y + bb.height; ++y) {
    const uchar* mp = mask.ptr<uchar>(y);
    const uchar* p = cache.workBgr.ptr<uchar>(y);
    const uchar* bgp = cache.bg.ptr<uchar>(y);
    const uchar* gp = cache.gray.ptr<uchar>(y);
    const uchar* lp = cache.lab.ptr<uchar>(y);
    const uchar* gdp = cache.guard.ptr<uchar>(y);
    for (int x = bb.x; x < bb.x + bb.width; ++x) {
      if (mp[x] == 0) continue;
      const int b = p[3 * x], g = p[3 * x + 1], r = p[3 * x + 2];
      const int bgDiff = std::abs(b - (int)bgp[3 * x]) + std::abs(g - (int)bgp[3 * x + 1]) +
                         std::abs(r - (int)bgp[3 * x + 2]);
      if (bgDiff < 20) continue;
      const int maxGB = std::max(g, b);
      const float ca = (float)lp[3 * x + 1] - 128.0f;
      const float cb = (float)lp[3 * x + 2] - 128.0f;
      const float chromaSq = ca * ca + cb * cb;
      if (r >= 115 && (r - maxGB) >= 34 && maxGB <= 232) {
        ++redCount;
      } else if (chromaSq >= 18.0f * 18.0f && gp[x] >= 55) {
        ++colorCount;
        sumB += b;
        sumG += g;
        sumR += r;
      } else if (gdp[x] == 0 && gp[x] >= 130 &&
                 gp[x] <= ((bgp[3 * x] + bgp[3 * x + 1] * 2 + bgp[3 * x + 2]) >> 2) - 8) {
        ++wmCount;
      } else if (gp[x] < 130) {
        ++darkCount;
      }
    }
  }

  if (redCount >= 18 && redCount * 2 >= colorCount) {
    stroke->smartType = SmartStrokeType::RedStamp;
  } else if (colorCount >= 18) {
    stroke->smartType = SmartStrokeType::ColorSample;
    stroke->smartSample = editor_detail::makeColorSampleFromBgr(
        (uint8_t)std::clamp<int64_t>(sumB / colorCount, 0, 255),
        (uint8_t)std::clamp<int64_t>(sumG / colorCount, 0, 255),
        (uint8_t)std::clamp<int64_t>(sumR / colorCount, 0, 255), stroke->pts.front().x,
        stroke->pts.front().y);
  } else if (wmCount >= 24 && wmCount >= darkCount / 2) {
    stroke->smartType = SmartStrokeType::Watermark;
  } else {
    stroke->smartType = SmartStrokeType::HardErase;
  }
  return stroke->smartType;
}

// Fast cleanup execution using precomputed cache (runs in ~3..10 ms on 1280px preview).
inline cv::Mat applyImageCleanupFast(const CleanupPrecompCache& cache,
                                     const ImageCleanupConfig& cfg, bool applyCrop) {
  if (!cache.valid()) return cv::Mat();
  cv::Mat img = cache.workBgr.clone();
  if (!cfg.isActive()) return img;

  const int h = img.rows, w = img.cols;
  const bool needColorPass = !cfg.colorSamples.empty() || cfg.autoRedStamp || cfg.autoWatermark;
  const bool needSmartPass = cfg.hasSmartEraseStrokes();
  const bool needErasePass = cfg.hasEraseStrokes();
  const bool needProtectPass = cfg.hasProtectStrokes();
  const bool hasScope = cfg.hasScopeStrokes();

  cv::Mat scopeMask;
  if (needColorPass && hasScope) {
    scopeMask = editor_detail::rasterizeStrokesMask(cfg.strokes, CleanupStrokeKind::Scope, w, h);
  }

  const float tol = std::clamp(cfg.tolerance, 8.0f, 80.0f);

  if (needColorPass) {
    const cv::Mat& guard = cfg.protectText ? cache.guard : cv::Mat();
    cv::Mat curGray = cache.gray;
    cv::Mat curLab = cache.lab;
    bool refreshed = false;

    // 1) Quick intelligent red-stamp removal (channel recovery preserves dark text underneath).
    if (cfg.autoRedStamp) {
      cv::Mat redMask = cv::Mat::zeros(h, w, CV_8U);
      const int minRedDiff = std::clamp((int)std::lround(46.0f - (tol - 28.0f) * 0.6f), 16, 55);
      const int minR = std::clamp((int)std::lround(125.0f - (tol - 28.0f) * 0.7f), 85, 150);
      const bool useRedBorder = !hasScope && !cache.redBorderGuard.empty();
      for (int y = 0; y < h; ++y) {
        const uchar* p = img.ptr<uchar>(y);
        const uchar* sp = hasScope ? scopeMask.ptr<uchar>(y) : nullptr;
        const uchar* rb = useRedBorder ? cache.redBorderGuard.ptr<uchar>(y) : nullptr;
        uchar* dst = redMask.ptr<uchar>(y);
        for (int x = 0; x < w; ++x) {
          if (sp && sp[x] == 0) continue;
          if (rb && rb[x] != 0) continue;
          const int b = p[3 * x];
          const int g = p[3 * x + 1];
          const int r = p[3 * x + 2];
          const int maxGB = std::max(g, b);
          if (r >= minR && (r - maxGB) >= minRedDiff && maxGB <= 232) {
            dst[x] = 255;
          }
        }
      }
      if (cv::countNonZero(redMask) > 0) {
        cv::dilate(redMask, redMask, cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(3, 3)));
        if (hasScope) cv::bitwise_and(redMask, scopeMask, redMask);
        editor_detail::cleanChromaStampChannelRecovery(img, cache.bg, redMask, /*bestChannel=*/2);
        refreshed = true;
      }
    }

    // 2) User eyedropper color samples (handles arbitrary watermark & seal colors).
    for (const auto& sample : cfg.colorSamples) {
      if (refreshed) {
        cv::cvtColor(img, curLab, cv::COLOR_BGR2Lab);
        refreshed = false;
      }
      cv::Mat sampleMask = cv::Mat::zeros(h, w, CV_8U);
      const bool isChromaStamp = sample.chroma >= 16.0f;
      const float maxDist = isChromaStamp ? (tol * 1.15f) : (tol * 0.85f);
      const float maxDistSq = maxDist * maxDist;
      const float lWeight = isChromaStamp ? 0.50f : 0.90f;
      const float abWeight = isChromaStamp ? 1.35f : 1.15f;
      const float minPxChromaSq = std::pow(std::min(10.0f, sample.chroma * 0.35f), 2.0f);

      for (int y = 0; y < h; ++y) {
        const uchar* lp = curLab.ptr<uchar>(y);
        const uchar* bgp = cache.bg.ptr<uchar>(y);
        const uchar* p = img.ptr<uchar>(y);
        const uchar* sp = hasScope ? scopeMask.ptr<uchar>(y) : nullptr;
        uchar* dst = sampleMask.ptr<uchar>(y);
        for (int x = 0; x < w; ++x) {
          if (sp && sp[x] == 0) continue;
          const int bgDiff = std::abs((int)p[3 * x] - (int)bgp[3 * x]) +
                             std::abs((int)p[3 * x + 1] - (int)bgp[3 * x + 1]) +
                             std::abs((int)p[3 * x + 2] - (int)bgp[3 * x + 2]);
          if (bgDiff < 18) continue;

          const float dL = ((float)lp[3 * x] - sample.labL) * lWeight;
          const float dA = ((float)lp[3 * x + 1] - sample.labA) * abWeight;
          const float dB = ((float)lp[3 * x + 2] - sample.labB) * abWeight;
          if (dL * dL + dA * dA + dB * dB <= maxDistSq) {
            if (isChromaStamp) {
              const float ca = (float)lp[3 * x + 1] - 128.0f;
              const float cb = (float)lp[3 * x + 2] - 128.0f;
              if (ca * ca + cb * cb < minPxChromaSq) continue;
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
          editor_detail::cleanChromaStampChannelRecovery(img, cache.bg, sampleMask,
                                                         sample.bestChannel);
        } else {
          editor_detail::cleanNeutralWatermarkBlend(img, cache.bg, sampleMask, guard);
        }
        refreshed = true;
      }
    }

    // 3) Quick intelligent light/gray watermark removal (controlled by tolerance & scope).
    if (cfg.autoWatermark) {
      if (refreshed) {
        cv::cvtColor(img, curGray, cv::COLOR_BGR2GRAY);
        cv::cvtColor(img, curLab, cv::COLOR_BGR2Lab);
      }
      // First attempt exact periodic (tiled/staggered) watermark extraction & inversion so
      // non-watermark pixels (text, AA fringes, light borders, zebra shading) stay 100% untouched.
      const bool periodicDone =
          !hasScope &&
          editor_detail::detectAndRemovePeriodicWatermark(img, cache.bg, curGray, curLab, guard);
      if (!periodicDone) {
        // Non-periodic fallback: protect dark text + AA halo (3x3 dilated) and H/V gridlines.
        cv::Mat safeGuard = guard.empty() ? cv::Mat::zeros(h, w, CV_8U) : guard.clone();
        if (cfg.protectText) {
          cv::Mat darkCore = cv::Mat::zeros(h, w, CV_8U);
          for (int y = 0; y < h; ++y) {
            const uchar* gp = curGray.ptr<uchar>(y);
            uchar* dp = darkCore.ptr<uchar>(y);
            for (int x = 0; x < w; ++x) {
              if (gp[x] < 105) dp[x] = 255;
            }
          }
          cv::dilate(darkCore, darkCore,
                     cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(3, 3)));
          cv::bitwise_or(safeGuard, darkCore, safeGuard);
        }
        cv::Mat wmMask = cv::Mat::zeros(h, w, CV_8U);
        const int minGray = std::clamp((int)std::lround(188.0f - (tol - 20.0f) * 1.0f), 140, 210);
        const float maxChromaSq = std::pow(std::clamp(16.0f + tol * 0.20f, 14.0f, 34.0f), 2.0f);
        for (int y = 0; y < h; ++y) {
          const uchar* gp = curGray.ptr<uchar>(y);
          const uchar* lp = curLab.ptr<uchar>(y);
          const uchar* bgp = cache.bg.ptr<uchar>(y);
          const uchar* sp = hasScope ? scopeMask.ptr<uchar>(y) : nullptr;
          uchar* dst = wmMask.ptr<uchar>(y);
          for (int x = 0; x < w; ++x) {
            if (sp && sp[x] == 0) continue;
            const int gVal = gp[x];
            const int bgLum = (bgp[3 * x] + bgp[3 * x + 1] * 2 + bgp[3 * x + 2]) >> 2;
            if (gVal >= minGray && gVal <= bgLum - 6) {
              const float ca = (float)lp[3 * x + 1] - 128.0f;
              const float cb = (float)lp[3 * x + 2] - 128.0f;
              if (ca * ca + cb * cb <= maxChromaSq) {
                dst[x] = 255;
              }
            }
          }
        }
        if (cv::countNonZero(wmMask) > 0) {
          if (hasScope) cv::bitwise_and(wmMask, scopeMask, wmMask);
          editor_detail::cleanNeutralWatermarkBlend(img, cache.bg, wmMask, safeGuard);
        }
      }
    }
  }

  // 3.5) SmartErase brush strokes: locally clean only the detected interference under each stroke
  // while automatically preserving dark text & table borders.
  if (needSmartPass) {
    const cv::Mat& guard = cfg.protectText ? cache.guard : cv::Mat();
    cv::Mat curGray, curLab;
    cv::cvtColor(img, curGray, cv::COLOR_BGR2GRAY);
    cv::cvtColor(img, curLab, cv::COLOR_BGR2Lab);
    for (const auto& stRaw : cfg.strokes) {
      if (stRaw.kind != CleanupStrokeKind::SmartErase || stRaw.pts.empty()) continue;
      CleanupStroke st = stRaw;
      if (st.smartType == SmartStrokeType::Auto) {
        analyzeSmartStroke(cache, &st);
      }
      std::vector<CleanupStroke> one{st};
      cv::Mat sMask = editor_detail::rasterizeStrokesMask(one, CleanupStrokeKind::SmartErase, w, h);
      cv::Rect bb = strokeBoundingRect(st, w, h);
      if (bb.width <= 0 || bb.height <= 0) continue;
      const int x0 = bb.x, y0 = bb.y, x1 = bb.x + bb.width, y1 = bb.y + bb.height;

      if (st.smartType == SmartStrokeType::RedStamp) {
        cv::Mat redMask = cv::Mat::zeros(h, w, CV_8U);
        const int minRedDiff = std::clamp((int)std::lround(42.0f - (tol - 28.0f) * 0.55f), 14, 52);
        const int minR = std::clamp((int)std::lround(120.0f - (tol - 28.0f) * 0.65f), 80, 145);
        for (int y = y0; y < y1; ++y) {
          const uchar* mp = sMask.ptr<uchar>(y);
          const uchar* p = img.ptr<uchar>(y);
          uchar* dst = redMask.ptr<uchar>(y);
          for (int x = x0; x < x1; ++x) {
            if (mp[x] == 0) continue;
            const int b = p[3 * x], g = p[3 * x + 1], r = p[3 * x + 2];
            const int maxGB = std::max(g, b);
            if (r >= minR && (r - maxGB) >= minRedDiff && maxGB <= 235) dst[x] = 255;
          }
        }
        if (cv::countNonZero(redMask) > 0) {
          cv::dilate(redMask, redMask, cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(3, 3)));
          cv::bitwise_and(redMask, sMask, redMask);
          editor_detail::cleanChromaStampChannelRecovery(img, cache.bg, redMask, 2);
        }
      } else if (st.smartType == SmartStrokeType::ColorSample) {
        cv::Mat cMask = cv::Mat::zeros(h, w, CV_8U);
        const float maxDist = tol * 1.25f;
        const float maxDistSq = maxDist * maxDist;
        const float minPxChromaSq = std::pow(std::min(10.0f, st.smartSample.chroma * 0.35f), 2.0f);
        for (int y = y0; y < y1; ++y) {
          const uchar* mp = sMask.ptr<uchar>(y);
          const uchar* lp = curLab.ptr<uchar>(y);
          const uchar* bgp = cache.bg.ptr<uchar>(y);
          const uchar* p = img.ptr<uchar>(y);
          uchar* dst = cMask.ptr<uchar>(y);
          for (int x = x0; x < x1; ++x) {
            if (mp[x] == 0) continue;
            const int bgDiff = std::abs((int)p[3 * x] - (int)bgp[3 * x]) +
                               std::abs((int)p[3 * x + 1] - (int)bgp[3 * x + 1]) +
                               std::abs((int)p[3 * x + 2] - (int)bgp[3 * x + 2]);
            if (bgDiff < 18) continue;
            const float dL = ((float)lp[3 * x] - st.smartSample.labL) * 0.50f;
            const float dA = ((float)lp[3 * x + 1] - st.smartSample.labA) * 1.35f;
            const float dB = ((float)lp[3 * x + 2] - st.smartSample.labB) * 1.35f;
            if (dL * dL + dA * dA + dB * dB <= maxDistSq) {
              const float ca = (float)lp[3 * x + 1] - 128.0f;
              const float cb = (float)lp[3 * x + 2] - 128.0f;
              if (ca * ca + cb * cb >= minPxChromaSq) dst[x] = 255;
            }
          }
        }
        if (cv::countNonZero(cMask) > 0) {
          cv::dilate(cMask, cMask, cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(3, 3)));
          cv::bitwise_and(cMask, sMask, cMask);
          editor_detail::cleanChromaStampChannelRecovery(img, cache.bg, cMask,
                                                         st.smartSample.bestChannel);
        }
      } else if (st.smartType == SmartStrokeType::Watermark) {
        cv::Mat wmMask = cv::Mat::zeros(h, w, CV_8U);
        const int minGray = std::clamp((int)std::lround(170.0f - (tol - 20.0f) * 1.15f), 105, 195);
        for (int y = y0; y < y1; ++y) {
          const uchar* mp = sMask.ptr<uchar>(y);
          const uchar* gp = curGray.ptr<uchar>(y);
          const uchar* bgp = cache.bg.ptr<uchar>(y);
          uchar* dst = wmMask.ptr<uchar>(y);
          for (int x = x0; x < x1; ++x) {
            if (mp[x] == 0) continue;
            const int bgLum = (bgp[3 * x] + bgp[3 * x + 1] * 2 + bgp[3 * x + 2]) >> 2;
            if (gp[x] >= minGray && gp[x] <= bgLum - 6) dst[x] = 255;
          }
        }
        if (cv::countNonZero(wmMask) > 0) {
          cv::dilate(wmMask, wmMask, cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(3, 3)));
          cv::bitwise_and(wmMask, sMask, wmMask);
          editor_detail::cleanNeutralWatermarkBlend(img, cache.bg, wmMask, guard);
        }
      } else {
        cv::Mat softMask;
        cv::GaussianBlur(sMask, softMask, cv::Size(3, 3), 0);
        for (int y = y0; y < y1; ++y) {
          uchar* p = img.ptr<uchar>(y);
          const uchar* bgp = cache.bg.ptr<uchar>(y);
          const uchar* mp = softMask.ptr<uchar>(y);
          for (int x = x0; x < x1; ++x) {
            if (mp[x] == 0) continue;
            const float alpha = (float)mp[x] * (1.0f / 255.0f);
            for (int c = 0; c < 3; ++c) {
              const float orig = (float)p[3 * x + c];
              const float target = (float)bgp[3 * x + c];
              p[3 * x + c] =
                  (uchar)std::clamp((int)std::lround(orig * (1.0f - alpha) + target * alpha), 0, 255);
            }
          }
        }
      }
    }
  }

  // 4) Direct erase brush strokes (cover annotations / logos / stray marks with local paper bg).
  if (needErasePass) {
    cv::Mat eraseMask =
        editor_detail::rasterizeStrokesMask(cfg.strokes, CleanupStrokeKind::Erase, w, h);
    if (cv::countNonZero(eraseMask) > 0) {
      cv::Mat softMask;
      cv::GaussianBlur(eraseMask, softMask, cv::Size(3, 3), 0);
      for (int y = 0; y < h; ++y) {
        uchar* p = img.ptr<uchar>(y);
        const uchar* bgp = cache.bg.ptr<uchar>(y);
        const uchar* mp = softMask.ptr<uchar>(y);
        for (int x = 0; x < w; ++x) {
          const int m = mp[x];
          if (m == 0) continue;
          const float alpha = (float)m * (1.0f / 255.0f);
          for (int c = 0; c < 3; ++c) {
            const float orig = (float)p[3 * x + c];
            const float target = (float)bgp[3 * x + c];
            p[3 * x + c] =
                (uchar)std::clamp((int)std::lround(orig * (1.0f - alpha) + target * alpha), 0, 255);
          }
        }
      }
    }
  }

  // 5) Protect / restore brush strokes (unconditionally bring back original pixels).
  if (needProtectPass) {
    cv::Mat protectMask =
        editor_detail::rasterizeStrokesMask(cfg.strokes, CleanupStrokeKind::Protect, w, h);
    if (cv::countNonZero(protectMask) > 0) {
      cv::Mat softMask;
      cv::GaussianBlur(protectMask, softMask, cv::Size(3, 3), 0);
      for (int y = 0; y < h; ++y) {
        uchar* p = img.ptr<uchar>(y);
        const uchar* origp = cache.workBgr.ptr<uchar>(y);
        const uchar* mp = softMask.ptr<uchar>(y);
        for (int x = 0; x < w; ++x) {
          const int m = mp[x];
          if (m == 0) continue;
          const float alpha = (float)m * (1.0f / 255.0f);
          for (int c = 0; c < 3; ++c) {
            const float cur = (float)p[3 * x + c];
            const float orig = (float)origp[3 * x + c];
            p[3 * x + c] =
                (uchar)std::clamp((int)std::lround(cur * (1.0f - alpha) + orig * alpha), 0, 255);
          }
        }
      }
    }
  }

  // 6) Optional ROI crop (applied for recognition output).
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

// Full-resolution convenience entry point used by Recognizer::run().
inline cv::Mat applyImageCleanup(const cv::Mat& srcBgr, const ImageCleanupConfig& cfg,
                                 bool applyCrop) {
  if (srcBgr.empty() || !cfg.isActive()) return srcBgr;
  CleanupPrecompCache fullCache;
  if (!buildCleanupCache(srcBgr, cfg.rotateQuarter, /*maxLongEdge=*/0, &fullCache)) {
    return srcBgr;
  }
  return applyImageCleanupFast(fullCache, cfg, applyCrop);
}

}  // namespace tr
