// Low-latency Android AAudio output (API 29+) pulling 6-channel audio::Mix() and folding to stereo/mono.
#include "audio/audio.h"

#include <aaudio/AAudio.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>

#include "core/log.h"

namespace audio {

namespace {

constexpr float kCentreFold = 0.707f;
constexpr float kBackFold = 0.707f;

std::atomic<uint32_t> g_mode{kOutputAuto};
std::atomic<bool> g_mono{false};
std::function<void(float* out, uint32_t frames)> g_render;
AAudioStream* g_stream = nullptr;
std::vector<float> g_mix_buf;

aaudio_data_callback_result_t DataCallback(AAudioStream*, void*, void* audio_data, int32_t num_frames) {
    if (num_frames <= 0 || !g_render) return AAUDIO_CALLBACK_RESULT_CONTINUE;
    const size_t needed = size_t(num_frames) * kChannels;
    if (g_mix_buf.size() < needed) g_mix_buf.resize(needed);
    g_render(g_mix_buf.data(), uint32_t(num_frames));

    float* out = static_cast<float*>(audio_data);
    const bool mono = (g_mode.load(std::memory_order_relaxed) == kOutputMono);
    g_mono.store(mono, std::memory_order_relaxed);

    for (int32_t i = 0; i < num_frames; i++) {
        const float* s = &g_mix_buf[size_t(i) * kChannels];
        float l = s[0] + kCentreFold * s[2] + kBackFold * s[4];
        float r = s[1] + kCentreFold * s[2] + kBackFold * s[5];
        if (mono) {
            float m = 0.5f * (l + r);
            l = r = m;
        }
        out[i * 2 + 0] = std::clamp(l, -1.0f, 1.0f);
        out[i * 2 + 1] = std::clamp(r, -1.0f, 1.0f);
    }
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

}  // namespace

void StartOutput(std::function<void(float* out, uint32_t frames)> render) {
    g_render = std::move(render);
    AAudioStreamBuilder* builder = nullptr;
    if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK || !builder) {
        LOGE("aaudio: failed to create stream builder");
        return;
    }
    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
    AAudioStreamBuilder_setSampleRate(builder, int32_t(kRate));
    AAudioStreamBuilder_setChannelCount(builder, 2);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setDataCallback(builder, DataCallback, nullptr);

    aaudio_result_t r = AAudioStreamBuilder_openStream(builder, &g_stream);
    AAudioStreamBuilder_delete(builder);
    if (r != AAUDIO_OK || !g_stream) {
        LOGE("aaudio: openStream failed (%d)", int(r));
        g_stream = nullptr;
        return;
    }
    g_mix_buf.resize(4096 * kChannels);
    r = AAudioStream_requestStart(g_stream);
    if (r != AAUDIO_OK) {
        LOGE("aaudio: requestStart failed (%d)", int(r));
        AAudioStream_close(g_stream);
        g_stream = nullptr;
        return;
    }
    LOGR("audio: AAudio stereo 48kHz low-latency started (burst %d frames)",
         AAudioStream_getFramesPerBurst(g_stream));
}

bool IsSurround() { return false; }
bool IsMono() { return g_mono.load(std::memory_order_relaxed); }
void SetOutputMode(uint32_t mode) {
    g_mode.store(mode, std::memory_order_relaxed);
    g_mono.store(mode == kOutputMono, std::memory_order_relaxed);
}

}  // namespace audio
