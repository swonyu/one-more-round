#include "RoundArmPerformance.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Math/RotationMatrix.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "RoundHost.h"
#include "RoundSession.h"

namespace {
using siraj::V;
V FloatPoint(const FVector& P) {return {float(P.X),float(P.Y),float(P.Z)};}
FVector Vector(V P) {return {P.x,P.y,P.z};}

// Bone indices used to sample the bind pose are mesh indices. The animation
// task always writes compact indices, which can change after every LOD switch.
struct FSideBones
{
    int32 Shoulder=INDEX_NONE,Upper=INDEX_NONE,Fore=INDEX_NONE,Hand=INDEX_NONE;
    int32 Digit[ringarm::digits][ringarm::joints]{};
};

struct FArmBinding
{
    FSideBones Ids[2];
    ringarm::Bind Bind[2];
    TArray<FTransform> Rest;

    bool Load(const FReferenceSkeleton& Ref) {
        Rest.SetNum(Ref.GetNum());
        for(int32 I=0;I<Rest.Num();++I) {
            const int32 Parent=Ref.GetParentIndex(I);
            Rest[I]=Ref.GetRefBonePose()[I];
            if(Parent>=0) Rest[I]=Rest[I]*Rest[Parent];
        }
        auto Point=[&](int32 I){return FloatPoint(Rest[I].GetTranslation());};
        static const TCHAR* const FingerNames[]={TEXT("index"),TEXT("middle"),TEXT("ring"),TEXT("pinky"),TEXT("thumb")};
        for(int32 I=0;I<2;++I) {
            const TCHAR* Side=I?TEXT("r"):TEXT("l");
            auto Find=[&](const TCHAR* Bone) {
                return Ref.FindBoneIndex(FName(*FString::Printf(TEXT("%s_%s"),Bone,Side)));
            };
            auto& Id=Ids[I];
            auto& Body=Bind[I];
            Id.Shoulder=Find(TEXT("clavicle"));
            Id.Upper=Find(TEXT("upperarm"));
            Id.Fore=Find(TEXT("lowerarm"));
            Id.Hand=Find(TEXT("hand"));
            if(Id.Shoulder<0||Id.Upper<0||Id.Fore<0||Id.Hand<0) return false;
            Body.shoulder=Point(Id.Upper);
            Body.elbow=Point(Id.Fore);
            Body.wrist=Point(Id.Hand);
            for(int32 D=0;D<ringarm::digits;++D) {
                for(int32 J=0;J<ringarm::joints;++J) {
                    const FString Bone=FString::Printf(TEXT("%s_%02d_%s"),FingerNames[D],J+1,Side);
                    int32 Index=Ref.FindBoneIndex(FName(*Bone));
                    if(Index<0) return false;
                    Id.Digit[D][J]=Index;
                    Body.finger[D][J]=Point(Index);
                }
                const auto& P=Rest[Id.Digit[D][1]];
                const auto& Tip=Rest[Id.Digit[D][2]];
                auto Direction=P.InverseTransformVectorNoScale(Tip.GetTranslation()-P.GetTranslation());
                Body.distal[D]=FloatPoint(Tip.TransformVectorNoScale(Direction.GetSafeNormal()));
            }
            if(!Body.valid()) return false;
        }
        return true;
    }
};

enum class EArmPart : uint8 {Inherit,Root,Shoulder,Upper,Fore,Hand,UpperTwist,ForeTwist,ElbowTip,ElbowSide,Digit};
struct FArmLink
{
    int32 Parent=INDEX_NONE;
    EArmPart Part=EArmPart::Inherit;
    int32 Side=0,Digit=0,Joint=0;
    FTransform Rest;
};

struct FRingArmsNode final : FAnimNode_Base
{
    ringarm::Input Frame;
    ringarm::Bind Bind[2];
    TArray<FArmLink> Links;
    TArray<FTransform> Component;
    bool Ready=false;

    virtual void CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) override {
        Ready=false;
        const auto& Bones=Context.AnimInstanceProxy->GetRequiredBones();
        const auto& Ref=Bones.GetReferenceSkeleton();
        const auto& Indices=Bones.GetBoneIndicesArray();
        FArmBinding Source;
        if(Indices.IsEmpty()||!Source.Load(Ref)) return;
        Links.Reset(Indices.Num());
        Component.SetNum(Indices.Num());
        int32 Landmarks=0;
        for(int32 K=0;K<Indices.Num();++K) {
            const int32 Index=Indices[K];
            FArmLink& Link=Links.AddDefaulted_GetRef();
            Link.Rest=Source.Rest[Index];
            Link.Parent=Bones.GetParentBoneIndex(FCompactPoseBoneIndex(K)).GetInt();
            if(Link.Parent>=K) return;
            if(Link.Parent==INDEX_NONE) Link.Part=EArmPart::Root;
            const FString Name=Ref.GetBoneName(Index).ToString();
            for(int32 I=0;I<2;++I) {
                const auto& Id=Source.Ids[I];
                if(Index==Id.Shoulder) Link.Part=EArmPart::Shoulder;
                else if(Index==Id.Upper) Link.Part=EArmPart::Upper;
                else if(Index==Id.Fore) Link.Part=EArmPart::Fore;
                else if(Index==Id.Hand) Link.Part=EArmPart::Hand;
                else continue;
                Link.Side=I;
                ++Landmarks;
            }
            if(Name.StartsWith(TEXT("upperarm_twist_"))||Name.StartsWith(TEXT("lowerarm_twist_"))) {
                Link.Part=Name.StartsWith(TEXT("lowerarm"))?EArmPart::ForeTwist:EArmPart::UpperTwist;
                Link.Side=Name.EndsWith(TEXT("_r"))?1:0;
            }
            if(Name.StartsWith(TEXT("lowerarm_bck_"))||Name.StartsWith(TEXT("lowerarm_in_"))||
               Name.StartsWith(TEXT("lowerarm_out_"))) {
                Link.Part=Name.StartsWith(TEXT("lowerarm_bck_"))?EArmPart::ElbowTip:EArmPart::ElbowSide;
                Link.Side=Name.EndsWith(TEXT("_r"))?1:0;
            }
            for(int32 I=0;I<2;++I) for(int32 D=0;D<ringarm::digits;++D)
                for(int32 J=0;J<ringarm::joints;++J) {
                    if(Index==Source.Ids[I].Digit[D][J]) {
                        Link.Part=EArmPart::Digit;
                        Link.Side=I;
                        Link.Digit=D;
                        Link.Joint=J;
                    }
                }
        }
        Bind[0]=Source.Bind[0];
        Bind[1]=Source.Bind[1];
        Ready=Landmarks==8;
    }

    virtual void Evaluate_AnyThread(FPoseContext& Output) override {
        Output.ResetToRefPose();
        if(!Frame.active||!Ready||Links.Num()!=Output.Pose.GetNumBones()) {
            // An uninitialized actor must never flash unposed arms.
            if(Output.Pose.GetNumBones())
                Output.Pose[FCompactPoseBoneIndex(0)]=FTransform(FQuat::Identity,Vector(ringarm::center),FVector(.0001));
            return;
        }
        const auto Torso=ringarm::torsoRotation(Bind,Frame);
        const auto Root=ringarm::about(Torso,(Bind[0].shoulder+Bind[1].shoulder)*.5f,ringarm::center);
        const float Width=siraj::len(Frame.arm[0].shoulder-Frame.arm[1].shoulder);
        const float Mass=siraj::clamp(1.f+.65f*(Width/40.4f-1.f),.92f,1.10f);
        const ringarm::Solution Result[]={
            ringarm::solve(Bind[0],Frame.arm[0],Torso,0,Mass),
            ringarm::solve(Bind[1],Frame.arm[1],Torso,1,Mass)
        };
        for(int32 K=0;K<Links.Num();++K) {
            const FArmLink& Link=Links[K];
            const auto Index=FCompactPoseBoneIndex(K);
            const int32 I=Link.Side;
            const auto& Side=Result[I];
            const V Point=FloatPoint(Link.Rest.GetTranslation());
            ringarm::Warp Motion;
            switch(Link.Part) {
            case EArmPart::Root: Motion=Root;break;
            case EArmPart::Shoulder: Motion=Side.shoulder;break;
            case EArmPart::Upper: Motion=Side.upper;break;
            case EArmPart::Fore: Motion=Side.fore;break;
            case EArmPart::Hand: Motion=Side.hand;break;
            case EArmPart::Digit: Motion=Side.finger[Link.Digit][Link.Joint];break;
            case EArmPart::UpperTwist:
            case EArmPart::ForeTwist:
                Motion=Side.twist(Link.Part==EArmPart::ForeTwist,Point,Bind[I],Frame.arm[I]);
                break;
            case EArmPart::ElbowTip:
            case EArmPart::ElbowSide:
                if(Frame.fitElbows) {
                    Motion=Side.elbowSkin(Link.Part==EArmPart::ElbowTip,Point,Bind[I],Frame.arm[I]);
                    break;
                }
                [[fallthrough]];
            case EArmPart::Inherit:
                Component[K]=Output.Pose[Index]*Component[Link.Parent];
                continue;
            }
            const auto& Q=Motion.orientation;
            const FQuat Rotation=FRotationMatrix::MakeFromXY(Vector(Q.x),Vector(Q.y)).ToQuat();
            Component[K]=FTransform((Rotation*Link.Rest.GetRotation()).GetNormalized(),
                Vector(Motion.point(Point)),Link.Rest.GetScale3D()*double(Motion.size));
            Output.Pose[Index]=Link.Parent<0?Component[K]:Component[K].GetRelativeTransform(Component[Link.Parent]);
            Output.Pose[Index].NormalizeRotation();
        }
    }
};

struct FRingArmsProxy final : FAnimInstanceProxy
{
    FRingArmsNode Arms;
    explicit FRingArmsProxy(UAnimInstance* Instance):FAnimInstanceProxy(Instance) {}
    virtual FAnimNode_Base* GetCustomRootNode() override {return &Arms;}
    virtual void PreUpdate(UAnimInstance* Instance,float Dt) override {
        FAnimInstanceProxy::PreUpdate(Instance,Dt);
        // Pass only solved vectors and scalar state to the animation worker.
        Arms.Frame=static_cast<URoundArmPerformance*>(Instance)->Frame;
    }
};

// Opt-in evidence comes from the completed skinned pose, after UE builds
// its component-space transforms. Sampling here avoids reading last frame.
void TraceLandmarks(USkeletalMeshComponent* Arms,const FString& Name,const FArmBinding& Binding)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("OMRTraceArms"))) return;
    const FSideBones Left=Binding.Ids[0],Right=Binding.Ids[1];
    Arms->RegisterOnBoneTransformsFinalizedDelegate(
        FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateWeakLambda(Arms,
        [Arms,Name,Left,Right,Count=0,Last=-1,Peak=0.0]() mutable {
            if(!IsInGameThread()) return;
            const auto* Instance=Cast<URoundArmPerformance>(Arms->GetAnimInstance());
            if(!Instance||!Instance->Frame.active) return;
            const auto& Final=Arms->GetComponentSpaceTransforms();
            double Error=0;
            for(int32 I=0;I<2;++I) {
                const auto& Id=I?Right:Left;
                const auto& T=Instance->Frame.arm[I];
                auto Measure=[&](int32 Index,V Target) {
                    if(!Final.IsValidIndex(Index)) return 1000.;
                    return FVector::Dist(Final[Index].GetTranslation(),Vector(Target));
                };
                Error=FMath::Max(Error,Measure(Id.Upper,T.shoulder));
                Error=FMath::Max(Error,Measure(Id.Fore,T.elbow));
                Error=FMath::Max(Error,Measure(Id.Hand,T.wrist));
            }
            Peak=FMath::Max(Peak,Error);
            const int32 LOD=Arms->GetPredictedLODLevel();
            if(LOD!=Last||Count%120==0||Error>.1) {
                UE_LOG(LogTideway,Display,TEXT("OMR arm sample %s tick %d LOD %d errorCm %.5f peakCm %.5f curl %.3f %.3f"),
                    *Name,Count,LOD,Error,Peak,Instance->Frame.arm[0].closure,Instance->Frame.arm[1].closure);
                Last=LOD;
            }
            ++Count;
        }));
#endif
}
}

FAnimInstanceProxy* URoundArmPerformance::CreateAnimInstanceProxy() {return new FRingArmsProxy(this);}
void URoundArmPerformance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) {delete static_cast<FRingArmsProxy*>(Proxy);}

void InstallRingArms(FRoundSession& Session,int32 Id,const FString& Name)
{
    if(FParse::Param(FCommandLine::Get(),TEXT("OMRProceduralArms"))) return;
    const FString Key=TEXT("SKM_")+Name+TEXT("_RingArms");
    const FString Path=TEXT("/Game/MetaHumans")/Name/TEXT("Body")/Key;
    if(!FPackageName::DoesPackageExist(Path)) return;
    auto* Model=LoadObject<USkeletalMesh>(nullptr,*(Path+TEXT(".")+Key));
    const auto* Signature=Model?Cast<URoundArmSignature>(Model->GetAssetUserDataOfClass(URoundArmSignature::StaticClass())):nullptr;
    FArmBinding Binding;
    if(!Signature||Signature->Version!=URoundArmSignature::Current||Signature->Performer!=FName(*Name)
       ||Model->GetLODNum()<1||!Binding.Load(Model->GetRefSkeleton())) {
        UE_LOG(LogTideway,Warning,TEXT("Rejected arm mesh for %s, retaining generated costume"),*Name);
        return;
    }
    auto* Arms=NewObject<USkeletalMeshComponent>(Session.Set);
    Session.Set->AddInstanceComponent(Arms);
    Arms->SetupAttachment(Session.Set->GetRootComponent());
    Arms->SetMobility(EComponentMobility::Movable);
    Arms->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Arms->SetGenerateOverlapEvents(false);
    Arms->SetCanEverAffectNavigation(false);
    Arms->SetVisibility(false);
    Arms->SetSkeletalMeshAsset(Model);
    Arms->SetDisablePostProcessBlueprint(true);
    Arms->SetAnimInstanceClass(URoundArmPerformance::StaticClass());
    Arms->SetCastShadow(true);
    Arms->SetReceivesDecals(false);
    Arms->SetBoundsScale(1.8f);
    Arms->SetForcedLOD(1);
    Arms->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Arms->RegisterComponent();
    Arms->AddTickPrerequisiteActor(Session.PC);
    Arms->SetComponentTickEnabled(false);
    if(!Cast<URoundArmPerformance>(Arms->GetAnimInstance())) {
        Arms->DestroyComponent();
        UE_LOG(LogTideway,Warning,TEXT("Arm animation unavailable for %s"),*Name);
        return;
    }
    auto& Face=Session.Faces[Id];
    Face.Arms=Arms;
    Face.ArmLevels=Model->GetLODNum();
    TraceLandmarks(Arms,Name,Binding);
    Session.Story.faces[Id].externalArms=true;
    UE_LOG(LogTideway,Display,TEXT("OMR %s arm rig registered, %d levels"),*Name,Face.ArmLevels);
}

void PoseRingArms(FRoundSession& Session,int32 Id,bool Live,int32 Tier)
{
    auto& Face=Session.Faces[Id];
    auto* Arms=Face.Arms;
    if(!Arms) return;
    auto& Take=Session.Story.faces[Id];
    auto* Instance=Cast<URoundArmPerformance>(Arms->GetAnimInstance());
    if(!Instance) Take.externalArms=false;
    if(Live&&Take.externalArms) {
        const float Scale=Take.frame.scale;
        const auto& S=Take.joints;
        Instance->Frame=ringarm::snapshot(S,Scale,Id);
        if(Instance->Frame.active) {
            const V Midpoint=(S.shoulders[0]+S.shoulders[1])*.5f;
            const FVector Origin=Vector(ringarm::ue(Midpoint))*100.-Vector(ringarm::center)*double(Scale);
            Arms->SetWorldTransform(FTransform(FQuat::Identity,Origin,FVector(Scale)));
            const int32 LOD=FMath::Clamp(Tier+1,1,Face.ArmLevels);
            if(LOD!=Face.ArmLevel) {
                Arms->SetForcedLOD(LOD);
                Face.ArmLevel=LOD;
            }
            if(!Face.ArmsShown) {
                Arms->SetComponentTickEnabled(true);
                Arms->TickAnimation(0.f,false);
                Arms->RefreshBoneTransforms();
                Arms->SetVisibility(true);
                Face.ArmsShown=true;
            }
            return;
        }
        Take.externalArms=false;
        UE_LOG(LogTideway,Warning,TEXT("Invalid joint frame for actor %d, restoring generated arms"),Id);
    }
    if(Face.ArmsShown) {
        Arms->SetVisibility(false);
        Arms->SetComponentTickEnabled(false);
        Face.ArmsShown=false;
    }
}
