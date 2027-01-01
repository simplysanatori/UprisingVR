// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <chrono>
#include <mutex>
#include <set>
#include "uprising_vr/display/values.h"
#include "uprising_vr/display/webcam.h"
#include "uprising_vr/display/webcam_list.h"

namespace UprisingVr::Display {

static std::vector<WebcamAt> Look();

const std::vector<std::string>& Webcams() {
    using Clock = std::chrono::steady_clock;
    static std::mutex mutex;
    static std::set<std::vector<std::string>> all; // a set's stay where they are
    static const std::vector<std::string>* now = nullptr;
    static Clock::time_point looked;
    const std::lock_guard lock{mutex};
    if (!now || Clock::now() - looked > std::chrono::seconds(1)) {
        std::vector<std::string> names;
        for (const WebcamAt& webcam : Look()) {
            names.push_back(webcam.name);
        }
        now = &*all.insert(std::move(names)).first;
        looked = Clock::now();
    }
    return *now;
}

} // namespace UprisingVr::Display

#ifdef __linux__

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <QImage>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include "citra_qt/camera/qt_camera_base.h"
#include "common/logging/log.h"
#include "common/thread.h"
#include "core/frontend/camera/factory.h"
#include "frame_xr/frame_xr.h"

namespace UprisingVr::Display {

namespace {

constexpr u32 kWidth = 640, kHeight = 480; // the console's own largest
constexpr int kDevices = 64;               // /dev/video0 to 63
constexpr int kWaitMs = 100;               // how soon the thread sees that it has to end
constexpr int kQuietMs = 3000;             // no picture for so long: it's no use
constexpr int kAgainMs = 2000;             // then it's looked for again
/// The formats that can be read here, the best first.
constexpr std::array<u32, 2> kFormats{V4L2_PIX_FMT_YUYV, V4L2_PIX_FMT_MJPEG};

std::atomic<bool> g_picked_anew{false}; ///< another webcam: the stream goes over to it

int Control(int fd, unsigned long what, void* with) {
    int r;
    do {
        r = ioctl(fd, what, with);
    } while (r < 0 && errno == EINTR);
    return r;
}

/// Two pixels to four bytes, BT.601 in the usual video range.
QImage FromYuyv(const u8* data, std::size_t size, u32 width, u32 height, u32 stride) {
    if (stride < width * 2 || size < static_cast<std::size_t>(stride) * height) {
        return {};
    }
    QImage image(static_cast<int>(width), static_cast<int>(height), QImage::Format_RGB32);
    const auto byte = [](int v) { return std::clamp((v + 128) >> 8, 0, 255); };
    for (u32 y = 0; y < height; ++y) {
        const u8* in = data + static_cast<std::size_t>(stride) * y;
        auto* out = reinterpret_cast<QRgb*>(image.scanLine(static_cast<int>(y)));
        for (u32 x = 0; x + 1 < width; x += 2, in += 4, out += 2) {
            const int u = in[1] - 128, v = in[3] - 128;
            for (int i = 0; i < 2; ++i) {
                const int c = 298 * (in[i * 2] - 16);
                out[i] = qRgb(byte(c + 409 * v), byte(c - 100 * u - 208 * v), byte(c + 516 * u));
            }
        }
    }
    return image;
}

/// The device, open and with its pictures coming, on a thread of its own: a webcam takes a second
/// to start. One for all three of the console's cameras, a webcam can only be opened once.
class Stream {
public:
    static std::shared_ptr<Stream> Get() {
        static std::mutex mutex;
        static std::weak_ptr<Stream> now;
        const std::lock_guard lock{mutex};
        auto stream = now.lock();
        if (!stream) {
            now = stream = std::make_shared<Stream>();
        }
        return stream;
    }

    Stream() : thread{[this] { Run(); }} {}
    ~Stream() {
        stop = true;
        thread.join();
    }

    QImage Newest() {
        const std::lock_guard lock{mutex};
        return newest;
    }

private:
    struct Buffer {
        void* data = MAP_FAILED;
        std::size_t size = 0;
    };

    bool SetFormat() {
        for (const u32 wanted : kFormats) {
            format = {};
            format.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            format.fmt.pix.width = kWidth;
            format.fmt.pix.height = kHeight;
            format.fmt.pix.pixelformat = wanted;
            format.fmt.pix.field = V4L2_FIELD_ANY;
            if (Control(fd, VIDIOC_S_FMT, &format) == 0 && format.fmt.pix.pixelformat == wanted &&
                format.fmt.pix.width != 0) {
                return true;
            }
        }
        return false;
    }

    bool Start() {
        v4l2_requestbuffers ask{};
        ask.count = 3;
        ask.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        ask.memory = V4L2_MEMORY_MMAP;
        if (Control(fd, VIDIOC_REQBUFS, &ask) != 0 || ask.count == 0) {
            return false;
        }
        for (u32 i = 0; i < ask.count; ++i) {
            v4l2_buffer b{};
            b.type = ask.type;
            b.memory = ask.memory;
            b.index = i;
            if (Control(fd, VIDIOC_QUERYBUF, &b) != 0) {
                return false;
            }
            Buffer& buffer = buffers.emplace_back();
            buffer.size = b.length;
            buffer.data =
                mmap(nullptr, b.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, b.m.offset);
            if (buffer.data == MAP_FAILED || Control(fd, VIDIOC_QBUF, &b) != 0) {
                return false;
            }
        }
        int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        return Control(fd, VIDIOC_STREAMON, &type) == 0;
    }

    void Close() {
        for (const Buffer& buffer : buffers) {
            if (buffer.data != MAP_FAILED) {
                munmap(buffer.data, buffer.size);
            }
        }
        buffers.clear();
        if (fd >= 0) {
            close(fd); // stops it too
            fd = -1;
        }
    }

    /// The first device from `first` on that takes pictures in a format that can be read here; or
    /// the picked one if it's there, and then no other.
    bool Open(int first) {
        const std::string name = Webcam();
        int only = -1;
        for (const WebcamAt& webcam : Look()) {
            if (webcam.name == name) {
                only = webcam.device;
            }
        }
        for (int i = first; i < kDevices && !stop; ++i) {
            if (only >= 0 && i != only) {
                continue;
            }
            fd = open(("/dev/video" + std::to_string(i)).c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
            if (fd < 0) {
                busy |= errno == EBUSY;
                continue;
            }
            v4l2_capability can{};
            const bool camera =
                Control(fd, VIDIOC_QUERYCAP, &can) == 0 &&
                ((can.capabilities & V4L2_CAP_DEVICE_CAPS) ? can.device_caps : can.capabilities) &
                    V4L2_CAP_VIDEO_CAPTURE;
            if (camera) {
                errno = 0;
                if (SetFormat() && Start()) {
                    LOG_INFO(Service_CAM, "webcam: /dev/video{}, {}x{}, {}", i,
                             format.fmt.pix.width, format.fmt.pix.height,
                             format.fmt.pix.pixelformat == V4L2_PIX_FMT_YUYV ? "YUYV" : "MJPEG");
                    device = i;
                    return true;
                }
                busy |= errno == EBUSY;
            }
            Close();
        }
        return false;
    }

    void Take(const v4l2_buffer& b) {
        if (b.index >= buffers.size() || (b.flags & V4L2_BUF_FLAG_ERROR)) {
            return;
        }
        const auto* data = static_cast<const u8*>(buffers[b.index].data);
        const std::size_t size = std::min<std::size_t>(b.bytesused, buffers[b.index].size);
        const auto& pix = format.fmt.pix;
        QImage image = pix.pixelformat == V4L2_PIX_FMT_YUYV
                           ? FromYuyv(data, size, pix.width, pix.height,
                                      std::max(pix.bytesperline, pix.width * 2))
                           : QImage::fromData(data, static_cast<int>(size), "JPG");
        if (!image.isNull()) { // the start's first ones can be cut short
            const std::lock_guard lock{mutex};
            newest = std::move(image);
        }
    }

    /// Pictures until it ends, is gone, or gives none for so long that it's no use. True: it gave
    /// some.
    bool Read() {
        bool any = false;
        for (int quiet = 0; !stop && !g_picked_anew && quiet < kQuietMs;) {
            pollfd ready{fd, POLLIN, 0};
            const int found = poll(&ready, 1, kWaitMs);
            if (found <= 0) {
                quiet += kWaitMs;
                continue;
            }
            v4l2_buffer b{};
            b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            b.memory = V4L2_MEMORY_MMAP;
            if (Control(fd, VIDIOC_DQBUF, &b) != 0) {
                if (errno == EAGAIN && (ready.revents & (POLLERR | POLLHUP)) == 0) {
                    continue;
                }
                break; // unplugged
            }
            quiet = 0;
            any = true;
            Take(b);
            if (Control(fd, VIDIOC_QBUF, &b) != 0) {
                break;
            }
        }
        return any;
    }

    /// Once for each state, for the player.
    void Say(const char* text) {
        if (said != text) {
            said = text;
            LOG_WARNING(Service_CAM, "webcam: {}", text);
            FrameXr::ShowToastText(text, FrameXr::ToastTime::Long);
        }
    }

    void Run() {
        Common::SetCurrentThreadName("Webcam");
        int first = 0;
        while (!stop) {
            if (g_picked_anew.exchange(false)) {
                first = 0;
                said = nullptr;
            }
            if (Open(first)) {
                const bool any = Read();
                Close();
                {
                    const std::lock_guard lock{mutex};
                    newest = {}; // not its last picture for good
                }
                if (stop) {
                    return;
                }
                if (g_picked_anew) {
                    continue;
                }
                if (any) {
                    said = nullptr;
                    Say("Webcam Disconnected");
                    first = 0;
                } else {
                    first = device + 1; // a device that never gives one: the next
                    continue;
                }
            } else {
                if (said == nullptr || busy) {
                    Say(busy ? "Webcam in Use by Another App" : "No Webcam Found");
                }
                busy = false;
                first = 0;
            }
            for (int waited = 0; waited < kAgainMs && !stop && !g_picked_anew; waited += kWaitMs) {
                std::this_thread::sleep_for(std::chrono::milliseconds(kWaitMs));
            }
        }
    }

    const char* said = nullptr; ///< of these texts, so the pointer tells
    bool busy = false;
    int device = 0;
    int fd = -1;
    v4l2_format format{};
    std::vector<Buffer> buffers;
    std::mutex mutex;
    QImage newest;
    std::atomic<bool> stop{false};
    std::thread thread; // last: it uses the rest
};

class Webcam final : public Camera::QtCameraInterface {
public:
    using QtCameraInterface::QtCameraInterface;

    void StartCapture() override {
        stream = Stream::Get();
    }
    void StopCapture() override {
        stream.reset();
    }
    void SetFrameRate(Service::CAM::FrameRate) override {} // the webcam's own
    QImage QtReceiveFrame() override {
        QImage image = stream ? stream->Newest() : QImage{};
        if (image.isNull()) { // black: nothing at all is green in the console's colours
            image = QImage(1, 1, QImage::Format_RGB32);
            image.fill(Qt::black);
        }
        return image;
    }
    bool IsPreviewAvailable() override {
        return true;
    }

private:
    std::shared_ptr<Stream> stream;
};

class Factory final : public Camera::QtCameraFactory {
    std::unique_ptr<Camera::CameraInterface> Create(const std::string&,
                                                    const Service::CAM::Flip& flip) override {
        return std::make_unique<Webcam>(flip);
    }
};

} // namespace

void RegisterWebcam() {
    Camera::RegisterFactory(kWebcam, std::make_unique<Factory>());
}

void WebcamChosen() {} // it's opened, and said, only when the game asks for a picture

static std::vector<WebcamAt> Look() {
    return WebcamsIn("/sys/class/video4linux", "/run/udev/data");
}

void WebcamPicked(void (*)()) {
    g_picked_anew = true; // the open one goes over to it, the game has nothing to do
}

} // namespace UprisingVr::Display

#else

#include <QCameraDevice>
#include <QMediaDevices>
#include "common/settings.h"
#include "frame_xr/frame_xr.h"

namespace UprisingVr::Display {

void RegisterWebcam() {} // citra_qt.cpp has

static std::vector<WebcamAt> Look() {
    std::vector<WebcamAt> out;
    for (const QCameraDevice& device : QMediaDevices::videoInputs()) {
        out.push_back({device.description().toStdString(), static_cast<int>(out.size())});
    }
    return out;
}

/// Azahar's finds it by the name in the camera's setting, which else has the picture's file.
static void Name() {
    const std::string name = Webcam();
    if (!name.empty()) {
        Settings::values.camera_config.fill(name);
    }
}

void WebcamChosen() {
    Name();
    if (QMediaDevices::videoInputs().isEmpty()) {
        FrameXr::ShowToastText("No Webcam Found", FrameXr::ToastTime::Long);
    }
}

void WebcamPicked(void (*reopen)()) {
    Name();
    reopen();
}

} // namespace UprisingVr::Display

#endif
