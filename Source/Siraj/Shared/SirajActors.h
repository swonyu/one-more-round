#pragma once
#include "SirajMesh.h"
namespace siraj {
void drawOki(Mesh& out,V counterOrigin,V front,float time,V eyeOrCustomer,bool engaged,int detail);
enum class Kind : uint8_t { Fighter, Spectator };
enum class Move : uint8_t { Rest, Walk, Run, Guard, Jab, Cross, Hook, Kick, Heavy,
    Evade, Hit, Stagger, Down, Win, Intro, Taunt, Sit, Coach, Breathe, Spectate, Cheer };
struct Skeleton;
// World-space attachment for a separately rendered head. The origin is
// between the pupils, axes are unit length and scale is the body scale.
struct HeadFrame {
    V origin{},x{1,0,0},y{0,1,0},z{0,0,1};
    float scale=1;
};
struct Pose {
    Kind kind=Kind::Fighter; Move move=Move::Rest;
    V pos; float angle=0; // Feet, metres, facing +Y at zero, clockwise through +X
    float t=0; // Normalized action phase. Wraps for cyclical actions.
    float time=0; // Scene seconds for breathing etc
    float speed=0; // Normalized unsigned gait speed
    float lean=0; // -1..1, positive right
    float flash=0; // 0..1 brief impact highlight
    float fatigue=0; // 0..1
    float size=1;
    int variant=0; // 0 Daigo, 1 Ren, 2 Aya, 3 Sota, 4 Imai, 5 Shun, 6 Okabe, 7 Luis, 8 Kuroda
    int detail=2; // 2 hero, 1 students, 0 crowd
    bool fighting=false;
    const Skeleton* captured=nullptr;
    HeadFrame* headFrame=nullptr; // Optional output written during drawActor
    float captureMix=1;
    bool hideHead=false;          // Omit the head mesh, retaining the neck
    bool nativeArms=false;       // Only when a skinned replacement is present
    // Optional output for ambient contact under the two walking shoes.
    std::array<V,4>* treads=nullptr;
    float (*ground)(V,float)=nullptr; // Optional surface height at world point, blend radius in metres
};
constexpr std::array<float,5> contactPhases{.40f,.45f,.50f,.53f,.58f};
constexpr std::array<float,5> moveReach{1.13f,1.33f,1.04f,1.72f,1.45f};
void drawExchange(Mesh& out,const std::array<Pose,2>& poses,
                  const std::array<Skeleton*,2>& joints,const std::array<float,2>& elapsed);
void drawActor(Mesh& out,const Pose& pose);
void drawActor(Mesh& out,const Pose& pose,Skeleton* result);
}
