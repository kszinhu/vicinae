#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>

#include <QVideoFrameFormat>

#include <cmath>
#include <optional>

#include "services/camera-format/camera-format.hpp"

namespace {

std::optional<double> frameRateFromDuration(CMTime duration) {
  if (!CMTIME_IS_VALID(duration) || CMTIME_IS_INDEFINITE(duration)) return std::nullopt;

  const double seconds = CMTimeGetSeconds(duration);
  if (!std::isfinite(seconds) || seconds <= 0) return std::nullopt;

  return 1.0 / seconds;
}

std::optional<QVideoFrameFormat::PixelFormat> qtPixelFormat(OSType subtype) {
  switch (subtype) {
  case kCVPixelFormatType_32ARGB:
    return QVideoFrameFormat::Format_ARGB8888;
  case kCVPixelFormatType_32BGRA:
    return QVideoFrameFormat::Format_BGRA8888;
  case kCVPixelFormatType_420YpCbCr8Planar:
  case kCVPixelFormatType_420YpCbCr8PlanarFullRange:
    return QVideoFrameFormat::Format_YUV420P;
  case kCVPixelFormatType_422YpCbCr8:
    return QVideoFrameFormat::Format_UYVY;
  case kCVPixelFormatType_422YpCbCr8_yuvs:
    return QVideoFrameFormat::Format_YUYV;
  case kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange:
  case kCVPixelFormatType_420YpCbCr8BiPlanarFullRange:
    return QVideoFrameFormat::Format_NV12;
  case kCVPixelFormatType_OneComponent8:
    return QVideoFrameFormat::Format_Y8;
  case kCVPixelFormatType_OneComponent16:
    return QVideoFrameFormat::Format_Y16;
  case kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange:
  case kCVPixelFormatType_420YpCbCr10BiPlanarFullRange:
    return QVideoFrameFormat::Format_P010;
  default:
    return std::nullopt;
  }
}

} // namespace

std::optional<HostCameraFormat> queryHostCameraFormat(const QCameraDevice &device) {
  @autoreleasepool {
    const QByteArray deviceId = device.id();
    if (deviceId.isEmpty()) return std::nullopt;

    NSString *uniqueId = [[NSString alloc] initWithBytes:deviceId.constData()
                                                  length:static_cast<NSUInteger>(deviceId.size())
                                                encoding:NSUTF8StringEncoding];
    if (!uniqueId) return std::nullopt;

    AVCaptureDevice *captureDevice = [AVCaptureDevice deviceWithUniqueID:uniqueId];
    if (!captureDevice) return std::nullopt;

    AVCaptureDeviceFormat *activeFormat = captureDevice.activeFormat;
    CMFormatDescriptionRef description = activeFormat.formatDescription;
    if (!activeFormat || !description) return std::nullopt;

    const CMVideoDimensions dimensions = CMVideoFormatDescriptionGetDimensions(description);
    const QSize resolution{dimensions.width, dimensions.height};
    if (!resolution.isValid()) return std::nullopt;

    const auto maximumFrameRate = frameRateFromDuration(captureDevice.activeVideoMinFrameDuration);
    const auto minimumFrameRate = frameRateFromDuration(captureDevice.activeVideoMaxFrameDuration);

    return HostCameraFormat{
        .resolution = resolution,
        .frameRate = maximumFrameRate.or_else([&minimumFrameRate] { return minimumFrameRate; }),
        .pixelFormat = qtPixelFormat(CMFormatDescriptionGetMediaSubType(description)),
    };
  }
}
