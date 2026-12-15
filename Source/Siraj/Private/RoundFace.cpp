#include "RoundSession.h"
#include "RoundPerformance.h"
#include "RoundArmPerformance.h"
#include "RoundHost.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GroomComponent.h"
#include "GroomBindingAsset.h"
#include "GroomAsset.h"
#include "Math/RotationMatrix.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "MoriLocksRuntime.h"

namespace {
static const TCHAR* CastPaths[9][9]={
#include "Performers.inl"
};
template<typename T>
T* ReadAsset(const FString& Folder,const FString& Name){
    const FString Key=Folder/Name;
    if(!FPackageName::DoesPackageExist(Key))return nullptr;
    return LoadObject<T>(nullptr,*(Key+TEXT(".")+Name));
}
FVector Point(const siraj::V& A){return FVector(A.y,A.x,A.z);}
FVector Joint(const FReferenceSkeleton& Ref,FName Name){
    FTransform Basis=FTransform::Identity;
    for(int32 i=Ref.FindBoneIndex(Name);i>=0;i=Ref.GetParentIndex(i))
        Basis=Basis*Ref.GetRefBonePose()[i];
    return Basis.GetTranslation();
}
void Install(FRoundSession& Session,int Id){
    auto& Person=Session.Faces[Id];
    Person.Attempted=true;
    if(!CastPaths[Id][1])return;
    FString Name(CastPaths[Id][0]);
    const FString Folder=TEXT("/Game/MetaHumans")/Name;
    USkeletalMesh* Model=ReadAsset<USkeletalMesh>(Folder/TEXT("Face"),TEXT("SKM_")+Name+TEXT("_FaceMesh"));
    if(!Model){
        UE_LOG(LogTideway,Display,TEXT("Using original mesh for %s"),*Name);return;
    }
    const auto& Ref=Model->GetRefSkeleton();
    const auto Mid=(Joint(Ref,TEXT("FACIAL_L_Eye"))+Joint(Ref,TEXT("FACIAL_R_Eye")))*.5;
    const bool FacingY=Mid.Y>0;
    if(Mid.Z>110&&Mid.Z<220)Person.Anchor=Mid+FVector(0,FacingY?1.18:-1.18,-.29);
    UE_LOG(LogTideway,Display,TEXT("OMR %s eyes %s neck %s head %s bones %d, morphs %d, materials %d"),
        *Name,*Mid.ToString(),*Joint(Ref,TEXT("neck_01")).ToString(),*Joint(Ref,TEXT("head")).ToString(),
        Ref.GetNum(),Model->GetMorphTargets().Num(),Model->GetMaterials().Num());
    auto* Component=NewObject<USkeletalMeshComponent>(Session.Set);
    Session.Set->AddInstanceComponent(Component);
    Component->SetupAttachment(Session.Set->GetRootComponent());
    Component->SetMobility(EComponentMobility::Movable);
    Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Component->SetGenerateOverlapEvents(false);
    Component->SetCanEverAffectNavigation(false);
    Component->SetSkeletalMeshAsset(Model);
    Component->SetDisablePostProcessBlueprint(true);
    Component->SetAnimInstanceClass(URoundPerformance::StaticClass());
    Component->SetCastShadow(true);
    Component->SetReceivesDecals(false);
    Component->SetBoundsScale(1.24f);
    Component->SetForcedLOD(1);
    Component->SetVisibility(false);
    Component->RegisterComponent();
    Component->AddTickPrerequisiteActor(Session.PC);
    Person.Mesh=Component;
    Person.Mesh->SetComponentTickEnabled(false);
    const FString GroomRoot=Folder/TEXT("Grooms");
    for(int k=1;CastPaths[Id][k];++k){
        FString Style(CastPaths[Id][k]);
        UGroomAsset* Asset=ReadAsset<UGroomAsset>(GroomRoot,Style);
        UGroomBindingAsset* Binding=ReadAsset<UGroomBindingAsset>(GroomRoot,Style+TEXT("_Binding"));
        if(!Asset||!Binding){
            UE_LOG(LogTideway,Warning,TEXT("Missing %s groom for %s"),*Style,*Name);
            continue;
        }
        auto* Groom=NewObject<UGroomComponent>(Session.Set);
        Session.Set->AddInstanceComponent(Groom);
        Groom->SetupAttachment(Component);
        Groom->SetMobility(EComponentMobility::Movable);
        Groom->SetCastShadow(true);
        Groom->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Groom->SetCanEverAffectNavigation(false);
        Groom->SimulationSettings.bOverrideSettings=true;
        Groom->SimulationSettings.SolverSettings.bEnableSimulation=false;
        Groom->SetGroomAsset(Asset,Binding,false);
        Groom->SetStableRasterization(true);
        Groom->SetVisibility(false);
        Groom->RegisterComponent();
        // Preserve the silhouette of the fine brows in a medium shot.
        const bool HeroBrow=(Id==0||Id==2)&&Style.StartsWith(TEXT("Eyebrows_"));
        if(HeroBrow&&Groom->GroomGroupsDesc.Num()==1&&Asset->GetHairGroupsRendering().Num()==1){
            const auto& Profile=Asset->GetHairGroupsRendering()[0].GeometrySettings;
            const float Width=Profile.HairWidth_Override?Profile.HairWidth:0.f;
            const float Target=Id==0?.017f:.015f;
            if(Width<Target)Groom->SetHairWidth(Target);
            if(Session.IsCheck)UE_LOG(LogTideway,Display,
                TEXT("OMR brow %s source %.5f override %d now %.5f forceCards %d"),
                *Style,Width,int(Groom->GroomGroupsDesc[0].HairWidth_Override),
                Groom->GroomGroupsDesc[0].HairWidth_Override?Groom->GroomGroupsDesc[0].HairWidth:Width,
                int(Groom->bUseCards));
        }
        const FString Prefix=TEXT("MI_WI_")+Style;
        auto* Fibers=ReadAsset<UMaterialInterface>(GroomRoot,Prefix+TEXT("_Hair"));
        auto* Cards=ReadAsset<UMaterialInterface>(GroomRoot,Prefix+TEXT("_Hair_Cards"));
        auto* Brows=ReadAsset<UMaterialInterface>(GroomRoot,Prefix+TEXT("_Facial_Hair"));
        for(int32 Slot=0;Slot<Groom->GetNumMaterials();++Slot){
            auto* Current=Groom->GetMaterial(Slot);
            if(HeroBrow&&Session.IsCheck){
                const auto& Slots=Asset->GetHairGroupsMaterials();
                auto* Raw=Slots.IsValidIndex(Slot)?Slots[Slot].Material.Get():nullptr;
                UE_LOG(LogTideway,Display,TEXT("OMR brow %s slot %d raw %s resolved %s"),
                    *Style,Slot,*GetNameSafe(Raw),*GetNameSafe(Current));
            }
            FString Key=Current?Current->GetName():FString();
            UMaterialInterface* Wanted=Key.Contains(TEXT("Cards"))?Cards:
                Key.Contains(TEXT("Facial"))?Brows:Key.Contains(TEXT("Helmet"))?nullptr:Fibers;
            if(!Wanted)continue;
            UMaterialInterface* Use=Wanted;
            // The source wardrobe can fall back to its light-brown material in a
            // cooked build. Carry each actor's pigment into both cards and strands.
            static constexpr float Pigment[]={.94f,.965f,.96f,.71f,.93f,.60f,.95f,.91f,.84f};
            static constexpr float Silver[]={.011f,0,0,.008f,.055f,.015f,.016f,.013f,.44f};
            bool Scalp=Style.StartsWith(TEXT("Hair_"));
            if(auto* Dye=UMaterialInstanceDynamic::Create(Wanted,Groom)){
                Dye->SetScalarParameterValue(TEXT("hairMelanin"),Pigment[Id]);
                Dye->SetScalarParameterValue(TEXT("HairRoughness"),Scalp?.445f:.485f);
                Dye->SetScalarParameterValue(TEXT("hairRedness"),Id==5?.17f:.055f);
                Dye->SetScalarParameterValue(TEXT("WhiteAmount"),Silver[Id]);
                Dye->SetScalarParameterValue(TEXT("MelaninVariationFine"),.064f);
                Dye->SetScalarParameterValue(TEXT("MelaninVariationRough"),.083f);
                Use=Dye;
            }
            Groom->SetMaterial(Slot,Use);
        }
        Person.Hair.Add(Groom);
    }
    if(Id==0)InstallMoriLocks(Session,Component);
    Session.Story.faces[Id].external=true;
    InstallRingArms(Session,Id,Name);
    if(Id==0)Session.Story.useLeadFace=true;
    UE_LOG(LogTideway,Display,TEXT("OMR %s binding loaded, grooms %d, animation %s"),
        *Name,Person.Hair.Num(),*GetNameSafe(Component->GetAnimInstance()));
}
}
void FRoundSession::PrepareFaces(){
    if(!Story.worldLive||FParse::Param(FCommandLine::Get(),TEXT("OMRFallback")))return;
    using namespace siraj;
    const auto Scene=Story.scenePage();
    const bool BoutView=Scene==Page::Walkout||Scene==Page::Ring||Scene==Page::Break||
        Scene==Page::Verdict||Scene==Page::Receipt;
    for(int i=0;i<9;++i){
        if(Faces[i].Attempted)continue;
        bool Needed=i==0||(BoutView?i==Story.bout.fighter[1].actor:i<=3);
        if(Scene==Page::Opening)Needed=(i==0&&Story.story!=1)||(i==1&&Story.story==2);
        if(Scene==Page::Morning)Needed=i==0||i==Story.morningCast();
        if(Story.outside)Needed=i==0||(i==1&&Story.visit().place==Place::Lookout&&
            len2(Story.walking-landmark(Place::Lookout).npc)<20.f*20.f);
        if(Needed)Install(*this,i);
    }
}
void FRoundSession::AnimateFaces(){
    using namespace siraj;
    const auto Scene=Story.scenePage();
    for(int i=0;i<9;++i){
        auto& Person=Faces[i];
        if(!Person.Mesh)continue;
        const auto& Pose=Story.faces[i];
        const bool Live=Story.worldLive&&Pose.visible;
        if(Person.Shown!=Live){
            Person.Mesh->SetComponentTickEnabled(Live);
            Person.Mesh->SetVisibility(Live,true);
            Person.Shown=Live;
        }
        if(!Live){PoseRingArms(*this,i,false,0);continue;}
        const auto& Frame=Pose.frame;
        const FVector Origin=Point(Frame.origin)*100.;
        FQuat Rotation=FRotationMatrix::MakeFromXY(-Point(Frame.x),Point(Frame.y)).ToQuat();
        if(Person.Anchor.Y<0)Rotation=Rotation*FQuat(FVector::UpVector,UE_PI);
        const float Scale=Frame.scale*(i==0?1.003f:1.f);
        FTransform PoseWorld(Rotation,Origin-Rotation.RotateVector(Person.Anchor*Scale),FVector(Scale));
        Person.Mesh->SetWorldTransform(PoseWorld);
        const float Distance=len(Story.camera.eye-Frame.origin);
        const int Tier=Distance>8.f?2:Distance>4.85f||Story.prefs.quality==0?1:0;
        PoseRingArms(*this,i,true,Tier);
        if(Person.Detail!=Tier){
            Person.Detail=Tier;
            Person.Mesh->SetForcedLOD(Tier+1);
            for(auto* Groom:Person.Hair){
                Groom->SetForcedLOD(Tier);
            }
        }
        if(auto* Instance=Cast<URoundPerformance>(Person.Mesh->GetAnimInstance())){
            auto& X=Instance->Expression;
            X.Eyes=Person.Anchor;
            X.Collar.Read(Pose.joints,Frame.scale,PoseWorld,Person.Anchor.Y>=0,Pose.externalArms);
            const float Time=Pose.time+.393f*i;
            const bool Exert=Scene==Page::Ring||Scene==Page::Walkout||Scene==Page::Lesson;
            float Blink=FMath::Abs(FMath::Fmod(Time+.63f,3.77f+.107f*i)-2.825f);
            X.Pain=clamp(Pose.impact*1.15f);
            X.Blink=FMath::Max(X.Pain*.96f,smooth(1-Blink/.092f));
            X.Alert=Exert?.31f:i==0?.07f:.042f;
            X.Breath=Exert?.027f+(.055f+.125f*Pose.fatigue)*(.5f+.5f*FMath::Sin(Time*4.51f)):0.f;
            X.Speech=Story.speaker()==i?Story.jawWeight():0;
            X.Press=Exert?.21f:X.Speech>.003f?.008f:.064f;
            X.Smile=Pose.move==Move::Win?.54f:0.f;
            X.LookDown=i==0&&Scene==Page::Opening?.17f:.004f;
            X.Side=.035f*FMath::Sin(Time*1.23f);
            // Lift the resting lids for dialogue. Impacts, exertion and blinks
            // override this expression before the DNA solve on the animation task.
            static const bool NeutralShelf=FParse::Param(FCommandLine::Get(),TEXT("OMRNeutralShelf"));
            X.BrowShelfCm=NeutralShelf?0.f:(i==2?.315f:i==0?.26f:0.f)*
                (1.f-smooth(clamp((Distance-3.6f)/1.2f)));
            const bool Aya=i==2;
            const bool Portrait=(i==0||Aya)&&!Exert;
            const bool Talking=Scene==Page::Morning||Scene==Page::AfterBell;
            const float Open=FMath::Clamp(1.f-X.Blink,0.f,1.f)*(1.f-X.Pain);
            X.UpperLid=Portrait?(Aya?.17f:.155f)*Open:0.f;
            X.Widen=Portrait?(Aya?.057f:.055f)*Open:0.f;
            X.InnerBrow=Portrait?(Aya?.12f:.036f)*Open:0.f;
            X.LookUp=Portrait&&Talking&&Aya?.10f*Open:0.f;
            X.RestCheek=Portrait?(Aya?.008f:.018f):.09f;
            if(Portrait){
                X.Alert=Aya?0.f:.036f;
                if(Talking&&Aya)X.LookDown=0.f;
                if(Talking&&i==0&&(Scene==Page::AfterBell?Story.lastPartner():Story.morningCast())==2)X.LookDown=.068f;
            }
            if(IsCheck&&i==0&&(Frames==48||Frames==390||Frames%600==0)){
                const auto Eye=Person.Mesh->GetSocketLocation(TEXT("FACIAL_L_Eye"));
                UE_LOG(LogTideway,Display,TEXT("OMR face frame %lld desired %s measured eye %s"),static_cast<long long>(Frames),*Origin.ToString(),*Eye.ToString());
            }
        }
    }
}
