#include <QByteArrayView>

#include <cerrno>
#include <cstdint>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <optional>
#include <sys/ioctl.h>
#include <unistd.h>

#include "services/camera-format/camera-format.hpp"

namespace {
class FileDescriptor {
public:
  explicit FileDescriptor(int descriptor) : m_descriptor(descriptor) {}
  ~FileDescriptor() {
    if (m_descriptor >= 0) ::close(m_descriptor);
  }

  FileDescriptor(const FileDescriptor &) = delete;
  FileDescriptor &operator=(const FileDescriptor &) = delete;
  FileDescriptor(FileDescriptor &&) = delete;
  FileDescriptor &operator=(FileDescriptor &&) = delete;

  int get() const { return m_descriptor; }

private:
  int m_descriptor;
};

template <typename T> int ioctlRetry(int descriptor, unsigned long request, T *argument) {
  int result;
  do {
    result = ::ioctl(descriptor, request, argument);
  } while (result == -1 && errno == EINTR);
  return result;
}

bool isVideoDevicePath(const QByteArray &deviceId) {
  constexpr QByteArrayView PREFIX{"/dev/video"};
  const QByteArrayView id{deviceId};
  if (!id.startsWith(PREFIX) || id.size() == PREFIX.size()) return false;

  const auto suffix = id.sliced(PREFIX.size());
  for (const char character : suffix) {
    if (character < '0' || character > '9') return false;
  }
  return true;
}

std::optional<QVideoFrameFormat::PixelFormat> pixelFormat(std::uint32_t format) {
  switch (format) {
  case V4L2_PIX_FMT_YUV420:
    return QVideoFrameFormat::Format_YUV420P;
  case V4L2_PIX_FMT_YUV422P:
    return QVideoFrameFormat::Format_YUV422P;
  case V4L2_PIX_FMT_YUYV:
    return QVideoFrameFormat::Format_YUYV;
  case V4L2_PIX_FMT_UYVY:
    return QVideoFrameFormat::Format_UYVY;
  case V4L2_PIX_FMT_XBGR32:
    return QVideoFrameFormat::Format_XBGR8888;
  case V4L2_PIX_FMT_XRGB32:
    return QVideoFrameFormat::Format_XRGB8888;
  case V4L2_PIX_FMT_ABGR32:
    return QVideoFrameFormat::Format_ABGR8888;
  case V4L2_PIX_FMT_ARGB32:
    return QVideoFrameFormat::Format_ARGB8888;
  case V4L2_PIX_FMT_BGR32:
    return QVideoFrameFormat::Format_BGRX8888;
  case V4L2_PIX_FMT_RGB32:
    return QVideoFrameFormat::Format_RGBX8888;
  case V4L2_PIX_FMT_BGRA32:
    return QVideoFrameFormat::Format_BGRA8888;
  case V4L2_PIX_FMT_RGBA32:
    return QVideoFrameFormat::Format_RGBA8888;
  case V4L2_PIX_FMT_GREY:
    return QVideoFrameFormat::Format_Y8;
  case V4L2_PIX_FMT_Y16:
    return QVideoFrameFormat::Format_Y16;
  case V4L2_PIX_FMT_NV12:
    return QVideoFrameFormat::Format_NV12;
  case V4L2_PIX_FMT_NV21:
    return QVideoFrameFormat::Format_NV21;
  case V4L2_PIX_FMT_MJPEG:
  case V4L2_PIX_FMT_JPEG:
    return QVideoFrameFormat::Format_Jpeg;
  default:
    return std::nullopt;
  }
}
} // namespace

std::optional<HostCameraFormat> queryHostCameraFormat(const QCameraDevice &device) {
  const QByteArray deviceId = device.id();
  if (!isVideoDevicePath(deviceId)) return std::nullopt;

  const FileDescriptor descriptor{
      ::open(deviceId.constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC),
  };
  if (descriptor.get() < 0) return std::nullopt;

  v4l2_capability capability{};
  if (ioctlRetry(descriptor.get(), VIDIOC_QUERYCAP, &capability) < 0) return std::nullopt;

  const std::uint32_t capabilities =
      capability.capabilities & V4L2_CAP_DEVICE_CAPS ? capability.device_caps : capability.capabilities;
  if (!(capabilities & V4L2_CAP_VIDEO_CAPTURE)) return std::nullopt;

  v4l2_format format{};
  format.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  if (ioctlRetry(descriptor.get(), VIDIOC_G_FMT, &format) < 0) return std::nullopt;

  HostCameraFormat hostFormat{
      .resolution = QSize{static_cast<int>(format.fmt.pix.width), static_cast<int>(format.fmt.pix.height)},
      .pixelFormat = pixelFormat(format.fmt.pix.pixelformat),
  };

  v4l2_streamparm parameters{};
  parameters.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  if (ioctlRetry(descriptor.get(), VIDIOC_G_PARM, &parameters) == 0) {
    const auto interval = parameters.parm.capture.timeperframe;
    if (interval.numerator != 0 && interval.denominator != 0) {
      hostFormat.frameRate =
          static_cast<double>(interval.denominator) / static_cast<double>(interval.numerator);
    }
  }

  return hostFormat;
}
