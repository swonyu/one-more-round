#pragma once
#include "RoundGame.h"
namespace siraj {
struct Resistance { float left=0,right=0; };
// Soft feedback only. Controls always accept the full range even when tired.
// Backends also require foreground focus and a compatible physical device.
inline Resistance resistance(const Game& g){
    if(!g.prefs.vibration||!g.padMode||!g.playStation||g.leave)return {};
    if(g.page==Page::Lesson){
        const auto& d=g.drill;
        if(d.index>=d.count||d.taken||std::abs(d.center()-d.timer)>.54f)return {};
        return {d.target()==Cover?.16f:0.f,d.target()==Finish?.26f:0.f};
    }
    if(g.page!=Page::Ring||g.bout.winner>=0||g.bout.clock<Bout::opening)return {};
    const auto& f=g.bout.fighter[0];
    if(f.hp<=0||f.move==Move::Down||f.move==Move::Stagger)return {};
    const float left=f.blockLock>0?0.f:f.guarding?.28f:.16f;
    const float right=f.focus>=50&&f.gas>=25?.36f:.0f;
    return {left,right};
}
}
