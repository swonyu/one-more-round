#pragma once
#include <cstdint>

namespace siraj {

struct Game;

// One mixer per game. Advance the game and update its camera, call sync once,
// then let the host clear Game::cues. Both calls belong to the same thread.
class Score {
public:
    Score();
    ~Score();
    Score(const Score&) = delete;
    Score& operator=(const Score&) = delete;

    void sync(const Game& game);
    // Writes exactly frames stereo pairs at 48 kHz. No device or file access.
    void mix(int16_t* interleaved, int frames);

private:
    struct State;
    State* state;
};

}
