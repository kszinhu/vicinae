#include <mfapi.h>
#include <mfidl.h>
#include <wrl/client.h>

#include "services/camera-format/camera-format.hpp"
#include "utils/scoped-com.hpp"

using Microsoft::WRL::ComPtr;

namespace {

class ScopedMediaFoundation {
public:
  ScopedMediaFoundation() : m_result(MFStartup(MF_VERSION, MFSTARTUP_LITE)) {}
  ~ScopedMediaFoundation() {
    if (SUCCEEDED(m_result)) MFShutdown();
  }

  ScopedMediaFoundation(const ScopedMediaFoundation &) = delete;
  ScopedMediaFoundation &operator=(const ScopedMediaFoundation &) = delete;

  [[nodiscard]] bool isInitialized() const { return SUCCEEDED(m_result); }

private:
  HRESULT m_result;
};

std::optional<QVideoFrameFormat::PixelFormat> pixelFormatFromSubtype(const GUID &subtype) {
  if (subtype == MFVideoFormat_ARGB32) return QVideoFrameFormat::Format_BGRA8888;
  if (subtype == MFVideoFormat_RGB32) return QVideoFrameFormat::Format_BGRX8888;
  if (subtype == MFVideoFormat_AYUV) return QVideoFrameFormat::Format_AYUV;
  if (subtype == MFVideoFormat_I420) return QVideoFrameFormat::Format_YUV420P;
  if (subtype == MFVideoFormat_UYVY) return QVideoFrameFormat::Format_UYVY;
  if (subtype == MFVideoFormat_YV12) return QVideoFrameFormat::Format_YV12;
  if (subtype == MFVideoFormat_NV12) return QVideoFrameFormat::Format_NV12;
  if (subtype == MFVideoFormat_YUY2) return QVideoFrameFormat::Format_YUYV;
  if (subtype == MFVideoFormat_P010) return QVideoFrameFormat::Format_P010;
  if (subtype == MFVideoFormat_P016) return QVideoFrameFormat::Format_P016;
  if (subtype == MFVideoFormat_L8) return QVideoFrameFormat::Format_Y8;
  if (subtype == MFVideoFormat_L16) return QVideoFrameFormat::Format_Y16;
  if (subtype == MFVideoFormat_MJPG) return QVideoFrameFormat::Format_Jpeg;
  return std::nullopt;
}

std::optional<HostCameraFormat> hostFormatFromMediaType(IMFMediaType *mediaType) {
  UINT32 width = 0;
  UINT32 height = 0;
  if (FAILED(MFGetAttributeSize(mediaType, MF_MT_FRAME_SIZE, &width, &height))) return std::nullopt;

  HostCameraFormat format{
      .resolution = QSize(static_cast<int>(width), static_cast<int>(height)),
  };

  UINT32 numerator = 0;
  UINT32 denominator = 0;
  if (SUCCEEDED(MFGetAttributeRatio(mediaType, MF_MT_FRAME_RATE, &numerator, &denominator)) &&
      denominator != 0) {
    format.frameRate = static_cast<double>(numerator) / static_cast<double>(denominator);
  }

  GUID subtype = GUID_NULL;
  if (SUCCEEDED(mediaType->GetGUID(MF_MT_SUBTYPE, &subtype))) {
    format.pixelFormat = pixelFormatFromSubtype(subtype);
  }

  return format;
}

std::optional<HostCameraFormat> queryVideoStreamFormat(IMFMediaSource *source) {
  ComPtr<IMFPresentationDescriptor> presentation;
  if (FAILED(source->CreatePresentationDescriptor(&presentation))) return std::nullopt;

  DWORD streamCount = 0;
  if (FAILED(presentation->GetStreamDescriptorCount(&streamCount))) return std::nullopt;

  for (DWORD index = 0; index < streamCount; ++index) {
    BOOL selected = FALSE;
    ComPtr<IMFStreamDescriptor> stream;
    if (FAILED(presentation->GetStreamDescriptorByIndex(index, &selected, &stream))) continue;

    ComPtr<IMFMediaTypeHandler> handler;
    if (FAILED(stream->GetMediaTypeHandler(&handler))) continue;

    GUID majorType = GUID_NULL;
    if (FAILED(handler->GetMajorType(&majorType)) || majorType != MFMediaType_Video) continue;

    ComPtr<IMFMediaType> mediaType;
    if (FAILED(handler->GetCurrentMediaType(&mediaType))) return std::nullopt;
    return hostFormatFromMediaType(mediaType.Get());
  }

  return std::nullopt;
}

} // namespace

std::optional<HostCameraFormat> queryHostCameraFormat(const QCameraDevice &device) {
  if (device.isNull() || device.id().isEmpty()) return std::nullopt;

  ScopedCom com(COINIT_MULTITHREADED);
  ScopedMediaFoundation mediaFoundation;
  if (!mediaFoundation.isInitialized()) return std::nullopt;

  ComPtr<IMFAttributes> attributes;
  if (FAILED(MFCreateAttributes(&attributes, 2))) return std::nullopt;
  if (FAILED(attributes->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,
                                 MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID))) {
    return std::nullopt;
  }

  const QString symbolicLink = QString::fromUtf8(device.id());
  if (FAILED(attributes->SetString(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK,
                                   reinterpret_cast<LPCWSTR>(symbolicLink.utf16())))) {
    return std::nullopt;
  }

  ComPtr<IMFMediaSource> source;
  if (FAILED(MFCreateDeviceSource(attributes.Get(), &source))) return std::nullopt;

  const auto format = queryVideoStreamFormat(source.Get());
  source->Shutdown();
  return format;
}
