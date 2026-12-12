#pragma once

#include <array>
#include <cmath>
#include <span>
#include <vector>

namespace OrderedQuadPass
{
    inline bool IsQuadOutsideClip(float centerX, float centerY, float width, float height)
    {
        // The quad has XY corners at +/-0.5 and W = 1. Leave a margin at
        // the clip planes to cover rounding in the vertex shader.
        constexpr float clipLimit = 1.000001f;
        const float nearX = std::abs(centerX) - std::abs(width) * 0.5f;
        const float nearY = std::abs(centerY) - std::abs(height) * 0.5f;
        return (nearX > clipLimit || nearY > clipLimit) &&
               std::isfinite(nearX) && std::isfinite(nearY);
    }

    // Instance data holds each quad's depth and color. Texture and stencil
    // state are shared by a draw, so only coalesce adjacent matching quads.
    template<typename Command>
    size_t StencilBatchEnd(std::span<const Command* const> commands, size_t first)
    {
        const auto* head = commands[first];
        size_t end = first + 1;
        while (end < commands.size() && commands[end]->texRes == head->texRes &&
            commands[end]->pCustomDSState == head->pCustomDSState &&
            commands[end]->params.stencilRef == head->params.stencilRef)
            ++end;
        return end;
    }

    struct TextureBatch
    {
        static constexpr unsigned Capacity = 8;
        int ref;
        unsigned count = 0;
        unsigned textureCount = 0;
        std::array<unsigned, Capacity> textures{};
    };

    // Only append to the tail. A slot selects a sampler, never a draw order.
    inline unsigned AppendTexture(std::vector<TextureBatch>& batches, int ref, unsigned texture)
    {
        if (!batches.empty() && batches.back().ref == ref)
        {
            auto& batch = batches.back();
            unsigned slot = 0;
            while (slot < batch.textureCount && batch.textures[slot] != texture)
                ++slot;
            if (slot < TextureBatch::Capacity)
            {
                if (slot == batch.textureCount)
                    batch.textures[batch.textureCount++] = texture;
                ++batch.count;
                return slot;
            }
        }

        batches.push_back({ref, 1, 1, {texture}});
        return 0;
    }

    // Only filter within one pass. Equal depth, stencil writes and blending all
    // depend on the original order, even for commands sharing a texture.
    template<typename Command, typename Accept, typename Transform, typename Apply, typename Draw>
    void Submit(const std::vector<const Command*>& commands, Accept accepts,
        Transform transform, Apply apply, Draw draw)
    {
        const Command* trailingClipped = nullptr;
        float matrix[16];
        for (const auto* command : commands)
        {
            if (!accepts(*command))
                continue;
            transform(*command, matrix);
            if (IsQuadOutsideClip(matrix[12], matrix[13], matrix[0], matrix[5]))
            {
                trailingClipped = command;
                continue;
            }
            trailingClipped = nullptr;
            apply(*command, matrix);
            draw();
        }

        // Preserve the final accepted command's state for passes that inherit
        // uniforms. The matrix still belongs to it, even after rejected entries.
        if (trailingClipped)
            apply(*trailingClipped, matrix);
    }
}
