#include "RoundPerformance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "AnimNode_RigLogic.h"

namespace {
// Everything crossing to a parallel animation task is copied on PreUpdate.
struct FPerformanceSource final : FAnimNode_Base {
    FRingExpression In;
    FCompactPoseBoneIndex Neck{INDEX_NONE},Upper{INDEX_NONE};
    FTransform NeckBasis,NeckParent,UpperBasis,UpperParent;
    virtual void CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) override {
        const auto& Bones=Context.AnimInstanceProxy->GetRequiredBones();
        auto Find=[&](const TCHAR* Name){
            int32 Mesh= Bones.GetReferenceSkeleton().FindBoneIndex(FName(Name));
            return Mesh<0?FCompactPoseBoneIndex(INDEX_NONE):Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh));
        };
        auto Ref=[&](FCompactPoseBoneIndex Bone){
            FTransform Basis=FTransform::Identity;
            for(auto I=Bone;I.GetInt()!=INDEX_NONE;I=Bones.GetParentBoneIndex(I))
                Basis=Basis*Bones.GetRefPoseTransform(I);
            return Basis;
        };
        Neck=Find(TEXT("neck_01"));Upper=Find(TEXT("neck_02"));
        if(Neck.GetInt()!=INDEX_NONE&&Upper.GetInt()!=INDEX_NONE){
            NeckBasis=Ref(Neck);UpperBasis=Ref(Upper);
            NeckParent=Ref(Bones.GetParentBoneIndex(Neck));
            UpperParent=Ref(Bones.GetParentBoneIndex(Upper));
        }
    }
    virtual void Evaluate_AnyThread(FPoseContext& Output) override {
        Output.ResetToRefPose();
        // Tuck the shoulder patch inside the separately animated vest. The
        // jaw and every joint above neck_02 retain their reference basis.
        if(Neck.GetInt()!=INDEX_NONE&&Upper.GetInt()!=INDEX_NONE){
            const FVector Pivot=In.Eyes-FVector(0,10.15,18.55);
            FTransform Crop(FQuat::Identity,Pivot*.82,FVector(.18));
            FTransform Base=NeckBasis;
            Base.SetScale3D(FVector(.88));
            In.Collar.Fit(Crop,Base);
            Output.Pose[FCompactPoseBoneIndex(0)]=Output.Pose[FCompactPoseBoneIndex(0)]*Crop;
            Output.Pose[Neck]=Base.GetRelativeTransform(NeckParent*Crop);
            auto End=UpperParent.GetRelativeTransform(NeckBasis)*Base;
            Output.Pose[Upper]=UpperBasis.GetRelativeTransform(End);
        }
        auto Curve=[&](FName Tag,float Value){Output.Curve.Set(Tag,FMath::Clamp(Value,0.f,1.f));};
        const auto& X=In;
        #define PAIR(Tag,V) {static const FName L(TEXT("CTRL_expressions_" #Tag "L"));static const FName R(TEXT("CTRL_expressions_" #Tag "R"));Curve(L,V);Curve(R,V);}
        PAIR(eyeBlink,X.Blink);
        PAIR(browDown,X.Alert);
        PAIR(eyeLookDown,X.LookDown);
        PAIR(eyeLookLeft,-X.Side);
        PAIR(eyeLookRight,X.Side);
        PAIR(mouthPressU,X.Press);
        PAIR(mouthPressD,X.Press);
        PAIR(mouthCornerUp,X.Smile);
        PAIR(noseWrinkle,X.Pain*.64f);
        PAIR(eyeCheekRaise,.09f+X.Pain*.63f);
        #undef PAIR
        Curve(TEXT("CTRL_expressions_jawOpen"),X.Breath+X.Speech+X.Pain*.16f);
    }
};
struct FPerformanceProxy final : FAnimInstanceProxy {
    FPerformanceSource Face;
    FAnimNode_RigLogic Solve;
    explicit FPerformanceProxy(UAnimInstance* Instance):FAnimInstanceProxy(Instance){
        Solve.AnimSequence.SetLinkNode(&Face);
    }
    virtual FAnimNode_Base* GetCustomRootNode() override{return &Solve;}
    virtual void PreUpdate(UAnimInstance* Instance,float Dt) override{
        FAnimInstanceProxy::PreUpdate(Instance,Dt);
        Face.In=static_cast<URoundPerformance*>(Instance)->Expression;
    }
};
}
FAnimInstanceProxy* URoundPerformance::CreateAnimInstanceProxy(){return new FPerformanceProxy(this);}
void URoundPerformance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy){delete static_cast<FPerformanceProxy*>(Proxy);}
