#include "BuildingAnimationData.h"

#include "../CIsoView/RendererTypes.h"
#include "../../FA2sp.h"
#include "../../Miscs/SHPFrame.h"

#include <CINI.h>
#include <FAMemory.h>

namespace BuildingAnimation
{
    void Type::ReleaseTextures()
    {
        auto release = [](Frame& frame) {
            for (auto& sprite : frame.Sprites) sprite.Image->ReleaseCachedTextures();
            for (auto& shadow : frame.Shadows) shadow.Image->ReleaseCachedTextures();
        };
        for (auto& state : States)
        {
            for (auto& layer : state.Layers)
                for (auto& frame : layer.Frames) release(frame);
            release(state.StaticShadows);
            for (auto& frame : state.Turrets) release(frame);
        }
    }

    Loader::Loader(const FString& id, int status) : Status(status)
    {
        if (!ExtConfigs::InGameDisplay_BuildingAnimations || CLoadingExt::IsLoadingObjectView
            || status == CLoadingExt::GBIN_RUBBLE) return;
        auto type = Renderer::BuildingTypes.find(id);
        if (type == Renderer::BuildingTypes.end()) return;
        auto foundation = CMapDataExt::BuildingDataExts.find(CMapDataExt::GetBuildingTypeIndex(id));
        if (foundation == CMapDataExt::BuildingDataExts.end() || foundation->second.BottomCoords.empty()) return;
        Foundation = &foundation->second;
        Destination = &type->second.Animations;
    }

    // Keep only nonempty, tightly cropped parts. Most SHP animation frames
    // contain just a handful of pixels on a full-size building canvas.
    void Loader::Capture(Frame& frame, const CLoadingExt::SHPUnionData& image, Palette* palette,
        bool shadow)
    {
        if (!image.pBuffer || image.Width <= 0 || image.Height <= 0) return;
        auto save = [&](int part, int left, int right) {
            int x0 = right, x1 = left, y0 = image.Height, y1 = 0;
            for (int y = 0; y < image.Height; ++y)
            {
                const auto* row = image.pBuffer + y * image.Width;
                int first = left;
                while (first < right && !row[first]) ++first;
                if (first == right) continue;
                int last = right;
                while (!row[last - 1]) --last;
                x0 = (std::min)(x0, first);
                x1 = (std::max)(x1, last);
                y0 = (std::min)(y0, y);
                y1 = y + 1;
            }
            if (x0 >= x1) return;

            const int width = x1 - x0, height = y1 - y0;
            const int x = image.DeltaX - image.Width / 2 + x0;
            const int y = image.DeltaY - image.Height / 2 + y0;
            auto sprite = std::make_unique<ImageDataClassSafe>();
            sprite->pPalette = palette;
            sprite->FullWidth = static_cast<short>(width);
            sprite->FullHeight = static_cast<short>(height);
            sprite->BuildingAnchorOffset = static_cast<short>(std::clamp(-y - height / 2, -32768, 32767));
            sprite->pImageBuffer = std::make_unique_for_overwrite<unsigned char[]>(width * height);
            for (int r = 0; r < height; ++r)
                std::memcpy(sprite->pImageBuffer.get() + r * width,
                    image.pBuffer + (y0 + r) * image.Width + x0, width);
            CLoadingExt::GetExtension()->SetValidBufferSafe(sprite.get(), width, height);
            SHPFrame::UpdateBounds(*sprite, sprite->pImageBuffer.get(), width, height);
            auto& output = shadow ? frame.Shadows : frame.Sprites;
            output.push_back({ std::move(sprite), x, y, part });
        };
        if (shadow) save(0, 0, image.Width);
        else Split(image.Width, image.DeltaX, Foundation->Width, Foundation->BottomCoords, save);
    }

    static bool Identical(const std::vector<Sprite>& lhs, const std::vector<Sprite>& rhs)
    {
        return std::equal(lhs.begin(), lhs.end(), rhs.begin(), rhs.end(), [](const Sprite& a, const Sprite& b) {
            const auto& l = *a.Image;
            const auto& r = *b.Image;
            return a.Part == b.Part && a.X == b.X && a.Y == b.Y && l.FullWidth == r.FullWidth
                && l.FullHeight == r.FullHeight
                && !std::memcmp(l.pImageBuffer.get(), r.pImageBuffer.get(), l.FullWidth * l.FullHeight);
        });
    }

    void Loader::Record(const FString& art, const ShapeHeader& header, Palette* source,
        bool hasShadow, bool drawShadow)
    {
        if (!Destination || header.Width <= 0 || header.Height <= 0
            || CLoadingExt::UnionSHP_Data[0].empty()) return;

        // Rate, Reverse and PingPong affect playback only. A stopped anim can
        // still provide a valid range of distinct frames for the map.
        const auto range = Resolve(header.FrameCount, hasShadow,
            CINI::Art->GetInteger(art, "Start"), CINI::Art->GetInteger(art, "End"),
            CINI::Art->GetInteger(art, "LoopStart", -1), CINI::Art->GetInteger(art, "LoopEnd"));
        if (range.Count <= 1) return;

        auto shape = CLoadingExt::UnionSHP_Data[0].back();
        if (!shape.Opacity) return;
        auto& shadows = CLoadingExt::UnionSHPShadow_Data[0];
        const auto* shadow = drawShadow && !shadows.empty() ? shadows.back().pBuffer : nullptr;
        Track track{ shape.pBuffer, shadow, source, {} };
        auto& layer = track.Data;
        layer.Opacity = shape.Opacity;
        layer.Frames.resize(range.Count);
        for (int i = 0; i < range.Count; ++i)
        {
            auto& frame = layer.Frames[i];
            auto decode = [&](int index, bool mask) {
                shape.pBuffer = nullptr;
                CLoadingExt::LoadSHPFrameSafe(index, 1, &shape.pBuffer, header);
                if (!shape.pBuffer) return false;
                Capture(frame, shape, mask ? &CMapDataExt::Palette_Shadow : source, mask);
                GameDeleteArray(shape.pBuffer, shape.Width * shape.Height);
                return true;
            };
            if (!decode(range.First + i, false)) return;
            if (shadow && !decode(range.First + i + header.FrameCount / 2, true)) return;
        }
        // Repeated identical frames can use the normal flattened image.
        const auto& first = layer.Frames.front();
        if (std::any_of(layer.Frames.begin() + 1, layer.Frames.end(), [&](const Frame& frame) {
            return !Identical(first.Sprites, frame.Sprites) || !Identical(first.Shadows, frame.Shadows);
        }))
            Tracks.push_back(std::move(track));
    }

    void Loader::Build(Palette* palette)
    {
        if (!HasLayers()) return;
        if (!*Destination) *Destination = std::make_unique<Type>();
        Output = &(*Destination)->States[Status];

        // Called after the usual ZAdjust sort and palette mixing. Pointer
        // identities match the layers even if their positions changed.
        for (const auto& shape : CLoadingExt::UnionSHP_Data[0])
        {
            auto it = std::find_if(Tracks.begin(), Tracks.end(),
                [&](const Track& item) { return item.Body == shape.pBuffer; });
            if (it == Tracks.end())
            {
                auto& layer = Output->Layers.emplace_back();
                layer.Opacity = shape.Opacity;
                Capture(layer.Frames.emplace_back(), shape, palette, false);
                continue;
            }

            if (it->Source != palette)
            {
                // One palette conversion table per animation, shared by all frames.
                std::array<unsigned char, 256> lookup;
                for (int i = 0; i < 256; ++i) lookup[i] = static_cast<unsigned char>(i);
                CLoadingExt::GetExtension()->RemapImagePalette(lookup.data(), 16, 16, it->Source,
                    palette, shape.Remapable);
                for (auto& frame : it->Data.Frames)
                    for (auto& part : frame.Sprites)
                    {
                        auto& sprite = *part.Image;
                        sprite.pPalette = palette;
                        auto* pixels = sprite.pImageBuffer.get();
                        for (int i = 0; i < sprite.FullWidth * sprite.FullHeight; ++i)
                            pixels[i] = lookup[pixels[i]];
                    }
            }
            Output->Layers.push_back(std::move(it->Data));
        }

        for (const auto& shadow : CLoadingExt::UnionSHPShadow_Data[0])
            if (std::none_of(Tracks.begin(), Tracks.end(),
                [&](const Track& item) { return item.Shadow == shadow.pBuffer; }))
                Capture(Output->StaticShadows, shadow, &CMapDataExt::Palette_Shadow, true);
    }

    void Loader::AddTurret(int facing, int count, Palette* palette)
    {
        if (!Output) return;
        if (Output->Turrets.empty()) Output->Turrets.resize(count);
        auto& frame = Output->Turrets[facing];
        // The first input is the flattened base, already represented by Layers.
        auto& shapes = CLoadingExt::UnionSHP_Data[0];
        auto& shadows = CLoadingExt::UnionSHPShadow_Data[0];
        for (size_t i = 1; i < shapes.size(); ++i)
            Capture(frame, shapes[i], palette, false);
        for (size_t i = 1; i < shadows.size(); ++i)
            Capture(frame, shadows[i], &CMapDataExt::Palette_Shadow, true);
    }
}
