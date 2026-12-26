#pragma once

#include "../MapObjects/ObjectStore.h"

class HistoryRecord;

namespace Logic
{
    void ConnectEditors();
    void Install();
    void MapLinkChanged(bool waypoint);
    void IncludeCellTags(const MapObjects::Checkpoint& cells);
    void Recover(HistoryRecord* record, bool undo);
}
