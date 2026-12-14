#include "RoundArmBakeCommandlet.h"
#include "AnatomyProbe.inl"

#if WITH_EDITOR && WITH_EDITORONLY_DATA
#include "RoundArmCut.h"
#include "RoundArmPerformance.h"
#include "AssetCompilingManager.h"
#include "Engine/SkeletalMesh.h"
#include "MeshDescription.h"
#include "MeshElementRemappings.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"
#include "SkeletalMeshAttributes.h"
#include "StaticToSkeletalMeshConverter.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace {
DEFINE_LOG_CATEGORY_STATIC(LogArmBake,Log,All);

struct FArmSource
{
    ringarm::Cut Volume{};
    int32 Root=INDEX_NONE,Clavicle=INDEX_NONE,Elbow=INDEX_NONE,Hand=INDEX_NONE;
};

struct FArmMask
{
    FArmSource Sides[2];
    TArray<int32> Side;
    TArray<bool> IsArm;

    bool Init(const FReferenceSkeleton& Ref)
    {
        auto Point=[&](int32 I) {
            FTransform Transform=FTransform::Identity;
            for(;I>=0;I=Ref.GetParentIndex(I))
                Transform=Transform*Ref.GetRefBonePose()[I];
            const auto P=Transform.GetTranslation();
            return siraj::V(float(P.X),float(P.Y),float(P.Z));
        };
        for(int32 I=0;I<2;++I) {
            auto& Arm=Sides[I];
            const FString Suffix=I==0?TEXT("_l"):TEXT("_r");
            auto Find=[&](const TCHAR* Bone){
                return Ref.FindBoneIndex(FName(*(Bone+Suffix)));
            };
            Arm.Root=Find(TEXT("upperarm"));
            Arm.Clavicle=Find(TEXT("clavicle"));
            Arm.Hand=Find(TEXT("hand"));
            Arm.Elbow=Find(TEXT("lowerarm"));
            if(Arm.Root<0||Arm.Clavicle<0||Arm.Elbow<0||Arm.Hand<0) return false;
            Arm.Volume.shoulder=Point(Arm.Root);
            Arm.Volume.elbow=Point(Arm.Elbow);
            Arm.Volume.wrist=Point(Arm.Hand);
        }
        for(int32 I=0;I<2;++I) {
            auto& V=Sides[I].Volume;
            V.outward=siraj::unit(V.shoulder-Sides[1-I].Volume.shoulder);
            if(siraj::dot(V.wrist-V.shoulder,V.outward)<12.f) return false;
        }
        // Resolve once in parent-before-child order, including all fingers,
        // auxiliary twist joints and corrective descendants.
        for(int32 I=0;I<Ref.GetNum();++I) {
            int32 Parent=Ref.GetParentIndex(I);
            int32 S=Parent>=0?Side[Parent]:INDEX_NONE;
            for(int32 J=0;J<2;++J) if(I==Sides[J].Clavicle) S=J;
            Side.Add(S);
            IsArm.Add((Parent>=0 && IsArm[Parent]) || I==Sides[0].Root || I==Sides[1].Root);
        }
        return true;
    }

    bool Clip(FMeshDescription& Mesh,const FReferenceSkeleton& Ref) const
    {
        const FSkeletalMeshConstAttributes Attributes(Mesh);
        const auto Weights=Attributes.GetVertexSkinWeights();
        if(!Weights.IsValid()) return false;
        if(Attributes.GetNumBones()>0) {
            const auto Names=Attributes.GetBoneNames();
            for(int32 I=0;I<Attributes.GetNumBones();++I)
                if(I>=Ref.GetNum() || Names.Get(FBoneID(I))!=Ref.GetBoneName(I)) return false;
        }
        const auto Positions=Mesh.GetVertexPositions();
        TArray<int8> Owners;
        Owners.Init(-1,Mesh.Vertices().GetArraySize());
        for(const FVertexID Vertex:Mesh.Vertices().GetElementIDs()) {
            const auto P=Positions.Get(Vertex);
            float Arm[2]{},Girdle[2]{};
            for(const auto Weight:Weights.Get(Vertex)) {
                int32 B=Weight.GetBoneIndex();
                if(!Side.IsValidIndex(B)) return false;
                int32 S=Side[B];
                if(S==INDEX_NONE) continue;
                Girdle[S]+=Weight.GetWeight();
                if(IsArm[B]) Arm[S]+=Weight.GetWeight();
            }
            for(int32 S=0;S<2;++S) {
                if(Sides[S].Volume.keep({P.X,P.Y,P.Z},Arm[S],Girdle[S])) {
                    Owners[Vertex.GetValue()]=int8(S);
                    break;
                }
            }
        }
        // Work at polygon level. A retained polygon has every vertex in
        // one arm. Never leave a triangle stretching across the cut line.
        TArray<FPolygonID> Remove;
        int32 Counts[2]{};
        TArray<FVertexID,TInlineAllocator<8>> Corners;
        for(const FPolygonID Polygon:Mesh.Polygons().GetElementIDs()) {
            Mesh.GetPolygonTriangulationVertices(Polygon,Corners);
            int32 Owner=Corners.IsEmpty()?-1:Owners[Corners[0].GetValue()];
            for(const FVertexID V:Corners) {
                if(Owner!=Owners[V.GetValue()]) {Owner=-1;break;}
            }
            if(Owner<0) Remove.Add(Polygon);
            else ++Counts[Owner];
        }
        if(Remove.IsEmpty()||Counts[0]<40||Counts[1]<40) return false;
        Mesh.DeletePolygons(Remove);
        FElementIDRemappings Remap;
        Mesh.Compact(Remap);
        UE_LOG(LogArmBake,Display,TEXT("Kept %d left and %d right polygons, removed %d"),Counts[0],Counts[1],Remove.Num());
        return true;
    }

    bool Check(USkeletalMesh* Arms,int32 Expected) const
    {
        const auto* Imported=Arms->GetImportedModel();
        if(!Imported||Expected<1||Imported->LODModels.Num()!=Expected) return false;
        for(const auto& Lod:Imported->LODModels) {
            if(!Lod.NumVertices||Lod.IndexBuffer.Num()<240) return false;
            for(const auto& Arm:Sides) {
                for(int32 Index:{Arm.Clavicle,Arm.Root,Arm.Elbow,Arm.Hand})
                    if(!Lod.RequiredBones.Contains(FBoneIndexType(Index))) return false;
            }
            TArray<int8> Owners;
            Owners.Init(-1,Lod.NumVertices);
            for(const auto& Section:Lod.Sections) {
                if(!Arms->GetMaterials().IsValidIndex(Section.MaterialIndex)
                   ||!Arms->GetMaterials()[Section.MaterialIndex].MaterialInterface) return false;
                for(int32 K=0;K<Section.SoftVertices.Num();++K) {
                    const auto& P=Section.SoftVertices[K].Position;
                    const uint32 Index=Section.BaseVertexIndex+uint32(K);
                    if(!Owners.IsValidIndex(Index)) return false;
                    for(int32 S=0;S<2;++S)
                        if(Sides[S].Volume.nearArm({P.X,P.Y,P.Z})) Owners[Index]=int8(S);
                    if(Owners[Index]<0) return false;
                }
            }
            int32 Counts[2]{};
            for(int32 K=0;K<Lod.IndexBuffer.Num();++K) {
                const uint32 I=Lod.IndexBuffer[K];
                if(!Owners.IsValidIndex(I)||Owners[I]<0) return false;
                if(K%3!=0 && Owners[I]!=Owners[Lod.IndexBuffer[K-1]]) return false;
                ++Counts[int32(Owners[I])];
            }
            if(Counts[0]<120||Counts[1]<120) return false;
        }
        return true;
    }
};

bool BakeActor(const FString& Name,bool Preview,bool Verify)
{
    const FString Directory=TEXT("/Game/MetaHumans")/Name/TEXT("Body");
    const FString SourceName=TEXT("SKM_")+Name+TEXT("_BodyMesh");
    const FString TargetName=TEXT("SKM_")+Name+TEXT("_RingArms");
    const FString Path=Directory/TargetName;
    if(Verify) {
        auto* Arms=LoadObject<USkeletalMesh>(nullptr,*(Path+TEXT(".")+TargetName));
        if(!Arms) return false;
        FAssetCompilingManager::Get().FinishCompilationForObjects({Arms});
        const auto* Signature=Cast<URoundArmSignature>(Arms->GetAssetUserDataOfClass(URoundArmSignature::StaticClass()));
        FArmMask Mask;
        if(!Signature||Signature->Version!=URoundArmSignature::Current||Signature->Performer!=FName(*Name)
           ||!Mask.Init(Arms->GetRefSkeleton())||!Mask.Check(Arms,Arms->GetLODNum())) return false;
        UE_LOG(LogArmBake,Display,TEXT("Verified saved arms %s, LODs %d"),*Path,Arms->GetLODNum());
        return true;
    }
    if(!Preview && FPackageName::DoesPackageExist(Path)) {
        UE_LOG(LogArmBake,Error,TEXT("Already present, leaving unchanged: %s"),*Path);
        return false;
    }
    USkeletalMesh* Source=LoadObject<USkeletalMesh>(nullptr,*((Directory/SourceName)+TEXT(".")+SourceName));
    if(!Source||!Source->GetSkeleton()||Source->GetMaterials().IsEmpty()) return false;
    FAssetCompilingManager::Get().FinishCompilationForObjects({Source});
    const auto& Ref=Source->GetRefSkeleton();
    FArmMask Mask;
    if(!Mask.Init(Ref)) return false;
    TArray<TUniquePtr<FMeshDescription>> Meshes;
    TArray<const FMeshDescription*> Levels;
    // Resolve each tier's own bone map, UVs, tangents and skin weights. An
    // auto-reduced LOD can have an imported model but no source description.
    const auto* SourceModel=Source->GetImportedModel();
    if(!SourceModel) return false;
    for(int32 L=0;L<FMath::Min(3,Source->GetLODNum());++L) {
        if(!SourceModel->LODModels.IsValidIndex(L)) break;
        TUniquePtr<FMeshDescription> Mesh=MakeUnique<FMeshDescription>();
        SourceModel->LODModels[L].GetMeshDescription(Source,L,*Mesh);
        if(!Mask.Clip(*Mesh,Ref)) return false;
        Levels.Add(Mesh.Get());
        Meshes.Add(MoveTemp(Mesh));
    }
    if(Levels.IsEmpty()) return false;
    if(Preview) return true;
    auto* Package=CreatePackage(*Path);
    if(!Package) return false;
    auto* Arms=NewObject<USkeletalMesh>(Package,FName(*TargetName),RF_Public|RF_Standalone);
    Arms->SetSkeleton(Source->GetSkeleton());
    FStaticToSkeletalMeshConverter::FInitializationParams Options;
    Options.Materials=Source->GetMaterials();
    Options.bRecomputeNormals=false;
    Options.bRecomputeTangents=false;
    if(!FStaticToSkeletalMeshConverter::InitializeSkeletalMeshFromMeshDescriptions(
        Arms,Levels,Ref,Options)) return false;
    FAssetCompilingManager::Get().FinishCompilationForObjects({Arms});
    if(!Mask.Check(Arms,Levels.Num())) return false;
    // The marker distinguishes a checked derivative from a renamed source.
    auto* Signature=NewObject<URoundArmSignature>(Arms);
    Signature->Performer=FName(*Name);
    Signature->Version=URoundArmSignature::Current;
    Arms->AddAssetUserData(Signature);
    FSavePackageArgs Save;
    Save.TopLevelFlags=RF_Public|RF_Standalone;
    const FString File=FPackageName::LongPackageNameToFilename(Path,FPackageName::GetAssetPackageExtension());
    if(!UPackage::SavePackage(Package,Arms,*File,Save)) return false;
    UE_LOG(LogArmBake,Display,TEXT("Saved %s with %d levels from %s"),*Path,Levels.Num(),*SourceName);
    return true;
}
}
#endif

URoundArmBakeCommandlet::URoundArmBakeCommandlet()
{
    IsServer=false;
    IsClient=false;
    IsEditor=true;
    LogToConsole=true;
}

int32 URoundArmBakeCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR && WITH_EDITORONLY_DATA
    FString List;
    if(!FParse::Value(*Params,TEXT("Actors="),List)) return 2;
    TArray<FString> Names;
    List.ParseIntoArray(Names,TEXT("+"),true);
    if(Names.IsEmpty()) return 2;
    static const TSet<FString> CastList={TEXT("Daigo"),TEXT("Ren"),TEXT("Aya"),TEXT("Sota"),TEXT("Isao"),
        TEXT("Shun"),TEXT("Toru"),TEXT("Luis"),TEXT("Goro")};
    for(const auto& Name:Names) if(!CastList.Contains(Name)) return 2;
    if(FParse::Param(*Params,TEXT("Measure"))){
        for(const auto& Name:Names)DumpRingBody(Name);
        return 0;
    }
    const bool Preview=FParse::Param(*Params,TEXT("Preview"));
    const bool Verify=FParse::Param(*Params,TEXT("Verify"));
    if(Preview && Verify) return 2;
    int32 Failed=0;
    for(const auto& Name:Names) {
        if(!BakeActor(Name,Preview,Verify)) {
            UE_LOG(LogArmBake,Error,TEXT("Unable to derive arms for %s"),*Name);
            ++Failed;
        }
    }
    return Failed?1:0;
#else
    return 2;
#endif
}
