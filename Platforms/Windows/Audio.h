#pragma once
#include "Platform.h"
#include "Spatial.h"
#include <atomic>
#include <xaudio2.h>

namespace roundpc {

// XAudio owns only the device queue. The game's camera, cues and procedural
// mixer live on the simulation thread, including while the device reconnects.
class Audio final : private IXAudio2EngineCallback {
    static constexpr int frames = 480;
    static constexpr int blocks = 8;
    std::array<std::array<int16_t, frames*2>, blocks> samples{};
    Score score;
    SystemLibrary audioRuntime;
    IXAudio2* engine = nullptr;
    IXAudio2MasteringVoice* master = nullptr;
    IXAudio2SourceVoice* source = nullptr;
    std::atomic<bool> deviceLost{false};
    bool registered = false;
    bool paused = false;
    int next = 0;
    ULONGLONG retryAt = 0;
    float skipped = 0;

    void STDMETHODCALLTYPE OnProcessingPassStart() override {}
    void STDMETHODCALLTYPE OnProcessingPassEnd() override {}
    void STDMETHODCALLTYPE OnCriticalError(HRESULT) override { deviceLost.store(true); }
    bool connect();
    void disconnect();
public:
    ~Audio() { disconnect(); }
    void pause(bool enabled);
    void update(const Game& game, float dt);
};

} // namespace roundpc
