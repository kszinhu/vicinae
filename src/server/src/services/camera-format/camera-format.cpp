#include <private/qcameradevice_p.h>

#include <QVideoFrame>

#include <cmath>
#include <limits>
#include <memory>

#include "services/camera-format/camera-format.hpp"

namespace {
constexpr double FRAME_RATE_EPSILON = 0.01;

QString pixelFormatName(QVideoFrameFormat::PixelFormat format) {
  return QVideoFrameFormat::pixelFormatToString(format);
}

QCameraFormat exactFrameRateFormat(const QCameraFormat &format, float frameRate) {
  const auto *source = QCameraFormatPrivate::handle(format);
  auto exact = std::make_unique<QCameraFormatPrivate>();
  exact->pixelFormat = source->pixelFormat;
  exact->resolution = source->resolution;
  exact->minFrameRate = frameRate;
  exact->maxFrameRate = frameRate;
  exact->colorRange = source->colorRange;
  exact->colorSpace = source->colorSpace;
  return exact.release()->create();
}

QCameraDevice withAdditionalFormat(const QCameraDevice &device, const QCameraFormat &format) {
  const auto *source = QCameraDevicePrivate::handle(device);
  auto extended = std::make_unique<QCameraDevicePrivate>();
  extended->id = source->id;
  extended->description = source->description;
  extended->isDefault = source->isDefault;
  extended->position = source->position;
  extended->orientation = source->orientation;
  extended->photoResolutions = source->photoResolutions;
  extended->videoFormats = source->videoFormats;
  extended->videoFormats.emplaceBack(format);
  return extended.release()->create();
}
} // namespace

QString describeCameraFormat(const QCameraFormat &format) {
  return QStringLiteral("%1x%2, %3-%4 FPS, %5")
      .arg(format.resolution().width())
      .arg(format.resolution().height())
      .arg(format.minFrameRate(), 0, 'f', 2)
      .arg(format.maxFrameRate(), 0, 'f', 2)
      .arg(pixelFormatName(format.pixelFormat()));
}

QString describeHostCameraFormat(const HostCameraFormat &format) {
  return QStringLiteral("%1x%2, %3 FPS, %4")
      .arg(format.resolution.width())
      .arg(format.resolution.height())
      .arg(format.frameRate ? QString::number(*format.frameRate, 'f', 2) : QStringLiteral("unknown"))
      .arg(format.pixelFormat ? pixelFormatName(*format.pixelFormat) : QStringLiteral("unknown"));
}

QString describeVideoFrameFormat(const QVideoFrame &frame) {
  const auto &format = frame.surfaceFormat();
  return QStringLiteral("%1x%2, %3")
      .arg(format.frameSize().width())
      .arg(format.frameSize().height())
      .arg(pixelFormatName(format.pixelFormat()));
}

std::optional<CameraFormatSelection> selectHostCameraFormat(const QCameraDevice &device,
                                                            const HostCameraFormat &hostFormat) {
  if (!hostFormat.resolution.isValid() || !hostFormat.pixelFormat) return std::nullopt;

  std::optional<QCameraFormat> selected;
  double selectedScore = std::numeric_limits<double>::max();
  for (const auto &format : device.videoFormats()) {
    if (format.resolution() != hostFormat.resolution || format.pixelFormat() != *hostFormat.pixelFormat)
      continue;

    double score = 0;
    if (hostFormat.frameRate) {
      if (*hostFormat.frameRate + FRAME_RATE_EPSILON < format.minFrameRate() ||
          *hostFormat.frameRate - FRAME_RATE_EPSILON > format.maxFrameRate()) {
        continue;
      }
      score = std::abs(format.maxFrameRate() - *hostFormat.frameRate);
    }

    if (!selected || score < selectedScore) {
      selected = format;
      selectedScore = score;
    }
  }

  if (!selected) return std::nullopt;
  if (!hostFormat.frameRate || selected->maxFrameRate() - selected->minFrameRate() <= FRAME_RATE_EPSILON) {
    return CameraFormatSelection{device, *selected, false};
  }

  const auto exact = exactFrameRateFormat(*selected, static_cast<float>(*hostFormat.frameRate));
  return CameraFormatSelection{withAdditionalFormat(device, exact), exact, true};
}
