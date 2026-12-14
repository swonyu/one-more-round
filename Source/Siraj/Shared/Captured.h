#pragma once
#include "SirajMath.h"

namespace siraj {

// A single retargeted pose, in world metres after actor scale, heading and
// floor correction. Bilateral arrays use anatomical left (0) and right (1).
// All positions are points. Supplied data need only outlive drawActor.
struct Skeleton {
    V pelvis;        // Midpoint of the hip sockets
    V chest;         // Spine between the shoulder blades, below shoulders
    V neck;          // Base of neck between trapezius muscles
    V eyes;          // Midpoint of pupils on the face
    V gaze;          // Point in front of the eyes, not a vector
    V crown;         // Top of bare skull
    V hips[2]{}, knees[2]{}, ankles[2]{};
    V toes[2]{};     // Near the big toe on the upper surface of the foot
    V shoulders[2]{}, elbows[2]{}, wrists[2]{};
    V knuckles[2]{}; // Centroid of the four main knuckles
    V palm[2]{};     // Unit palm directions in world space
    float closure[2]{};
};

} // namespace siraj
