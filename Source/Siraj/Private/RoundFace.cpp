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
#include "MaterialShared.h"
#include "RHI.h"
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
bool MoriPortrait(){
    static const bool Enabled=!FParse::Param(FCommandLine::Get(),TEXT("OMRBaseMori"));
    return Enabled;
}
// The editor builds a second material instance with the pore layer enabled.
// Its shader is cooked ahead of time. Reject a stale instance if the player
// changes head assemblies or any of the animated expression maps.
bool MoriSkin(USkeletalMeshComponent* Head,bool Trace){
    auto* Detail=ReadAsset<UMaterialInstance>(TEXT("/Game/MetaHumans/Daigo/Face/Materials"),
                                               TEXT("MI_Mori_Portrait_VT"));
    if(!Detail)return false;
    for(int32 Slot=0;Slot<Head->GetNumMaterials();++Slot){
        auto* Face=Cast<UMaterialInstance>(Head->GetMaterial(Slot));
        if(!Face||Face->GetFName()!=FName(TEXT("MI_Face_Skin_Baked_LOD1_VT")))continue;
        if(!Face->Parent||Detail->Parent!=Face->Parent||Face->TextureParameterValues.Num()!=10||
           Detail->TextureParameterValues.Num()!=Face->TextureParameterValues.Num())return false;
        for(const auto& Map:Face->TextureParameterValues){
            if(!Map.IsValid()||!Detail->TextureParameterValues.ContainsByPredicate([&](const auto& Entry){
                return Map.ParameterInfo==Entry.ParameterInfo&&Map.ParameterValue==Entry.ParameterValue;
            }))return false;
        }
        // A child can inherit its entire compiled permutation. In that case
        // its own FMaterialResource is null even though the parent is ready.
        const bool Skeletal=Detail->CheckMaterialUsage(MATUSAGE_SkeletalMesh);
#if WITH_EDITOR
        if(Trace)Detail->EnsureIsComplete();
#endif
        if(Trace){
            const auto* Local=Detail->GetMaterialResource(GMaxRHIShaderPlatform);
            UE_LOG(LogTideway,Display,TEXT("OMR face material %s local %d compiled %d skeletal %d shader %d used %d"),
                *Detail->GetName(),int(Local!=nullptr),int(Detail->IsComplete()),int(Skeletal),
                int(Local&&Local->HasValidGameThreadShaderMap()),int(Local&&Local->IsUsedWithSkeletalMesh()));
        }
        if(!Skeletal||!Detail->IsComplete())return false;
        Head->SetMaterial(Slot,Detail);
        if(Trace){
            float Strength=0.f,Tiling=0.f;
            Detail->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Micro Skin Normal Strength")),Strength);
            Detail->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Micro Skin Tiling")),Tiling);
            UE_LOG(LogTideway,Display,
                TEXT("OMR Mori skin slot %d material %s maps %d normal %.3f tiling %.1f"),Slot,
                *Detail->GetName(),Detail->TextureParameterValues.Num(),Strength,Tiling);
        }
        return Head->GetMaterial(Slot)==Detail;
    }
    return false;
}
// Keep the face, body and generated upper arm on the same material response.
// Reusing the assembled maps preserves pores and wrinkle masks as the actor moves.
UMaterialInstanceDynamic* TrainingSkin(USkeletalMeshComponent* Part,bool FacePart,bool Trace){
    if(!IsValid(Part))return nullptr;
    const FName Role=FacePart?FName(TEXT("MI_Mori_Portrait_VT")):FName(TEXT("MI_Body_Baked_VT"));
    auto* Prototype=ReadAsset<UMaterialInstance>(FacePart?
        TEXT("/Game/MetaHumans/Daigo/Face/Materials"):TEXT("/Game/MetaHumans/Daigo/Body/Materials"),
        FacePart?TEXT("MI_Tideway_Face_VT"):TEXT("MI_Tideway_Body_VT"));
    auto Decline=[&](const TCHAR* Why)->UMaterialInstanceDynamic*{
        if(Trace)UE_LOG(LogTideway,Display,TEXT("OMR skin fallback %s reason %s"),*Role.ToString(),Why);
        return nullptr;
    };
    if(!Prototype)return Decline(TEXT("prototype"));
    for(int32 Slot=0;Slot<Part->GetNumMaterials();++Slot){
        auto* Original=Cast<UMaterialInstance>(Part->GetMaterial(Slot));
        if(!Original||Original->GetFName()!=Role)continue;
        if(!Original->Parent||Original->Parent!=Prototype->Parent||Original->TextureParameterValues.IsEmpty()||
           Original->TextureParameterValues.Num()!=Prototype->TextureParameterValues.Num())return Decline(TEXT("parent or count"));
        for(const auto& Map:Original->TextureParameterValues){
            if(!Map.IsValid()||!Prototype->TextureParameterValues.ContainsByPredicate([&](const auto& Entry){
                return Map.ParameterInfo==Entry.ParameterInfo&&Map.ParameterValue==Entry.ParameterValue;
            }))return Decline(TEXT("texture identity"));
        }
        if(!Prototype->CheckMaterialUsage(MATUSAGE_SkeletalMesh))return Decline(TEXT("skeletal usage"));
#if WITH_EDITOR
        if(Trace)Prototype->EnsureIsComplete();
#endif
        float Value=0;
        if(!Prototype->IsComplete())return Decline(TEXT("shader still compiling"));
        if(!Prototype->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Roughness Global Multiply Post-Bake")),Value))
            return Decline(TEXT("no roughness parameter"));
        if(!FMath::IsNearlyEqual(Value,FacePart?.93f:.905f,.002f))return Decline(TEXT("unexpected roughness"));
        auto* Live=UMaterialInstanceDynamic::Create(Prototype,Part);
        if(!Live)return Decline(TEXT("dynamic material creation"));
        Part->SetMaterial(Slot,Live);
        if(Part->GetMaterial(Slot)!=Live)return Decline(TEXT("slot rejected material"));
        if(Trace)UE_LOG(LogTideway,Display,TEXT("OMR training skin %s slot %d maps %d roughness %.3f"),
            *Prototype->GetName(),Slot,Prototype->TextureParameterValues.Num(),Value);
        return Live;
    }
    return Decline(TEXT("slot name"));
}
#if !UE_BUILD_SHIPPING
void ReportSkin(USkeletalMeshComponent* Part,UMaterialInstanceDynamic* Live,const TCHAR* Name){
    if(!Part||!Live)return;
    float Rough=0.f;
    if(!Live->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Roughness Global Multiply Post-Bake")),Rough)){
        UE_LOG(LogTideway,Warning,TEXT("OMR wear %s unreadable scalar"),Name);
        return;
    }
    for(int32 Slot=0;Slot<Part->GetNumMaterials();++Slot){
        if(Part->GetMaterial(Slot)!=Live)continue;
        UE_LOG(LogTideway,Display,TEXT("OMR wear %s slot %d active %.4f"),Name,Slot,Rough);
        return;
    }
    UE_LOG(LogTideway,Warning,TEXT("OMR wear %s lost its material slot"),Name);
}
#endif
void Exertion(FRoundActorFace& Person,float Amount){
    const int32 Step=FMath::RoundToInt(FMath::Clamp(Amount,0.f,1.f)*48.f);
    if(Step==Person.WetStep)return;
    Person.WetStep=Step;
    const float Factor=float(Step)/48.f;
    static const FName Wet(TEXT("Roughness Global Multiply Post-Bake"));
    if(IsValid(Person.FaceSkin))Person.FaceSkin->SetScalarParameterValue(Wet,FMath::Lerp(.93f,.795f,Factor));
    if(IsValid(Person.BodySkin))Person.BodySkin->SetScalarParameterValue(Wet,FMath::Lerp(.905f,.736f,Factor));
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
    const bool Mori=Id==0&&MoriPortrait();
    if(Mori&&!FParse::Param(FCommandLine::Get(),TEXT("OMRBaseSkin"))){
        const bool Applied=MoriSkin(Component,Session.IsCheck);
        if(!Applied&&Session.IsCheck)UE_LOG(LogTideway,Display,TEXT("OMR Mori skin kept original bake"));
    }
    // The first animation update may create instances for expression curves.
    // Bind the verified portrait while its authored slot is still unambiguous.
    const bool Training=Mori&&!FParse::Param(FCommandLine::Get(),TEXT("OMRDry"));
    if(Training)Person.FaceSkin=TrainingSkin(Component,true,Session.IsCheck);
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
        const bool Lip=Mori&&Style==TEXT("Mustache_L_Stubble");
        const bool Jaw=Mori&&Style==TEXT("Beard_S_Stubble");
        if((HeroBrow||Lip||Jaw)&&Groom->GroomGroupsDesc.Num()==1&&Asset->GetHairGroupsRendering().Num()==1){
            const auto& Profile=Asset->GetHairGroupsRendering()[0].GeometrySettings;
            const float Width=Profile.HairWidth_Override?Profile.HairWidth:0.f;
            // Leave cheek stubble lighter than the short moustache.
            const float Target=Lip?.0285f:Jaw?.0178f:Mori?.022f:Id==0?.017f:.015f;
            if(Width<Target)Groom->SetHairWidth(Target);
            if((Lip||Jaw)&&Session.IsCheck)UE_LOG(LogTideway,Display,
                TEXT("OMR Mori %s source %.5f now %.5f forceCards %d"),
                *Style,Width,Groom->GroomGroupsDesc[0].HairWidth,int(Groom->bUseCards));
            if(HeroBrow&&Session.IsCheck)UE_LOG(LogTideway,Display,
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
                const bool Accent=Mori&&(Lip||Jaw||HeroBrow||Scalp);
                // Break up the dark silhouette with sparse, cool threads at the
                // temples. Leave Mori's brows dark against the lit forehead.
                const float Melanin=Accent?(Jaw?.91f:Scalp?.938f:.968f):Pigment[Id];
                const float Roughness=Accent?(Scalp?.425f:.553f):(Scalp?.445f:.485f);
                const float White=Accent?(Jaw?.046f:Scalp?.029f:Lip?.008f:0.f):Silver[Id];
                Dye->SetScalarParameterValue(TEXT("hairMelanin"),Melanin);
                Dye->SetScalarParameterValue(TEXT("HairRoughness"),Roughness);
                Dye->SetScalarParameterValue(TEXT("hairRedness"),Id==5?.17f:.055f);
                Dye->SetScalarParameterValue(TEXT("WhiteAmount"),White);
                Dye->SetScalarParameterValue(TEXT("MelaninVariationFine"),Accent&&Scalp?.119f:.064f);
                Dye->SetScalarParameterValue(TEXT("MelaninVariationRough"),Accent&&Scalp?.108f:.083f);
                if((Jaw||Lip)&&Wanted==Brows){
                    Dye->SetScalarParameterValue(TEXT("OpacityNear"),.98f);
                    Dye->SetScalarParameterValue(TEXT("OpacityFar"),.54f);
                    Dye->SetScalarParameterValue(TEXT("RootFade"),.53f);
                }
                if(Accent&&Wanted==Fibers){
                    Dye->SetScalarParameterValue(TEXT("SpecFront"),Scalp?.435f:.39f);
                    Dye->SetScalarParameterValue(TEXT("RoughnessVariation"),.16f);
                    Dye->SetScalarParameterValue(TEXT("Spec0"),Scalp?.424f:.34f);
                    Dye->SetScalarParameterValue(TEXT("Spec1"),Scalp?.545f:.52f);
                }
#if !UE_BUILD_SHIPPING
                if(Accent&&Session.IsCheck&&(Wanted==Fibers||Wanted==Brows)){
                    float Gloss=-1.f,Grey=-1.f;
                    Dye->GetScalarParameterValue(FMaterialParameterInfo(TEXT("HairRoughness")),Gloss);
                    Dye->GetScalarParameterValue(FMaterialParameterInfo(TEXT("WhiteAmount")),Grey);
                    UE_LOG(LogTideway,Display,TEXT("OMR fibre %s slot %d rough %.3f silver %.3f"),
                        *Style,Slot,Gloss,Grey);
                }
#endif
                Use=Dye;
            }
            Groom->SetMaterial(Slot,Use);
        }
        Person.Hair.Add(Groom);
    }
    if(Id==0)InstallMoriLocks(Session,Component,Mori);
    Session.Story.faces[Id].external=true;
    InstallRingArms(Session,Id,Name);
    if(Training)Person.BodySkin=TrainingSkin(Person.Arms,false,Session.IsCheck);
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
        if(i==0&&(Person.FaceSkin||Person.BodySkin)){
            const bool Boxing=Scene==Page::Ring||Scene==Page::Break||Scene==Page::Verdict;
            float Work=Boxing?.18f+.56f*clamp(Story.bout.actionTime/45.f)+.26f*Pose.fatigue:
                Scene==Page::Lesson?.4f:Scene==Page::District?.1f:Scene==Page::Walkout?.18f:0.f;
            // He has already opened the shutters and warmed up. The flashback
            // takes place after several rounds, so it has the strongest sheen.
            if(Scene==Page::Opening)Work=Story.story==2?.94f:.81f;
            Exertion(Person,Work);
#if !UE_BUILD_SHIPPING
            if(IsCheck&&(Frames==48||Frames==390||Frames%300==0)){
                ReportSkin(Person.Mesh,Person.FaceSkin,TEXT("face"));
                ReportSkin(Person.Arms,Person.BodySkin,TEXT("body"));
            }
#endif
        }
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
            X.LookDown=.004f;
            if(i==0&&Scene==Page::Opening){
                // Stay with the wrap until the final pull eases, then look up
                // before the cut. The memory of Ren has its own eyeline.
                const bool WatchingWrap=Story.story==0&&Pose.move==Move::Intro;
                const float Phase=clamp(Story.sceneAge()/Story.shotDuration());
                X.LookDown=WatchingWrap?.17f+.43f*(1.f-smooth(clamp((Phase-.61f)/.33f))):.17f;
            }
            X.Side=.035f*FMath::Sin(Time*1.23f);
            // Lift the resting lids for dialogue. Impacts, exertion and blinks
            // override this expression before the DNA solve on the animation task.
            static const bool NeutralShelf=FParse::Param(FCommandLine::Get(),TEXT("OMRNeutralShelf"));
            // Ease back to the shared silhouette before the next face LOD.
            X.MoriContour=i==0&&Tier==0&&MoriPortrait()?1.f-smooth(clamp((Distance-3.35f)/1.25f)):0.f;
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
                if(i==0&&MoriPortrait()){
                    // Slight furrow over the wraps, then raise the inner brow to listen.
                    // The existing blink and impact masks still close the eyes fully.
                    X.UpperLid=(Talking?.245f:.20f)*Open;
                    X.Widen=(Talking?.085f:.065f)*Open;
                    X.InnerBrow=(Talking?.145f:.085f)*Open;
                    X.Alert=FMath::Lerp(.036f,Scene==Page::Opening?.10f:.029f,Open);
                }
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
