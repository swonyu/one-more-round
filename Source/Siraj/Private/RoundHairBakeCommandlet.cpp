#include "RoundHairBakeCommandlet.h"

#if WITH_EDITOR && WITH_EDITORONLY_DATA
#include "MoriLocks.h"
#include "AssetCompilingManager.h"
#include "Engine/SkeletalMesh.h"
#include "GroomAsset.h"
#include "GroomBindingAsset.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace {
DEFINE_LOG_CATEGORY_STATIC(LogMoriLocks,Log,All);

const FString Root=TEXT("/Game/MetaHumans/Daigo/Grooms");
const FString GroomName=TEXT("Hair_Mori_Locks");
const FString BindName=GroomName+TEXT("_Binding");

template<class T> T* LoadFromGrooms(const FString& Name)
{
    const FString Path=(Root/Name)+TEXT(".")+Name;
    return LoadObject<T>(nullptr,*Path);
}

template<class T> T* NewAsset(const FString& Name)
{
    auto* Package=CreatePackage(*(Root/Name));
    if(!Package) return nullptr;
    return NewObject<T>(Package,FName(*Name),RF_Public|RF_Standalone|RF_Transactional);
}

bool SaveAsset(UObject* Object)
{
    UPackage* Package=Object->GetOutermost();
    const FString File=FPackageName::LongPackageNameToFilename(Package->GetName(),FPackageName::GetAssetPackageExtension());
    FSavePackageArgs Options;
    Options.TopLevelFlags=RF_Public|RF_Standalone;
    return UPackage::SavePackage(Package,Object,*File,Options);
}

bool TraceFace(USkeletalMesh* Face,morilocks::Scalp& Scalp)
{
    const auto* Model=Face->GetImportedModel();
    if(!Model||Model->LODModels.Num()<3) return false;
    const auto& Lod=Model->LODModels[0];
    TArray<morilocks::Vec> Points;
    Points.SetNumZeroed(Lod.NumVertices);
    for(const auto& Section:Lod.Sections) {
        for(int32 I=0;I<Section.SoftVertices.Num();++I) {
            const auto& P=Section.SoftVertices[I].Position;
            const int32 Index=int32(Section.BaseVertexIndex)+I;
            if(!Points.IsValidIndex(Index)) return false;
            Points[Index]={P.X,P.Y,P.Z};
        }
    }
    const auto& Ids=Lod.IndexBuffer;
    for(int32 I=0;I+2<Ids.Num();I+=3) {
        if(!Points.IsValidIndex(Ids[I])||!Points.IsValidIndex(Ids[I+1])||!Points.IsValidIndex(Ids[I+2])) return false;
        const auto A=Points[Ids[I]],B=Points[Ids[I+1]],C=Points[Ids[I+2]];
        // The comb never crosses the mouth or chin. Exclude those triangles
        // and internal oral geometry from the scalp ray tests.
        if(A.z<169&&B.z<169&&C.z<169 && A.y>7&&B.y>7&&C.y>7) continue;
        if(A.z<162&&B.z<162&&C.z<162 && A.y>0&&B.y>0&&C.y>0) continue;
        Scalp.add(A,B,C);
    }
    // Reject a different scale, orientation or an unassembled head.
    const float Top=Scalp.trace({0,0,1}),Rear=Scalp.trace({0,-1,0});
    UE_LOG(LogMoriLocks,Display,TEXT("Daigo scalp crown %.3f cm rear %.3f cm"),Top,Rear);
    return Top>9.f&&Top<12.f&&Rear>7.f&&Rear<11.f;
}

bool Sculpt(USkeletalMesh* Face,FHairDescription& Data)
{
    morilocks::Scalp Scalp;
    if(!TraceFace(Face,Scalp)) return false;
    int32 Count=0;
    for(const auto& Bundle:morilocks::comb()) Count+=Bundle.fibers;
    Data.StrandAttributes().RegisterAttribute<int32>(HairAttribute::Strand::GroupID);
    Data.StrandAttributes().RegisterAttribute<int32>(HairAttribute::Strand::ClumpID);
    Data.VertexAttributes().RegisterAttribute<float>(HairAttribute::Vertex::Width);
    Data.InitializeStrands(Count);
    Data.InitializeVertices(Count*morilocks::Strand::Count);

    auto Groups=Data.StrandAttributes().GetAttributesRef<int32>(HairAttribute::Strand::GroupID);
    auto Clumps=Data.StrandAttributes().GetAttributesRef<int32>(HairAttribute::Strand::ClumpID);
    auto Counts=Data.StrandAttributes().GetAttributesRef<int32>(HairAttribute::Strand::VertexCount);
    auto Position=Data.VertexAttributes().GetAttributesRef<FVector3f>(HairAttribute::Vertex::Position);
    auto Width=Data.VertexAttributes().GetAttributesRef<float>(HairAttribute::Vertex::Width);
    int32 Curve=0,Point=0,Silver=0;
    bool bValid=true;
    morilocks::style(Scalp,[&](const morilocks::Strand& Strand) {
        const FStrandID S(Curve++);
        Groups[S]=Strand.group;
        Clumps[S]=Strand.bundle;
        Counts[S]=morilocks::Strand::Count;
        Silver+=Strand.group;
        for(int32 I=0;I<morilocks::Strand::Count;++I) {
            const auto P=Strand.xyz[I];
            const FVertexID V(Point++);
            Position[V]=FVector3f(P.x,P.y,P.z);
            Width[V]=Strand.width[I];
            bValid=bValid && FMath::IsFinite(P.x) && FMath::IsFinite(P.y) && FMath::IsFinite(P.z)
                && FMath::Abs(P.x)<14.f && P.y>-12.f && P.y<20.f && P.z>154.f && P.z<189.f
                && (I==0 || morilocks::length(P-Strand.xyz[I-1])>.001f);
        }
    });
    UE_LOG(LogMoriLocks,Display,TEXT("Combed %d strands with %d silver accents and %d vertices, %d missed surface samples"),Curve,Silver,Point,Scalp.misses);
    return bValid&&Scalp.misses==0&&Silver>40&&Curve==Count&&Point==Data.GetNumVertices()&&Data.IsValid();
}

void Configure(UGroomAsset* Groom,UMaterialInterface* Fiber)
{
    Groom->SetNumGroup(2);
    auto& Materials=Groom->GetHairGroupsMaterials();
    Materials.SetNum(2);
    for(int32 Group=0;Group<2;++Group) {
        auto& Slot=Materials[Group];
        Slot.SlotName=Group==0?FName(TEXT("MoriInk")):FName(TEXT("MoriSilver"));
        Slot.Material=Fiber;
        auto& Render=Groom->GetHairGroupsRendering()[Group];
        Render.MaterialSlotName=Slot.SlotName;
        // Vertex widths already include the individual root-to-tip taper.
        Render.GeometrySettings.HairWidth_Override=false;
        Render.GeometrySettings.HairRootScale=1.f;
        Render.GeometrySettings.HairTipScale=1.f;
        auto& Interp=Groom->GetHairGroupsInterpolation()[Group].InterpolationSettings;
        Interp.GuideType=EGroomGuideType::Generated;
        Interp.HairToGuideDensity=Group==0?.036f:.18f;
        auto& Levels=Groom->GetHairGroupsLOD()[Group].LODs;
        Levels.SetNum(3);
        for(int32 Level=0;Level<3;++Level) {
            auto& L=Levels[Level];
            L.GeometryType=EGroomGeometryType::Strands;
            L.BindingType=EGroomBindingType::Skinning;
            L.Simulation=EGroomOverrideType::Disable;
            L.GlobalInterpolation=EGroomOverrideType::Disable;
            L.ScreenSize=Level==0?1.f:Level==1?.24f:.09f;
            L.CurveDecimation=Level==0?1.f:Level==1?.57f:.27f;
            L.VertexDecimation=Level==0?1.f:Level==1?.75f:.48f;
            L.AngularThreshold=Level==0?1.f:Level==1?9.f:17.f;
            L.ThicknessScale=1.f;
        }
    }
}

bool Verify(USkeletalMesh* Face,UGroomAsset* Groom,UGroomBindingAsset* Binding)
{
    if(!Groom||!Binding) return false;
    FAssetCompilingManager::Get().FinishCompilationForObjects({Groom,Binding});
    if(Binding->GetGroom()!=Groom||Binding->GetTargetSkeletalMesh()!=Face||
       !Binding->IsValid() || !UGroomBindingAsset::IsCompatible(Face,Binding,true) ||
       !UGroomBindingAsset::IsCompatible(Groom,Binding,true) ||
       !UGroomBindingAsset::IsBindingAssetValid(Binding,false,true)) return false;
    if(Groom->GetNumHairGroups()!=2||Groom->GetHairGroupsMaterials().Num()!=2||
       Groom->GetHairGroupsLOD().Num()!=2||Binding->GetGroupInfos().Num()!=2) return false;
    int32 Roots=0;
    for(int32 I=0;I<2;++I) {
        const auto& Info=Binding->GetGroupInfos()[I];
        const auto& Slot=Groom->GetHairGroupsMaterials()[I];
        UE_LOG(LogMoriLocks,Display,TEXT("Group %s, %d roots on %d mesh LODs, %d guides"),*Slot.SlotName.ToString(),Info.RenRootCount,Info.RenLODCount,Info.SimRootCount);
        if(!Slot.Material||Info.RenRootCount<40||Info.RenLODCount<3||Info.SimLODCount<3||
           Info.SimRootCount<1||Groom->GetHairGroupsLOD()[I].LODs.Num()!=3) return false;
        Roots+=Info.RenRootCount;
    }
    int32 Expected=0;
    for(const auto& Bundle:morilocks::comb()) Expected+=Bundle.fibers;
    return Roots==Expected;
}

bool Bake(bool bVerify,bool bPreview)
{
    auto* Face=LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/MetaHumans/Daigo/Face/SKM_Daigo_FaceMesh.SKM_Daigo_FaceMesh"));
    if(!Face) return false;
    FAssetCompilingManager::Get().FinishCompilationForObjects({Face});
    if(bVerify) {
        auto* Groom=LoadFromGrooms<UGroomAsset>(GroomName);
        auto* Binding=LoadFromGrooms<UGroomBindingAsset>(BindName);
        return Verify(Face,Groom,Binding);
    }
    if(!bPreview&&(FPackageName::DoesPackageExist(Root/GroomName)||FPackageName::DoesPackageExist(Root/BindName))) {
        UE_LOG(LogMoriLocks,Error,TEXT("Mori lock assets already present, leaving both unchanged"));
        return false;
    }
    FHairDescription Data;
    if(!Sculpt(Face,Data)) return false;
    if(bPreview) return true;
    auto* Fiber=LoadFromGrooms<UMaterialInterface>(TEXT("MI_WI_Hair_S_Messy_Hair"));
    auto* Groom=NewAsset<UGroomAsset>(GroomName);
    if(!Fiber||!Groom) return false;
    Configure(Groom,Fiber);
    Groom->CommitHairDescription(MoveTemp(Data),EHairDescriptionType::Source);
    if(!Groom->CacheDerivedDatas()) return false;
    auto* Binding=NewAsset<UGroomBindingAsset>(BindName);
    if(!Binding) return false;
    Binding->SetGroomBindingType(EGroomBindingMeshType::SkeletalMesh);
    Binding->SetGroom(Groom);
    Binding->SetSourceSkeletalMesh(nullptr);
    Binding->SetTargetSkeletalMesh(Face);
    Binding->SetNumInterpolationPoints(100);
    Binding->SetMatchingSection(0);
    Binding->Build();
    if(!Verify(Face,Groom,Binding)) return false;
    return SaveAsset(Groom)&&SaveAsset(Binding);
}
}
#endif

URoundHairBakeCommandlet::URoundHairBakeCommandlet()
{
    IsServer=false;
    IsClient=false;
    IsEditor=true;
    LogToConsole=true;
}

int32 URoundHairBakeCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR && WITH_EDITORONLY_DATA
    const bool bVerify=FParse::Param(*Params,TEXT("Verify"));
    const bool bPreview=FParse::Param(*Params,TEXT("Preview"));
    if(bVerify&&bPreview) return 2;
    if(!Bake(bVerify,bPreview)) {
        UE_LOG(LogMoriLocks,Error,TEXT("Mori hair %s failed"),bVerify?TEXT("verification"):bPreview?TEXT("preview"):TEXT("bake"));
        return 1;
    }
    UE_LOG(LogMoriLocks,Display,TEXT("Mori hair %s complete"),bVerify?TEXT("verification"):bPreview?TEXT("preview"):TEXT("bake"));
    return 0;
#else
    return 2;
#endif
}
