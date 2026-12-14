#include "hcnet_thermal.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <new>
#include <thread>
#include <vector>

#include "mock_samples.hpp"

struct hcnet_thermal_handle {
    std::mutex mutex;
};

struct hcnet_thermal_uvc_handle {
    std::mutex mutex;
};

namespace {

using ImageSet = std::vector<std::vector<uint8_t>>;

int base64_value(char value) {
    if (value >= 'A' && value <= 'Z') return value - 'A';
    if (value >= 'a' && value <= 'z') return value - 'a' + 26;
    if (value >= '0' && value <= '9') return value - '0' + 52;
    if (value == '+') return 62;
    if (value == '/') return 63;
    return -1;
}

std::vector<uint8_t> decode_base64(const char *encoded) {
    std::vector<uint8_t> output;
    uint32_t buffer = 0;
    int bits = 0;
    for (const char *cursor = encoded; *cursor; ++cursor) {
        if (*cursor == '=') break;
        const int value = base64_value(*cursor);
        if (value < 0) continue;
        buffer = (buffer << 6) | static_cast<uint32_t>(value);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            output.push_back(static_cast<uint8_t>((buffer >> bits) & 0xff));
            buffer &= bits == 0 ? 0u : (1u << bits) - 1u;
        }
    }
    return output;
}

template <size_t Count>
ImageSet decode_samples(const char *const (&encoded)[Count]) {
    ImageSet samples;
    samples.reserve(Count);
    for (size_t index = 0; index < Count; ++index) {
        samples.push_back(decode_base64(encoded[index]));
    }
    return samples;
}

const ImageSet &thermal_samples() {
    static const ImageSet samples =
        decode_samples(hcnet_thermal_mock_samples::thermal_base64);
    return samples;
}

const ImageSet &surface_samples() {
    static const ImageSet samples =
        decode_samples(hcnet_thermal_mock_samples::surface_base64);
    return samples;
}

uint64_t next_random() {
    static std::atomic<uint64_t> state(
        static_cast<uint64_t>(
            std::chrono::high_resolution_clock::now().time_since_epoch().count()));
    uint64_t value = state.fetch_add(0x9e3779b97f4a7c15ULL);
    value ^= value >> 12;
    value ^= value << 25;
    value ^= value >> 27;
    return value;
}

size_t random_sample_index(size_t count) {
    return static_cast<size_t>(next_random() % count);
}

// 模拟真实相机抓图耗时：0.2~0.4 秒随机，中心约 0.3 秒。
void simulate_capture_delay() {
    std::this_thread::sleep_for(
        std::chrono::milliseconds(200 + next_random() % 201));
}

// 模拟 UVC 打开设备时的预热耗时：每帧约 0.6~1.2 秒随机，3 帧约 2~4 秒。
void simulate_uvc_warmup(int warmup_frames) {
    uint64_t total_ms = 0;
    for (int frame = 0; frame < warmup_frames; ++frame) {
        total_ms += 600 + next_random() % 601;
    }
    if (total_ms > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(total_ms));
    }
}

int copy_sample(
    const ImageSet &samples,
    uint8_t *buffer,
    size_t buffer_size,
    size_t *out_size) {
    if (samples.empty()) return HCNET_THERMAL_ERR_CAPTURE;
    const std::vector<uint8_t> &sample = samples[random_sample_index(samples.size())];
    *out_size = sample.size();
    if (buffer_size < sample.size()) return HCNET_THERMAL_ERR_BUFFER_TOO_SMALL;
    std::memcpy(buffer, sample.data(), sample.size());
    return HCNET_THERMAL_OK;
}

}  // namespace

int hcnet_thermal_login(
    const char *host,
    uint16_t port,
    const char *username,
    const char *password,
    int32_t channel,
    hcnet_thermal_handle **out_handle,
    uint32_t *sdk_error) {
    if (sdk_error) *sdk_error = 0;
    if (out_handle) *out_handle = nullptr;
    if (!host || !username || !password || !out_handle || port == 0 || channel < 0) {
        return HCNET_THERMAL_ERR_INVALID_ARGUMENT;
    }
    try {
        *out_handle = new hcnet_thermal_handle();
        return HCNET_THERMAL_OK;
    } catch (const std::bad_alloc &) {
        return HCNET_THERMAL_ERR_OUT_OF_MEMORY;
    } catch (...) {
        return HCNET_THERMAL_ERR_SDK_INIT;
    }
}

int hcnet_thermal_capture_jpeg(
    hcnet_thermal_handle *handle,
    int quality,
    uint8_t *buffer,
    size_t buffer_size,
    size_t *out_size,
    uint32_t *sdk_error) {
    if (sdk_error) *sdk_error = 0;
    if (out_size) *out_size = 0;
    if (!handle || !buffer || buffer_size == 0 || !out_size) {
        return HCNET_THERMAL_ERR_INVALID_ARGUMENT;
    }
    if (quality < HCNET_THERMAL_QUALITY_BEST ||
        quality > HCNET_THERMAL_QUALITY_NORMAL) {
        return HCNET_THERMAL_ERR_UNSUPPORTED_QUALITY;
    }
    try {
        std::lock_guard<std::mutex> lock(handle->mutex);
        simulate_capture_delay();
        return copy_sample(thermal_samples(), buffer, buffer_size, out_size);
    } catch (const std::bad_alloc &) {
        return HCNET_THERMAL_ERR_OUT_OF_MEMORY;
    } catch (...) {
        return HCNET_THERMAL_ERR_CAPTURE;
    }
}

int hcnet_thermal_logout(hcnet_thermal_handle *handle, uint32_t *sdk_error) {
    if (sdk_error) *sdk_error = 0;
    if (!handle) return HCNET_THERMAL_ERR_INVALID_ARGUMENT;
    delete handle;
    return HCNET_THERMAL_OK;
}

int hcnet_thermal_uvc_available(void) {
    return 1;
}

int hcnet_thermal_uvc_open(
    const char *device,
    int width,
    int height,
    int warmup_frames,
    hcnet_thermal_uvc_handle **out_handle) {
    if (out_handle) *out_handle = nullptr;
    if (!device || !*device || !out_handle || width <= 0 || height <= 0 ||
        warmup_frames < 0) {
        return HCNET_THERMAL_ERR_INVALID_ARGUMENT;
    }
    simulate_uvc_warmup(warmup_frames);
    try {
        *out_handle = new hcnet_thermal_uvc_handle();
        return HCNET_THERMAL_OK;
    } catch (const std::bad_alloc &) {
        return HCNET_THERMAL_ERR_OUT_OF_MEMORY;
    } catch (...) {
        return HCNET_THERMAL_ERR_UVC_OPEN;
    }
}

int hcnet_thermal_uvc_capture_jpeg(
    hcnet_thermal_uvc_handle *handle,
    int jpeg_quality,
    uint8_t *buffer,
    size_t buffer_size,
    size_t *out_size) {
    if (out_size) *out_size = 0;
    if (!handle || !buffer || buffer_size == 0 || !out_size ||
        jpeg_quality < 1 || jpeg_quality > 100) {
        return HCNET_THERMAL_ERR_INVALID_ARGUMENT;
    }
    try {
        std::lock_guard<std::mutex> lock(handle->mutex);
        simulate_capture_delay();
        return copy_sample(surface_samples(), buffer, buffer_size, out_size);
    } catch (const std::bad_alloc &) {
        return HCNET_THERMAL_ERR_OUT_OF_MEMORY;
    } catch (...) {
        return HCNET_THERMAL_ERR_UVC_CAPTURE;
    }
}

int hcnet_thermal_uvc_close(hcnet_thermal_uvc_handle *handle) {
    if (!handle) return HCNET_THERMAL_ERR_INVALID_ARGUMENT;
    delete handle;
    return HCNET_THERMAL_OK;
}

const char *hcnet_thermal_strerror(int status) {
    switch (status) {
        case HCNET_THERMAL_OK: return "ok";
        case HCNET_THERMAL_ERR_INVALID_ARGUMENT: return "invalid argument";
        case HCNET_THERMAL_ERR_SDK_INIT: return "mock camera initialization failed";
        case HCNET_THERMAL_ERR_LOGIN: return "mock camera login failed";
        case HCNET_THERMAL_ERR_CAPTURE: return "mock image capture failed";
        case HCNET_THERMAL_ERR_BUFFER_TOO_SMALL: return "output buffer is too small";
        case HCNET_THERMAL_ERR_UNSUPPORTED_QUALITY: return "unsupported quality";
        case HCNET_THERMAL_ERR_NOT_LOGGED_IN: return "handle is not open";
        case HCNET_THERMAL_ERR_OUT_OF_MEMORY: return "out of memory";
        case HCNET_THERMAL_ERR_LOGOUT: return "mock camera close failed";
        case HCNET_THERMAL_ERR_UVC_UNAVAILABLE: return "mock UVC camera is unavailable";
        case HCNET_THERMAL_ERR_UVC_OPEN: return "mock UVC camera open failed";
        case HCNET_THERMAL_ERR_UVC_CAPTURE: return "mock UVC image capture failed";
        case HCNET_THERMAL_ERR_UVC_ENCODE: return "mock UVC JPEG encoding failed";
        default: return "unknown error";
    }
}
