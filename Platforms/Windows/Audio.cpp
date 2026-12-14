#include "Audio.h"

namespace roundpc {

bool Audio::connect() {
    deviceLost.store(false);
    for (const auto* module : {L"xaudio2_9.dll",L"xaudio2_8.dll"}) {
        if (!audioRuntime.open(module)) continue;
        auto create = audioRuntime.entry<decltype(&XAudio2Create)>("XAudio2Create");
        IXAudio2* candidate = nullptr;
        if (create && SUCCEEDED(create(&candidate,0,XAUDIO2_DEFAULT_PROCESSOR)) && candidate) {
            engine = candidate;
            break;
        }
    }
    if (!engine) return false;
    registered = SUCCEEDED(engine->RegisterForCallbacks(this));
    if (!registered || FAILED(engine->CreateMasteringVoice(&master))) return false;
    WAVEFORMATEX stereo{WAVE_FORMAT_PCM, 2, 48000, 48000*4, 4, 16, 0};
    if (FAILED(engine->CreateSourceVoice(&source, &stereo, XAUDIO2_VOICE_NOPITCH, 1.f))) return false;
    next = 0;
    return SUCCEEDED(source->Start(0));
}

void Audio::disconnect() {
    if (engine) {
        engine->StopEngine();
        if (registered) engine->UnregisterForCallbacks(this);
        if (source) source->DestroyVoice();
        if (master) master->DestroyVoice();
        engine->Release();
    }
    source = nullptr;
    master = nullptr;
    engine = nullptr;
    registered = false;
}

void Audio::pause(bool enabled) {
    if (paused == enabled) return;
    paused = enabled;
    if (!engine) return;
    if (paused) engine->StopEngine();
    else if (FAILED(engine->StartEngine())) deviceLost.store(true);
}

void Audio::update(const Game& game, float dt) {
    if (paused) return;
    score.sync(game);
    if (deviceLost.exchange(false)) disconnect();
    if (!engine && GetTickCount64() >= retryAt) {
        retryAt = GetTickCount64() + 4000;
        if (!connect()) disconnect();
    }
    if (!source) {
        skipped += std::min(dt, .12f) * 48000;
        while (skipped >= frames) {
            score.mix(samples[0].data(), frames);
            skipped -= frames;
        }
        return;
    }

    XAUDIO2_VOICE_STATE state{};
    source->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
    // Six 10 ms blocks cover ordinary 30 Hz frames. Retain two free blocks so
    // the mixer never modifies a buffer that has already gone to the device.
    for (unsigned queued = state.BuffersQueued; queued < 6; ++queued) {
        auto& block = samples[next];
        score.mix(block.data(), frames);
        XAUDIO2_BUFFER payload{};
        payload.AudioBytes = sizeof block;
        payload.pAudioData = reinterpret_cast<const BYTE*>(block.data());
        if (FAILED(source->SubmitSourceBuffer(&payload))) {
            deviceLost.store(true);
            return;
        }
        next = (next + 1) % blocks;
    }
}

} // namespace roundpc
