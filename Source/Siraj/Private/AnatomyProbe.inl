// Isolated editor calibration output for the local character pipeline.
#if WITH_EDITOR && WITH_EDITORONLY_DATA
#include "Engine/SkeletalMesh.h"
#include "Rendering/SkeletalMeshModel.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/FileManager.h"

static void DumpRingBody(const FString& Name)
{
    const FString Directory=FPaths::ProjectSavedDir()/TEXT("RoundAnatomy");
    IFileManager::Get().MakeDirectory(*Directory,true);
    for (const TCHAR* Part : {TEXT("Body"),TEXT("Face")}) {
        FString Key=TEXT("SKM_")+Name+TEXT("_")+Part+TEXT("Mesh");
        const bool FullFace=Part[0]=='F'&&FParse::Param(FCommandLine::Get(),TEXT("FullFace"));
        const bool AllTiers=FullFace&&FParse::Param(FCommandLine::Get(),TEXT("FaceTiers"));
        const FString Dest=Directory/(Key+(AllTiers?TEXT("_tiers.tsv"):FullFace?TEXT("_full.tsv"):TEXT(".tsv")));
        if (IFileManager::Get().FileExists(*Dest)) continue;
        const FString Address=(TEXT("/Game/MetaHumans")/Name/Part/Key)+TEXT(".")+Key;
        auto* Model=LoadObject<USkeletalMesh>(nullptr,*Address);
        if (!Model || !Model->GetImportedModel()) continue;
        const auto& Ref=Model->GetRefSkeleton();
        TArray<FTransform> Basis;
        FString Out;
        Out.Reserve(3000000);
        for (int32 I=0;I<Ref.GetNum();++I) {
            int32 Parent=Ref.GetParentIndex(I);
            Basis.Add(Ref.GetRefBonePose()[I]*(Parent<0 ? FTransform::Identity : Basis[Parent]));
            const auto T=Basis[I].GetTranslation();
            const auto Q=Basis[I].GetRotation();
            Out.Appendf(TEXT("B\t%d\t%d\t%s\t%.7f\t%.7f\t%.7f\t%.9f\t%.9f\t%.9f\t%.9f\n"),
                I,Parent,*Ref.GetBoneName(I).ToString(),T.X,T.Y,T.Z,Q.X,Q.Y,Q.Z,Q.W);
        }
        const auto& LODs=Model->GetImportedModel()->LODModels;
        for (int32 L=0;L<LODs.Num();++L) {
            const auto& Lod=LODs[L];
            Out.Appendf(TEXT("L\t%d\t%u\t%d\n"),L,Lod.NumVertices,Lod.IndexBuffer.Num());
            for (const auto B : Lod.ActiveBoneIndices) Out.Appendf(TEXT("A\t%d\n"),int32(B));
            if (L>(AllTiers?2:0)) continue;
            for (const auto& Section : Lod.Sections) {
                for (int32 I=0;I<Section.SoftVertices.Num();++I) {
                    const auto& V=Section.SoftVertices[I];
                    const auto& P=V.Position;
                    if (Part[0]=='F' && !FullFace && P.Z>166.f) continue;
                    Out.Appendf(TEXT("V\t%u\t%.5f\t%.5f\t%.5f\t%.6f\t%.6f"),
                        Section.BaseVertexIndex+uint32(I),P.X,P.Y,P.Z,V.UVs[0].X,V.UVs[0].Y);
                    for (int32 K=0;K<MAX_TOTAL_INFLUENCES;++K) {
                        if (V.InfluenceWeights[K] && Section.BoneMap.IsValidIndex(V.InfluenceBones[K])) {
                            Out.Appendf(TEXT("\t%d:%d"),int32(Section.BoneMap[V.InfluenceBones[K]]),
                                        int32(V.InfluenceWeights[K]));
                        }
                    }
                    Out+=TEXT("\n");
                }
            }
            if (Part[0]=='B'||FullFace) for (int32 I=0;I+2<Lod.IndexBuffer.Num();I+=3) {
                Out.Appendf(TEXT("T\t%u\t%u\t%u\n"),Lod.IndexBuffer[I],Lod.IndexBuffer[I+1],Lod.IndexBuffer[I+2]);
            }
        }
        FFileHelper::SaveStringToFile(Out,*Dest,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    }
}
#else
static void DumpRingBody(const FString&) {}
#endif
