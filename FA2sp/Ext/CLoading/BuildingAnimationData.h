#pragma once

#include "Body.h"
#include "BuildingAnimation.h"

struct BuildingDataExt;

namespace BuildingAnimation
{
    struct Sprite
    {
        std::unique_ptr<ImageDataClassSafe> Image;
        int X, Y; // top left relative to the building origin
        int Part;
    };

    struct Frame
    {
        std::vector<Sprite> Sprites;
        std::vector<Sprite> Shadows;
    };

    struct Layer
    {
        std::vector<Frame> Frames;
        unsigned char Opacity = 255;
    };

    struct State
    {
        std::vector<Layer> Layers;
        Frame StaticShadows;
        std::vector<Frame> Turrets;

        template<class Draw>
        void Visit(uint16_t phase, int rawFacing, Draw&& draw) const
        {
            for (const auto& layer : Layers)
                draw(layer.Frames[FrameIndex(phase, static_cast<int>(layer.Frames.size()))], layer.Opacity);
            if (!Turrets.empty())
            {
                const int n = static_cast<int>(Turrets.size());
                const int facing = (n + 7 * n / 8 - (rawFacing * n / 256) % n) % n;
                draw(Turrets[facing], 255);
            }
        }
    };

    struct Type
    {
        std::array<State, CLoadingExt::GBIN_GARRISONDAMAGED + 1> States;
        void ReleaseTextures();
    };

    // The original loader still produces the flattened preview image. Capture
    // the ordered layers while its decoded SHP data and palette are available.
    class Loader
    {
    public:
        Loader(const FString& id, int status);
        void Record(const FString& art, const ShapeHeader& header, Palette* source,
            bool hasShadow, bool drawShadow);
        void Build(Palette* palette);
        void AddTurret(int facing, int count, Palette* palette);
        bool HasLayers() const { return !Tracks.empty(); }

    private:
        struct Track
        {
            const unsigned char* Body;
            const unsigned char* Shadow;
            Palette* Source;
            Layer Data;
        };

        void Capture(Frame& frame, const CLoadingExt::SHPUnionData& image, Palette* palette,
            bool shadow);
        const BuildingDataExt* Foundation = nullptr;
        std::unique_ptr<Type>* Destination = nullptr;
        State* Output = nullptr;
        int Status;
        std::vector<Track> Tracks;
    };
}
