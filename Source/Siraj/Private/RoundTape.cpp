#include "RoundTape.h"
#if PLATFORM_MAC && !UE_BUILD_SHIPPING
#include "Engine/GameViewportClient.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "RoundSession.h"
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/stat.h>
#include <unistd.h>

void FRoundTape::Fail(const TCHAR* Why){
    if(Failed)return;
    Failed=true;
    UE_LOG(LogTideway,Error,TEXT("Review stream interrupted at %d (%s)"),Sequence,Why);
    FPlatformMisc::RequestExitWithStatus(false,41);
}

bool FRoundTape::Open(){
    if(Active())return true;
    const FString Location=FPaths::ConvertRelativePathToFull(
        FPaths::ProjectSavedDir()/TEXT("RoundReview/Viewport.fifo"));
    // Refuse links and non-FIFOs, another account or an unattached reader.
    Pipe=::open(TCHAR_TO_UTF8(*Location),O_WRONLY|O_CLOEXEC|O_NONBLOCK|O_NOFOLLOW);
    struct stat Meta{};
    if(Pipe<0||::fstat(Pipe,&Meta)!=0||!S_ISFIFO(Meta.st_mode)||
       Meta.st_uid!=::geteuid()||(Meta.st_mode&0077)!=0||
       ::fcntl(Pipe,F_SETNOSIGPIPE,1)<0){
        Fail(TEXT("Start the local review reader first"));
        End();return false;
    }
    Binding=UGameViewportClient::OnScreenshotCaptured().AddRaw(this,&FRoundTape::Readback);
    return true;
}

bool FRoundTape::Send(const void* Source,int64 Bytes){
    const auto* Cursor=static_cast<const uint8*>(Source);
    const double Stop=FPlatformTime::Seconds()+10.;
    while(Bytes>0&&FPlatformTime::Seconds()<Stop){
        const ssize_t Done=::write(Pipe,Cursor,size_t(Bytes));
        if(Done>0){Cursor+=Done;Bytes-=Done;continue;}
        if(Done<0&&errno==EINTR)continue;
        if(Done<0&&(errno==EAGAIN||errno==EWOULDBLOCK)){
            pollfd State{Pipe,POLLOUT,0};
            const int Status=::poll(&State,1,200);
            if((Status<0&&errno!=EINTR)||(State.revents&(POLLERR|POLLHUP|POLLNVAL)))return false;
            continue;
        }
        return false;
    }
    return Bytes==0;
}

void FRoundTape::Readback(int32 W,int32 H,const TArray<FColor>& Pixels){
    if(!Pending||!Active())return;
    Pending=false;Missed=0;
    if(W<2||H<2||W>4096||H>2304||int64(W)*H!=Pixels.Num()){
        Fail(TEXT("Unexpected viewport dimensions"));return;
    }
    // One game step at 60 Hz, 800 stereo sample pairs at 48 kHz and BGRA8.
    const uint32 Header[]={0x31524d4fU,uint32(Sequence),uint32(W),uint32(H)};
    if(!Send(Header,sizeof(Header))||!Send(PCM,sizeof(PCM))||
       !Send(Pixels.GetData(),int64(Pixels.Num())*sizeof(FColor))){
        Fail(TEXT("Review reader closed"));return;
    }
    ++Sequence;
}

bool FRoundTape::Ready(){
    if(Failed)return false;
    if(Pending&&++Missed>24)Fail(TEXT("Viewport never supplied the requested frame"));
    return !Pending;
}
void FRoundTape::Request(){
    if(!Active()||Pending)return;
    Pending=true;
    FScreenshotRequest::RequestScreenshot(false);
}
void FRoundTape::End(bool Completed){
    if(Binding.IsValid()){
        UGameViewportClient::OnScreenshotCaptured().Remove(Binding);
        Binding.Reset();
    }
    if(Pipe>=0){
        if(Completed&&!Failed&&!Pending&&Sequence>0){
            const uint32 Last[]={0x31444e45U,uint32(Sequence),0,0};
            if(!Send(Last,sizeof(Last)))Fail(TEXT("Missing review trailer"));
        }
        ::close(Pipe);Pipe=-1;
        UE_LOG(LogTideway,Display,TEXT("Review stream closed after %d frames"),Sequence);
    }
}
#endif
