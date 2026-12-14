#include "RoundSession.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Crc.h"
namespace {
FString SlotName(int Slot,bool Test){
    return FString(Test?TEXT("OMR_Validation"):TEXT("Tideway"))+(Slot==0?TEXT("_A"):TEXT("_B"));
}
constexpr uint32 Magic=0x31524d4f;
void Encode(const siraj::Game& Game,uint64 Sequence,TArray<uint8>& Out){
    const auto Payload=Game.serialize();
    Out.SetNumUninitialized(16+int32(Payload.size()));
    FMemory::Memcpy(Out.GetData(),&Magic,4);
    FMemory::Memcpy(Out.GetData()+8,&Sequence,8);
    FMemory::Memcpy(Out.GetData()+16,Payload.data(),Payload.size());
    uint32 Hash=FCrc::MemCrc32(Out.GetData()+8,Out.Num()-8);
    FMemory::Memcpy(Out.GetData()+4,&Hash,4);
}
bool Decode(const TArray<uint8>& Data,uint64& Sequence,siraj::Game& Game){
    if(Data.Num()<24||Data.Num()>4096)return false;
    uint32 Word=0,Hash=0;
    FMemory::Memcpy(&Word,Data.GetData(),4);
    FMemory::Memcpy(&Hash,Data.GetData()+4,4);
    FMemory::Memcpy(&Sequence,Data.GetData()+8,8);
    if(Word!=Magic||Sequence==0||Sequence>1000000000000ull||FCrc::MemCrc32(Data.GetData()+8,Data.Num()-8)!=Hash)return false;
    return Game.restore(std::string(reinterpret_cast<const char*>(Data.GetData()+16),Data.Num()-16));
}
}
void FRoundSession::Load(){
    if(IsCheck&&!Scenario.StartsWith(TEXT("Save")))return;
    for(int Slot=0;Slot<2;++Slot){
        const FString Name=SlotName(Slot,IsCheck);
        if(!UGameplayStatics::DoesSaveGameExist(Name,0))continue;
        uint64 Sequence=0;
        siraj::Game Read;
        if(!UGameplayStatics::LoadDataFromSlot(SaveBytes,Name,0)||!Decode(SaveBytes,Sequence,Read)){
            Story.restored=true;continue;
        }
        if(Sequence>SaveSequence){
            SaveSequence=Sequence;LastSlot=Slot;
            Story.prefs=Read.prefs;Story.career=Read.career;
        }
    }
    if(LastSlot<0&&Story.restored){
        Story.restored=false;Story.saveFailed=true;
        UE_LOG(LogTideway,Warning,TEXT("Both career save slots failed validation"));
    }
    UE_LOG(LogTideway,Display,TEXT("Loaded slot %d sequence %llu recovered %d"),LastSlot,static_cast<unsigned long long>(SaveSequence),Story.restored?1:0);
}
void FRoundSession::Save(){
    if(!Story.configDirty&&!Story.careerDirty)return;
    if(IsCheck&&!Scenario.StartsWith(TEXT("Save"))){Story.configDirty=Story.careerDirty=false;return;}
    bool Success=true;
    const int Copies=LastSlot<0?2:1;
    for(int i=0;i<Copies;++i){
        const int Slot=LastSlot==0?1:0;
        const FString Name=SlotName(Slot,IsCheck);
        Encode(Story,SaveSequence+1,SaveBytes);
        TArray<uint8> File;
        siraj::Game Check;
        uint64 N=0;
        Success=Decode(SaveBytes,N,Check)&&UGameplayStatics::SaveDataToSlot(SaveBytes,Name,0)
            &&UGameplayStatics::LoadDataFromSlot(File,Name,0)&&File==SaveBytes&&Decode(File,N,Check);
        if(!Success)break;
        SaveSequence=N;LastSlot=Slot;
        UE_LOG(LogTideway,Log,TEXT("Committed slot %d sequence %llu"),Slot,static_cast<unsigned long long>(SaveSequence));
    }
    Story.saveFailed=!Success;Story.configDirty=false;Story.careerDirty=false;
    if(Success)Story.restored=false;
    else UE_LOG(LogTideway,Warning,TEXT("Career save verification failed. Keeping the previous slot."));
}
