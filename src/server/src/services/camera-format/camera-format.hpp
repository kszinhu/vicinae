#pragma once

#include <QCameraDevice>
#include <QCameraFormat>
#include <QSize>
#include <QString>
#include <QVideoFrameFormat>

#include <optional>

class QVideoFrame;

struct HostCameraFormat {
  QSize resolution;
  std::optional<double> frameRate;
  std::optional<QVideoFrameFormat::PixelFormat> pixelFormat;
};

struct CameraFormatSelection {
  QCameraDevice device;
  QCameraFormat format;
  bool extendsDeviceFormats = false;
};

std::optional<HostCameraFormat> queryHostCameraFormat(const QCameraDevice &device);
std::optional<CameraFormatSelection> selectHostCameraFormat(const QCameraDevice &device,
                                                            const HostCameraFormat &hostFormat);
QString describeCameraFormat(const QCameraFormat &format);
QString describeHostCameraFormat(const HostCameraFormat &format);
QString describeVideoFrameFormat(const QVideoFrame &frame);
