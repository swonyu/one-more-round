#include "RoundSession.h"
#include "RoundHost.h"
#include "MaterialAddress.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/TextureCube.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "ProceduralMeshComponent.h"
#include "RenderUtils.h"

namespace {
FVector Axes(siraj::V P){return FVector(P.y,P.x,P.z);}
FVector Point(siraj::V P){return Axes(P)*100.;}
uint8 Byte(float C){return uint8(FMath::Clamp(C*255.f+.5f,0.f,255.f));}
FColor Pigment(siraj::Color C){return FColor(Byte(C.r),Byte(C.g),Byte(C.b),255);}
void CVar(const TCHAR* Key,int32 Value){
    if(auto* Option=IConsoleManager::Get().FindConsoleVariable(Key))
        if(!(Option->GetFlags()&ECVF_ReadOnly))Option->Set(Value,ECVF_SetByCode);
}
int32 ReadCVar(const TCHAR* Key){
    auto* Option=IConsoleManager::Get().FindConsoleVariable(Key);
    return Option?Option->GetInt():-1;
}
template<typename T> T* Attach(AActor* Owner){
    T* New=NewObject<T>(Owner);
    New->SetMobility(EComponentMobility::Movable);
    if(Owner->GetRootComponent())New->SetupAttachment(Owner->GetRootComponent());
    else Owner->SetRootComponent(New);
    Owner->AddInstanceComponent(New);
    New->RegisterComponent();return New;
}
void Transfer(UProceduralMeshComponent* Dest,const siraj::Mesh& Data,TArray<int32>& Map,UProceduralMeshComponent* Sky=nullptr){
    if(Sky&&Sky->GetNumSections())Sky->ClearAllMeshSections();
    if(Data.idx.empty()){if(Dest->GetNumSections())Dest->ClearAllMeshSections();return;}
    FProcMeshSection Pieces[3];
    // A shared vertex may be referenced by triangles in both material sections.
    Map.SetNumUninitialized(int(Data.v.size())*2,EAllowShrinking::No);
    FMemory::Memset(Map.GetData(),0xff,Map.Num()*sizeof(int32));
    auto& Main=Pieces[0];auto& Skin=Pieces[1];
    Main.ProcVertexBuffer.Reserve(int(Data.v.size())*7/8);Main.ProcIndexBuffer.Reserve(int(Data.idx.size())*7/8);
    Skin.ProcVertexBuffer.Reserve(int(Data.v.size())/9);Skin.ProcIndexBuffer.Reserve(int(Data.idx.size())/9);
    for(int i=0;i<int(Data.idx.size());i+=3){
        const uint32* Idx=&Data.idx[i];
        const auto& First=Data.v[Idx[0]];
        bool IsSkin=First.ink.surface==siraj::Surface::Face||First.ink.surface==siraj::Surface::Skin;
        // The inward sky sphere belongs to its own non-shadowing component.
        // Keep the city bounds tight for virtual shadows and ray traversal.
        const bool Above=Sky&&First.ink.surface==siraj::Surface::Light&&siraj::len2(First.p)>240.f*240.f;
        FProcMeshSection& Piece=Pieces[Above?2:IsSkin?1:0];
        // Analytic vertex normals keep curves smooth while each triangle
        // gets one projection direction on unwrapped architectural faces.
        const siraj::V Axis=First.n+Data.v[Idx[1]].n+Data.v[Idx[2]].n;
        for(int j=0;j<3;++j){
            const uint32 Key=Idx[j];
            int32& Index=Map[2*int32(Key)+int32(IsSkin)];
            if(Index<0){
                const auto& V=Data.v[Key];
                auto Tag=siraj::address(V,Axis);
                const FVector Pos=Point(V.p);
                FProcMeshVertex Vertex{};
                Vertex.Position=Pos;
                Vertex.Normal=Axes(V.n);
                Vertex.Tangent=FProcMeshTangent(Axes(siraj::uvTangent(V.n)),true);
                Vertex.UV0=FVector2D(Tag.u,Tag.v);
                Vertex.UV1=FVector2D(Tag.layer,Tag.gloss);
                Vertex.UV2=FVector2D(Tag.emission,Tag.kind);
                Vertex.UV3=FVector2D::ZeroVector;
                Vertex.Color=Pigment(V.ink.color);
                Piece.SectionLocalBox+=Pos;
                Index=Piece.ProcVertexBuffer.Add(Vertex);
            }
            Piece.ProcIndexBuffer.Add(uint32(Index));
        }
    }
    if(Sky&&Pieces[2].ProcIndexBuffer.Num()){
        Pieces[2].bEnableCollision=false;Pieces[2].bSectionVisible=true;
        Sky->SetProcMeshSection(0,Pieces[2]);
    }
    for(int i=0;i<2;++i){
        if(Pieces[i].ProcIndexBuffer.Num()){
            Pieces[i].bEnableCollision=false;Pieces[i].bSectionVisible=true;
            Dest->SetProcMeshSection(i,Pieces[i]);
        }else if(Dest->GetNumSections()>i)Dest->ClearMeshSection(i);
    }
}
}
void FRoundSession::SpawnSet(){
    UWorld* World=PC->GetWorld();
    Set=World->SpawnActor<AActor>();
    Attach<USceneComponent>(Set);
    Lens=World->SpawnActor<ACameraActor>();
    Lens->SetActorLocationAndRotation(FVector(-340,0,201),FRotator(-12,0,0));
    UCameraComponent* Cam=Lens->GetCameraComponent();
    Cam->bConstrainAspectRatio=false;
    Cam->PostProcessBlendWeight=1;
    auto& PP=Cam->PostProcessSettings;
    PP.bOverride_AutoExposureMethod=true;PP.AutoExposureMethod=AEM_Manual;
    PP.bOverride_AutoExposureApplyPhysicalCameraExposure=true;PP.AutoExposureApplyPhysicalCameraExposure=false;
    PP.bOverride_AutoExposureBias=true;PP.AutoExposureBias=-1.1f;
    PP.bOverride_BloomIntensity=true;PP.BloomIntensity=.29f;
    PP.bOverride_BloomThreshold=true;PP.BloomThreshold=1;
    PP.bOverride_VignetteIntensity=true;PP.VignetteIntensity=.28f;
    PP.bOverride_FilmGrainIntensity=true;PP.FilmGrainIntensity=.14f;
    PP.bOverride_MotionBlurAmount=true;PP.MotionBlurAmount=0;
    PP.bOverride_ColorSaturation=true;PP.ColorSaturation=FVector4(1,.985f,.985f,.945f);
    PP.bOverride_ColorContrast=true;PP.ColorContrast=FVector4(1,1,1,1.06);
    PP.bOverride_AmbientOcclusionIntensity=true;PP.AmbientOcclusionIntensity=.98f;
    PP.bOverride_AmbientOcclusionRadius=true;PP.AmbientOcclusionRadius=43;
    PP.bOverride_LensFlareIntensity=true;PP.LensFlareIntensity=0;
    PP.bOverride_DepthOfFieldFstop=true;PP.DepthOfFieldFstop=2.55f;
    PP.bOverride_DepthOfFieldFocalDistance=true;PP.DepthOfFieldFocalDistance=0;
    PP.bOverride_DepthOfFieldSensorWidth=true;PP.DepthOfFieldSensorWidth=35;
    Haze=Attach<UExponentialHeightFogComponent>(Set);
    Haze->SetFogDensity(.018f);Haze->SetFogHeightFalloff(.45f);Haze->SetStartDistance(240);
    Haze->SetFogMaxOpacity(.72f);Haze->SetFogInscatteringColor(FLinearColor(.137f,.182f,.221f));
    Haze->SetVolumetricFogDistance(3800);
    Ground.Reset(LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_Tideway.M_Tideway")));
    Dermis.Reset(LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_Fighter.M_Fighter")));
    if(!Ground.IsValid()||!Dermis.IsValid())UE_LOG(LogTideway,Fatal,TEXT("The two Tideway materials are required"));
    auto Setup=[this](){
        auto* Mesh=Attach<UProceduralMeshComponent>(Set);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->bUseAsyncCooking=false;
        Mesh->SetMaterial(0,Ground.Get());Mesh->SetMaterial(1,Dermis.Get());
        Mesh->SetCastShadow(true);
        Mesh->SetReceivesDecals(false);
        return Mesh;
    };
    Stage=Setup();People=Setup();Horizon=Setup();
    Horizon->SetCastShadow(false);
    Horizon->SetVisibleInRayTracing(false);
    Horizon->SetAffectDynamicIndirectLighting(false);
}
void FRoundSession::Lights(){
    for(auto* L:Lamps)if(IsValid(L))L->DestroyComponent();
    Lamps.Reset();
    if(IsValid(BayLight))BayLight->DestroyComponent();
    BayLight=nullptr;
    Horizon->SetMaterial(0,Ground.Get());
    if(!Story.worldLive)return;
    using namespace siraj;
    bool Gym=Story.hall.venue==Venue::Gym;
    bool Roof=Story.hall.venue==Venue::Rooftop;
    bool Arena=Story.hall.venue==Venue::Arena;
    auto Key=[this](V From,Color Color0,float Strength,bool Shadow,float Size){
        auto* Light=Attach<UDirectionalLightComponent>(Set);
        Light->SetWorldRotation(Axes(-From).Rotation());
        Light->SetIntensity(Strength);
        Light->SetLightColor(FLinearColor::FromSRGBColor(Pigment(Color0)));
        Light->SetLightSourceAngle(Size);
        Light->SetCastShadows(Shadow);
        Light->SetAtmosphereSunLight(false);
        Lamps.Add(Light);
    };
    auto Bulb=[this](V Location,Color Tint,float Radius,float Strength,bool Shadows,float Size){
        auto* Light=Attach<UPointLightComponent>(Set);
        Light->SetWorldLocation(Point(Location));
        Light->SetUseInverseSquaredFalloff(true);
        Light->SetIntensityUnits(ELightUnits::Candelas);
        Light->SetIntensity(Strength);
        Light->SetLightColor(FLinearColor::FromSRGBColor(Pigment(Tint)));
        Light->SetAttenuationRadius(Radius*100.f);Light->SetSourceRadius(Size);
        Light->SetSoftSourceRadius(Size*.7f);Light->SetCastShadows(Shadows);
        if(Shadows)Light->SetShadowBias(.25f);
        Lamps.Add(Light);
    };
    if(Story.outside){
        const bool Evening=Story.street.late;
        // Keep sun, sky and its specular reflections together. The horizon
        // mesh is only a carrier, so its image has no positional parallax.
        auto* Cube=LoadObject<UTextureCube>(nullptr,Evening?
            TEXT("/Game/Materials/QwantaniSunset.QwantaniSunset"):
            TEXT("/Game/Materials/QwantaniMorning.QwantaniMorning"));
        auto* Sky=LoadObject<UMaterialInterface>(nullptr,Evening?
            TEXT("/Game/Materials/M_HarborSunset.M_HarborSunset"):
            TEXT("/Game/Materials/M_HarborMorning.M_HarborMorning"));
        bool bEnvironment=false;
        if(Cube&&Sky){
            auto* Dynamic=UMaterialInstanceDynamic::Create(Sky,Horizon);
            if(Dynamic){
                float Yaw=Evening?57.f:74.f;
                if(IsCheck)FParse::Value(FCommandLine::Get(),TEXT("OMRBayYaw="),Yaw);
                Dynamic->SetScalarParameterValue(TEXT("Heading"),FMath::DegreesToRadians(Yaw));
                Horizon->SetMaterial(0,Dynamic);
                if(Story.prefs.quality>0){
                    BayLight=NewObject<USkyLightComponent>(Set);
                    BayLight->SetMobility(EComponentMobility::Movable);
                    BayLight->SetupAttachment(Set->GetRootComponent());
                    Set->AddInstanceComponent(BayLight);
                    BayLight->SourceType=SLS_SpecifiedCubemap;
                    BayLight->SetCubemap(Cube);
                    BayLight->SetSourceCubemapAngle(FMath::Fmod(720.f-Yaw,360.f));
                    BayLight->SetLowerHemisphereColor(FLinearColor(.062f,.052f,.045f));
                    BayLight->SetIntensity(Evening?.38f:1.14f);
                    BayLight->SetCastShadows(false);
                    BayLight->RegisterComponent();
                    bEnvironment=true;
                }
                if(IsCheck)UE_LOG(LogTideway,Display,TEXT("OMR harbor sky %s yaw %.3f reflections %d"),
                    *Cube->GetName(),Yaw,int(bEnvironment));
            }
        }
        if(Evening)Key({-.62f,.41f,.27f},rgb(0xff9964),4.35f,true,2.2f);
        else Key({-.81f,.23f,.59f},rgb(0xffd199),10.3f,true,1.48f);
        Key({.53f,-.21f,.85f},rgb(0xb5d6fe),(Evening?1.25f:3.9f)*(bEnvironment?.44f:1.f),false,9.f);
        Key({-.41f,.47f,-.49f},rgb(0xf9c6a9),(Evening?.48f:1.41f)*(bEnvironment?.65f:1.f),false,9.f);
        Key({-.2f,.7f,.44f},rgb(0xc7dbf4),(Evening?.9f:2.35f)*(bEnvironment?.39f:1.f),false,11.f);
        for(const auto& Lamp:Story.hall.lights)
            Bulb(Lamp.p,Lamp.color,Lamp.radius,Lamp.power*(Evening?26.f:9.f),false,14.f);
        Haze->SetFogDensity(Evening?.026f:.024f);
        Haze->SetFogInscatteringColor(Evening?FLinearColor(.65f,.24f,.14f):FLinearColor(.52f,.61f,.68f));
        Haze->SetVolumetricFog(Story.prefs.quality>=2);
        Lens->GetCameraComponent()->PostProcessSettings.AutoExposureBias=Evening?-.32f:-.12f;
        return;
    }
    if(Gym)Key({-.73f,.57f,.39f},rgb(0xffce9f),8.55f,true,2.1f);
    else if(Roof)Key({-.51f,.69f,.51f},rgb(0xff9f69),5.8f,true,2.5f);
    else Key({.42f,-.3f,.81f},rgb(0xb4c8ef),2.12f,true,4.1f);
    Key({.38f,-.45f,.75f},rgb(0xc1d9ec),Gym?.81f:.75f,false,9.5f);
    Key({-.29f,.53f,-.52f},rgb(0xafc7d7),Gym?.28f:.24f,false,8.f);
    int lit=0;
    for(auto& Lamp:Story.hall.lights){
        bool shadow=lit<(Story.prefs.quality>=2?3:1)&&Lamp.power>=2.45f&&Lamp.radius>=5.6f;
        Bulb(Lamp.p,Lamp.color,Lamp.radius,Lamp.power*(Arena?28.f:14.f),shadow,12.f);
        if(shadow)++lit;
    }
    if(Gym){
        if(Story.hall.lastMorning==2){
            // Sunlight hits the shoes. Bounce some of it off the locker shelf
            // to catch the name engraved in the dark face of the belt.
            Bulb({4.055f,-7.57f,1.695f},rgb(0xffdea8),1.37f,1.85f,false,18);
        }
        Bulb({-3.1f,-4.16f,3.36f},rgb(0xffdea4),7.6f,51,true,42);
        Bulb({.42f,2.82f,4.18f},rgb(0xa7c5da),10.2f,79,false,72);
        Bulb({-4.05f,-3.46f,3.19f},rgb(0xb9dcf1),7.6f,30,false,66);
        Bulb({.72f,-7.34f,2.48f},rgb(0xffefdf),4.62f,22,false,55);
    }else if(!Roof){
        Bulb({-.8f,-.99f,4.17f},rgb(0xffe3cb),7.85f,42.f,Story.prefs.quality>0,27);
    }
    Haze->SetFogDensity(Gym?.022f:Roof?.027f:.014f);
    Haze->SetFogInscatteringColor(Roof?FLinearColor(.58f,.265f,.266f):Gym?FLinearColor(.27f,.221f,.165f):FLinearColor(.067f,.11f,.16f));
    Haze->SetVolumetricFog(Story.prefs.quality>=2);
    Lens->GetCameraComponent()->PostProcessSettings.AutoExposureBias=Gym?-1.34f:Roof?-1.30f:Arena?-1.73f:-1.45f;
}
void FRoundSession::Quality(){
    if(Full!=Story.prefs.fullscreen){
        if(!IsCheck&&GEngine&&GEngine->GetGameUserSettings()&&(!GIsEditor||Full>=0)){
            auto* Prefs=GEngine->GetGameUserSettings();
            if(Story.prefs.fullscreen){
                Prefs->SetFullscreenMode(EWindowMode::WindowedFullscreen);
            }else if(Full==1)Prefs->SetFullscreenMode(EWindowMode::Windowed);
            if(Full!=-1||Story.prefs.fullscreen)Prefs->ApplyResolutionSettings(false);
        }
        Full=Story.prefs.fullscreen;
    }
    int Q=Story.prefs.quality;
    if(LastQuality==Q)return;
    bool RT=Q==3&&Story.hasHardwareRT;
    CVar(TEXT("r.Lumen.HardwareRayTracing"),RT?1:0);
    CVar(TEXT("r.Lumen.HardwareRayTracing.LightingMode"),RT?2:0);
    CVar(TEXT("r.RayTracing.Geometry.ProceduralMeshes"),RT?1:0);
    CVar(TEXT("r.Lumen.Reflections.Allow"),RT?1:0);
    CVar(TEXT("r.Lumen.DiffuseIndirect.Allow"),RT?1:0);
    CVar(TEXT("r.ShadowQuality"),Q==0?2:Q==1?3:5);
    CVar(TEXT("r.VolumetricFog"),Q>=2?1:0);
    CVar(TEXT("r.ScreenPercentage"),Q==0?64:Q==1?78:100);
    CVar(TEXT("r.HairStrands.Visibility.MSAA.SamplePerPixel"),Q>=2?4:2);
    CVar(TEXT("r.HairStrands.Visibility.Compute.SamplePerPixel"),Q>=2?4:1);
    CVar(TEXT("r.DepthOfFieldQuality"),Q>0?2:0);
    CVar(TEXT("r.BloomQuality"),Q>1?5:3);
    // Reviews use fixed game time. Throttle the offscreen renderer without
    // forcing the shipping player to inherit the capture frame limit.
    CVar(TEXT("t.MaxFPS"),IsCheck?28:120);
    auto& PP=Lens->GetCameraComponent()->PostProcessSettings;
    PP.bOverride_DynamicGlobalIlluminationMethod=true;
    PP.DynamicGlobalIlluminationMethod=RT?EDynamicGlobalIlluminationMethod::Lumen:EDynamicGlobalIlluminationMethod::None;
    PP.bOverride_ReflectionMethod=true;
    PP.ReflectionMethod=RT?EReflectionMethod::Lumen:EReflectionMethod::ScreenSpace;
    Story.rayTracingLive=RT&&IsRayTracingEnabled()&&ReadCVar(TEXT("r.Lumen.HardwareRayTracing"))==1;
    UE_LOG(LogTideway,Display,TEXT("OMR renderer %d hw %d LumenGI %d LumenReflections %d ProcMeshRT %d"),Q,int(Story.rayTracingLive),ReadCVar(TEXT("r.Lumen.DiffuseIndirect.Allow")),ReadCVar(TEXT("r.Lumen.Reflections.Allow")),ReadCVar(TEXT("r.RayTracing.Geometry.ProceduralMeshes")));
    LastQuality=Q;
    if(Story.worldLive&&Story.worldVersion==Version)Lights();
}
void FRoundSession::RenderSet(){
    using namespace siraj;
    if(Version!=Story.worldVersion){
        Version=Story.worldVersion;
        Transfer(Stage,Story.hall.fixed,Strip,Horizon);
        // Custom primitive slot zero selects the street weather. Moving
        // vehicle contact patches in People share the road's surface response.
        const float Exposure = Story.outside ? 1.f : 0.f;
        Stage->SetCustomPrimitiveDataFloat(0,Exposure);
        People->SetCustomPrimitiveDataFloat(0,Exposure);
        if(!Story.worldLive)People->ClearAllMeshSections();
        Lights();
        UE_LOG(LogTideway,Display,TEXT("OMR world %d venue %d fixed %d triangles lamps %d"),Version,int(Story.hall.venue),int(Story.hall.fixed.idx.size()/3),Lamps.Num());
    }
    if(!Story.worldLive)return;
#if !UE_BUILD_SHIPPING
    const double TransferStart=Cost?FPlatformTime::Seconds():0.;
#endif
    Transfer(People,Story.motion,Strip);
#if !UE_BUILD_SHIPPING
    if(Cost)Cost->Transfer=1000.*(FPlatformTime::Seconds()-TransferStart);
#endif
    auto& V0=Story.camera;
    auto* Cam=Lens->GetCameraComponent();
    Lens->SetActorLocationAndRotation(Point(V0.eye),Axes(V0.target-V0.eye).Rotation());
    Cam->SetFieldOfView(FMath::RadiansToDegrees(2.f*FMath::Atan(FMath::Tan(FMath::DegreesToRadians(.5f*V0.fov))*Story.aspect)));
    const auto Page0=Story.scenePage();
    const bool Close=Page0==Page::Visit||Page0==Page::Opening||Page0==Page::Epilogue||Page0==Page::AfterBell||Page0==Page::Morning||Page0==Page::Walkout||Page0==Page::Verdict;
    auto& PP=Cam->PostProcessSettings;
    const bool Boxing=Page0==Page::Ring||Page0==Page::Break||Page0==Page::Lesson||Page0==Page::ClassSelect;
    PP.DepthOfFieldFocalDistance=Close||Boxing?float(Point(V0.target-V0.eye).Size()):0;
    PP.DepthOfFieldFstop=Boxing?1.23f:Page0==Page::Opening?2.4f:2.1f;
    PP.DepthOfFieldSensorWidth=Boxing?56.f:38.f;
}
