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
        PAIR(eyeCheekRaise,X.RestCheek+X.Pain*.63f);
        PAIR(eyeUpperLidUp,X.UpperLid);
        PAIR(eyeWiden,X.Widen);
        PAIR(browRaiseIn,X.InnerBrow);
        PAIR(eyeLookUp,X.LookUp);
        #undef PAIR
        Curve(TEXT("CTRL_expressions_jawOpen"),X.Breath+X.Speech+X.Pain*.16f);
    }
};
// Corrections are offsets in the resting head frame, converted to the
// relevant parent bone's local axes when each LOD's bone map is cached.
struct FPortraitRig final : FAnimNode_RigLogic {
    struct FShift { FCompactPoseBoneIndex Bone; FVector Local; };
    TArray<FShift,TInlineAllocator<28>> Shifts;
    static constexpr int32 ContourBones=16;
    TArray<FShift,TInlineAllocator<ContourBones>> Contours;
    float BrowShelfCm=0.f;
    float MoriContour=0.f;
    void CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) override {
        FAnimNode_RigLogic::CacheBones_AnyThread(Context);
        Shifts.Reset();
        Contours.Reset();
        const auto& Bones=Context.AnimInstanceProxy->GetRequiredBones();
        auto Store=[&](auto& List,const TCHAR* Name,const FVector& Rest){
            const int32 Index=Bones.GetReferenceSkeleton().FindBoneIndex(FName(Name));
            if(Index<0)return;
            const auto Bone=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
            if(Bone.GetInt()==INDEX_NONE)return;
            FTransform Parent=FTransform::Identity;
            for(auto P=Bones.GetParentBoneIndex(Bone);P.GetInt()!=INDEX_NONE;P=Bones.GetParentBoneIndex(P))
                Parent=Parent*Bones.GetRefPoseTransform(P);
            List.Add(FShift{Bone,Parent.InverseTransformVector(Rest)});
        };
        auto Add=[&](const TCHAR* Name,double Depth){
            Store(Shifts,Name,FVector(0,-Depth,0));
        };
        // Leave the lateral nose bridge and ForeheadInA3 fixed.
        // They share weights with fine inner-corner lid triangles.
        Add(TEXT("FACIAL_C_Forehead1"),0.420);
        Add(TEXT("FACIAL_C_Forehead2"),1.000);
        Add(TEXT("FACIAL_C_Forehead3"),1.000);
        Add(TEXT("FACIAL_C_NoseBridge"),0.520);
        Add(TEXT("FACIAL_C_NoseUpper"),0.100);
        Add(TEXT("FACIAL_L_Forehead1"),0.420);
        Add(TEXT("FACIAL_R_Forehead1"),0.420);
        Add(TEXT("FACIAL_L_Forehead2"),1.000);
        Add(TEXT("FACIAL_R_Forehead2"),1.000);
        Add(TEXT("FACIAL_L_Forehead3"),0.950);
        Add(TEXT("FACIAL_R_Forehead3"),0.950);
        Add(TEXT("FACIAL_L_ForeheadInA1"),0.560);
        Add(TEXT("FACIAL_R_ForeheadInA1"),0.560);
        Add(TEXT("FACIAL_L_ForeheadInA2"),1.000);
        Add(TEXT("FACIAL_R_ForeheadInA2"),1.000);
        Add(TEXT("FACIAL_L_ForeheadInB1"),0.420);
        Add(TEXT("FACIAL_R_ForeheadInB1"),0.420);
        Add(TEXT("FACIAL_L_ForeheadInB2"),0.300);
        Add(TEXT("FACIAL_R_ForeheadInB2"),0.300);
        Add(TEXT("FACIAL_L_ForeheadMid1"),0.240);
        Add(TEXT("FACIAL_R_ForeheadMid1"),0.240);
        Add(TEXT("FACIAL_L_ForeheadMid2"),0.440);
        Add(TEXT("FACIAL_R_ForeheadMid2"),0.440);
        Add(TEXT("FACIAL_L_ForeheadOutA1"),0.085);
        Add(TEXT("FACIAL_R_ForeheadOutA1"),0.085);
        Add(TEXT("FACIAL_L_ForeheadOutA2"),0.160);
        Add(TEXT("FACIAL_R_ForeheadOutA2"),0.160);
        // Daigo's close mesh only. Offsets are millimetres in the resting head
        // frame. Jaw descendants keep following the animated jaw.
        if(Context.AnimInstanceProxy->GetLODLevel()!=0)return;
        auto Contour=[&](const TCHAR* Name,double X,double Y,double Z){
            Store(Contours,Name,FVector(X,Y,Z)*.1);
        };
        Contour(TEXT("FACIAL_L_CheekLower1"),-1.55,-1.95,0);
        Contour(TEXT("FACIAL_R_CheekLower1"),1.55,-1.95,0);
        Contour(TEXT("FACIAL_L_CheekLower2"),-2.35,-1.40,0);
        Contour(TEXT("FACIAL_R_CheekLower2"),2.35,-1.40,0);
        Contour(TEXT("FACIAL_L_12IPV_NasolabialB4"),-0.70,-1.35,0);
        Contour(TEXT("FACIAL_R_12IPV_NasolabialB4"),0.70,-1.35,0);
        Contour(TEXT("FACIAL_L_12IPV_NasolabialB7"),-0.40,-0.80,0);
        Contour(TEXT("FACIAL_R_12IPV_NasolabialB7"),0.40,-0.80,0);
        Contour(TEXT("FACIAL_L_12IPV_ChinS4"),-0.65,0,-0.40);
        Contour(TEXT("FACIAL_R_12IPV_ChinS4"),0.65,0,-0.40);
        Contour(TEXT("FACIAL_L_Chin2"),-0.24,0.75,-0.44);
        Contour(TEXT("FACIAL_R_Chin2"),0.24,0.75,-0.44);
        Contour(TEXT("FACIAL_L_Chin3"),-0.30,0.95,-1.00);
        Contour(TEXT("FACIAL_R_Chin3"),0.30,0.95,-1.00);
        Contour(TEXT("FACIAL_C_Chin2"),0,0.85,-0.45);
        Contour(TEXT("FACIAL_C_Chin3"),0,1.10,-1.10);
        if(Contours.Num()!=ContourBones)Contours.Reset();
    }
    void Evaluate_AnyThread(FPoseContext& Output) override {
        FAnimNode_RigLogic::Evaluate_AnyThread(Output);
        if(BrowShelfCm>0.f){
            for(const auto& S:Shifts)
                Output.Pose[S.Bone].AddToTranslation(S.Local*BrowShelfCm);
        }
        if(MoriContour>0.f&&Output.AnimInstanceProxy->GetLODLevel()==0){
            for(const auto& S:Contours)
                Output.Pose[S.Bone].AddToTranslation(S.Local*MoriContour);
        }
    }
};
struct FPerformanceProxy final : FAnimInstanceProxy {
    FPerformanceSource Face;
    FPortraitRig Solve;
    explicit FPerformanceProxy(UAnimInstance* Instance):FAnimInstanceProxy(Instance){
        Solve.AnimSequence.SetLinkNode(&Face);
    }
    virtual FAnimNode_Base* GetCustomRootNode() override{return &Solve;}
    virtual void PreUpdate(UAnimInstance* Instance,float Dt) override{
        FAnimInstanceProxy::PreUpdate(Instance,Dt);
        Face.In=static_cast<URoundPerformance*>(Instance)->Expression;
        Solve.BrowShelfCm=Face.In.BrowShelfCm;
        Solve.MoriContour=FMath::Clamp(Face.In.MoriContour,0.f,1.f);
    }
};
}
FAnimInstanceProxy* URoundPerformance::CreateAnimInstanceProxy(){return new FPerformanceProxy(this);}
void URoundPerformance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy){delete static_cast<FPerformanceProxy*>(Proxy);}
