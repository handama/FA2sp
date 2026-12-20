#pragma once

#include "ObjectStore.h"

class CINI;
class CINIExt;
class INISection;

namespace MapObjects
{
    // The adapter also accepts scratch documents so a complete round trip can
    // be tested in the host without changing the editor's active map.
    void ReadSection(CINI& ini, Pool& pool);
    void WriteSection(CINIExt& ini, Pool& pool);
    // Slot pairs (lower, upper) for building foundations that share a cell.
    using LayerEdges = std::vector<std::pair<int, int>>;
    void SaveLayerOrder(CINIExt& ini, const Pool& pool, LayerEdges adjacent = {});
    void Flush(Kind kind);
    void FlushAll();
    void BeforeAccess(CINI* ini, const char* section);
    bool BeforeAccess(CINI* ini, INISection* section);
    void BeforeDocument(CINI* ini);
    void AfterAccess(CINI* ini, const char* section, const char* key = nullptr, const char* value = nullptr);

    // When an editor replaces a section with delete + writes, reconcile only
    // after the complete edit. Otherwise all unchanged handles would be lost.
    class IniBatch
    {
    public:
        IniBatch();
        ~IniBatch() { Commit(); }
        IniBatch(const IniBatch&) = delete;
        IniBatch& operator=(const IniBatch&) = delete;
        void Commit();
    private:
        bool active_ = true;
    };
}
