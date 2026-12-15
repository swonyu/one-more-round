#pragma once
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "TextureResource.h"
#include "Press.h"

namespace RoundType {
// Compact the decoded mask in place. The destination always trails the unread source.
// Canvas multiplies the vertex tint by RGB and blends with straight coverage alpha.
inline void Reduce(FColor* Pixels, int32 Side) {
    const int32 Half = Side / 2;
    for (int32 Y = 0; Y < Half; ++Y) {
        const FColor* Row = Pixels + 2 * Y * Side;
        for (int32 X = 0; X < Half; ++X) {
            const FColor* Pair = Row + 2 * X;
            const int32 Sum = Pair[0].A + Pair[1].A + Pair[Side].A + Pair[Side + 1].A;
            Pixels[Y * Half + X] = FColor(255, 255, 255, uint8((Sum + 2) / 4));
        }
    }
}

// The caller configures the sampler and uploads the finished chain once.
inline UTexture2D* Create(const TArray<uint8>& Buffer) {
    constexpr int32 Side = siraj::Fonts::side;
    FImage Image;
    if (!FImageUtils::DecompressImage(Buffer.GetData(), Buffer.Num(), Image)
        || Image.Format != ERawImageFormat::BGRA8 || Image.NumSlices != 1
        || Image.SizeX != Side || Image.SizeY != Side) {
        return FImageUtils::ImportBufferAsTexture2D(Buffer);
    }
    UTexture2D* Atlas = UTexture2D::CreateTransient(Side, Side, PF_B8G8R8A8);
    if (!Atlas) return FImageUtils::ImportBufferAsTexture2D(Buffer);

    auto& Mips = Atlas->GetPlatformData()->Mips;
    FColor* Pixels = Image.AsBGRA8().GetData();
    // Type.png is white even under zero alpha. Preserve its original full-size data.
    FMemory::Memcpy(Mips[0].BulkData.Lock(LOCK_READ_WRITE), Pixels, Side * Side * sizeof(FColor));
    Mips[0].BulkData.Unlock();

    // Four source texels per sample keeps the nine-texel gutters isolated and
    // Press::poly's solid white 8x8 tile fully opaque at every available level.
    for (int32 Width = Side / 2; Width >= Side / 4; Width /= 2) {
        Reduce(Pixels, Width * 2);
        auto* Mip = new FTexture2DMipMap(Width, Width, 1);
        Mips.Add(Mip);
        const int64 Bytes = int64(Width) * Width * sizeof(FColor);
        Mip->BulkData.Lock(LOCK_READ_WRITE);
        FMemory::Memcpy(Mip->BulkData.Realloc(Bytes), Pixels, Bytes);
        Mip->BulkData.Unlock();
    }
    return Atlas;
}
}
