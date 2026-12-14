#pragma once

#include "SirajMath.h"

namespace ringarm {

using siraj::V;

// Centimetres in the source mesh's component space. The mask is evaluated
// before cooking. No runtime component is allowed to use the source body.
struct Cut
{
    V shoulder, elbow, wrist, outward;

    bool nearArm(V point) const {
        auto distance2=[&](V a,V b) {
            V d=b-a;
            float t=siraj::clamp(dot(point-a,d)/std::max(1.f,len2(d)));
            return len2(point-a-d*t);
        };
        return dot(point-shoulder,outward)>=-4.41f &&
            (distance2(shoulder,elbow)<14.f*14.f||distance2(elbow,wrist)<11.f*11.f||
             len2(point-wrist)<25.f*25.f);
    }

    // Reject torso points even if the clavicle has incidental chest weights.
    // Preserve all the wrist and finger islands, including detached nails.
    bool keep(V point,float armWeight,float girdleWeight) const {
        V fromRoot=point-shoulder;
        float across=dot(fromRoot,outward);
        if(across < -4.4f || !nearArm(point)) return false;
        if(armWeight>.55f) return true;
        if(len2(fromRoot)>13.f*13.f) return false;
        float lower=std::max(0.f,-fromRoot.z-5.5f);
        return across > -4.4f+.63f*lower && (armWeight>.025f || girdleWeight>.29f);
    }
};
}
