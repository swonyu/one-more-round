#pragma once

#include "CoreMinimal.h"
#include "Captured.h"
#include "Math/RotationMatrix.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

// Input to the existing face proxy. Carry only a target in face-local space.
struct FRingNeck
{
    FVector Seat=FVector::ZeroVector;
    FQuat Turn=FQuat::Identity;
    float Width=1;
    bool Active=false;

    void Read(const siraj::Skeleton& Pose,float Scale,const FTransform& Face,bool FacingY,bool Bound) {
        static const bool Enabled=!FParse::Param(FCommandLine::Get(),TEXT("OMRDisableNativeNeck"));
        Active=false;
        if(!Bound||!Enabled||Scale<.1f) return;
        auto Point=[](siraj::V P){return FVector(P.y,P.x,P.z);};
        FVector Across=Point(Pose.shoulders[0]-Pose.shoulders[1]);
        FVector Spine=Point(Pose.neck-Pose.pelvis).GetSafeNormal();
        auto Forward=FVector::CrossProduct(Spine,Across).GetSafeNormal();
        if(Across.ContainsNaN()||Spine.ContainsNaN()||Forward.ContainsNaN()||
           Forward.IsNearlyZero()||Spine.IsNearlyZero()) return;
        Width=FMath::Clamp(float(Across.Size()/(.404*Scale)),.93f,1.10f);
        auto Mid=Point(Pose.shoulders[0]+Pose.shoulders[1])*50.;
        // In the vest the front neckline drops lower than the back. Seat
        // neck_01 above the forward rim, with the lower patch inside it.
        Seat=Face.InverseTransformPosition(Mid+(Spine*4.3-Forward*1.7)*double(Scale));
        const auto Z=Face.InverseTransformVectorNoScale(Spine);
        const auto X=Face.InverseTransformVectorNoScale(FacingY?Across:-Across);
        Turn=FRotationMatrix::MakeFromZX(Z,X).ToQuat().GetNormalized();
        Active=!Seat.ContainsNaN()&&!Turn.ContainsNaN();
    }

    void Fit(FTransform& Crop,FTransform& Base) const {
        if(!Active) return;
        const FVector Source=Base.GetTranslation();
        // Clamp exceptional poses such as a fall. neck_02 and everything
        // above it remain in their unmodified component-space bind poses.
        const FVector Delta=(Seat-Source).GetClampedToMaxSize(5.5);
        const FQuat Rotation=FQuat::Slerp(FQuat::Identity,Turn,.73).GetNormalized();
        const FVector Target=Source+Delta;
        const double Radius=.255*Width;
        Crop=FTransform(Rotation,Target-Rotation.RotateVector(Source*Radius),FVector(Radius));
        Base.SetTranslation(Target);
        Base.SetRotation((Rotation*Base.GetRotation()).GetNormalized());
        Base.SetScale3D(FVector(Width));
    }
};
