#pragma once
#include "CoreMinimal.h"

// Private viewport reviews only. A reader must own the local pipe before a
// run begins. No desktop capture, system audio or player save is involved.
#if PLATFORM_MAC && !UE_BUILD_SHIPPING
class FRoundTape final {
    int Pipe=-1, Sequence=0, Missed=0;
    bool Pending=false, Failed=false;
    FDelegateHandle Binding;
    int16 PCM[800*2]{};
    void Readback(int32 W,int32 H,const TArray<FColor>& Pixels);
    bool Send(const void* Source,int64 Bytes);
    void Fail(const TCHAR* Why);
public:
    FRoundTape()=default;
    ~FRoundTape(){End();}
    FRoundTape(const FRoundTape&)=delete;
    FRoundTape& operator=(const FRoundTape&)=delete;
    bool Open();
    void End(bool Completed=false);
    bool Active()const{return Pipe>=0&&!Failed;}
    bool Ready();
    int16* Audio(){return PCM;}
    void Request();
};
#endif
