#pragma once

#include "CMapGenBridge.h"

#include <CMapData.h>
#include <CTileTypeClass.h>
#include <algorithm>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <optional>
#include <map>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include "../Miscs/Hooks.INI.h"

struct MapGenTarget
{
    int left;
    int top;
    int right;
    int bottom;
    const std::set<MapCoord>* mask = nullptr;

    bool Contains(int x, int y) const
    {
        return x >= left && x <= right && y >= top && y <= bottom
            && (!mask || mask->contains({x, y}));
    }
};

inline MapGenTarget GetMapGenTarget(const MapGenRequest& req, int width, int height,
                                   int x1, int y1, int x2, int y2)
{
    const int last = width + height - 1;
    if (req.wholeMap)
        return {1, 1, last, last};

    const auto* mask = req.selected.empty() ? nullptr : &req.selected;
    if (mask)
    {
        x1 = x2 = mask->begin()->X;
        y1 = y2 = mask->begin()->Y;
        for (const auto& point : *mask)
        {
            x1 = (std::min)(x1, point.X);
            x2 = (std::max)(x2, point.X);
            y1 = (std::min)(y1, point.Y);
            y2 = (std::max)(y2, point.Y);
        }
    }
    if (x1 > x2) std::swap(x1, x2);
    if (y1 > y2) std::swap(y1, y2);
    return {(std::max)(x1, 1), (std::max)(y1, 1), (std::min)(x2, last), (std::min)(y2, last), mask};
}

// Only the YRM fields the editor consumes, plus the ramp from its own TMP.
struct MapGenCell
{
    int tile = -1, sub = 0, level = 0, overlay = -1, overlayData = 0, ramp = 0;
};

// The CLI can add these native high and low bridge overlays over existing
// artwork. Other overlays, including custom bridge types, remain protected.
inline constexpr bool IsMapGenBridgeDeck(int overlay)
{
    return overlay == 24 || overlay == 25 || overlay == 237 || overlay == 238
        || (overlay >= 74 && overlay <= 101) || (overlay >= 205 && overlay <= 232);
}

// Smoothing can replace a CLI tile or reset its display variant.
// Compare the final image with the editor cell captured before the write.
struct MapGenAppearance
{
    WORD tile;
    BYTE sub;
    int alt;

    explicit MapGenAppearance(const CellData& cell)
        : tile(cell.TileIndex), sub(cell.TileSubIndex), alt(cell.Flag.AltIndex) {}

    template<class Choose>
    int FinalAlt(const CellData& cell, bool selection, bool bridge, int altCount, Choose choose) const
    {
        if (bridge || altCount <= 0) return 0;
        if (selection && (tile == cell.TileIndex || (tile == 0xFFFF && cell.TileIndex == 0))
            && sub == cell.TileSubIndex && alt >= 0 && alt <= altCount)
            return alt;
        return choose(0, altCount + 1);
    }
};

struct MapGenChanges
{
    bool ground, overlay;
    bool Any() const { return ground || overlay; }
};

inline constexpr int MapGenMaxEditorLevel = 14;

// Keep the original editor state while the CLI runs. YRM has no representation
// for extended overlays and cannot distinguish implicit from explicit clear land.
struct MapGenSelection
{
    struct Entry
    {
        int tile = 0, sub = 0, level = 0, overlay = -1, overlayData = 0;
        bool selected = false, occupied = false, heightOnly = false, painted = false, ordinarySlope = false;
        bool playerStart = false;

        bool operator==(const Entry&) const = default;
        bool Editable() const { return selected && (!occupied || heightOnly) && overlay < 0; }
        bool CanPlaceObjects() const { return Editable() && !occupied && !tile && !sub; }
        bool Accepts(const MapGenCell& result) const
        {
            // A start can follow the plateau without losing its original surface.
            if (heightOnly)
                return Editable() && tile == result.tile && !sub && !result.sub && result.overlay < 0
                    && result.level >= 0 && result.level <= MapGenMaxEditorLevel;
            if (CanPlaceObjects()) return true;
            if (ordinarySlope && Editable() && !sub)
                return result.overlay < 0 || IsMapGenBridgeDeck(result.overlay);
            // Structures can take the place of ordinary paint. An unused flat
            // must keep its paint, and arbitrary overlays cannot replace it.
            if (painted && Editable() && !sub)
                return result.tile > 0 && (result.overlay < 0 || IsMapGenBridgeDeck(result.overlay));
            // Retained artwork can only gain a bridge deck.
            return Editable() && tile == result.tile && sub == result.sub && level == result.level
                && (result.overlay < 0 || IsMapGenBridgeDeck(result.overlay));
        }
        MapGenChanges Changes(const MapGenCell& result) const
        {
            if (!Accepts(result))
                return {};
            return {tile != result.tile || sub != result.sub || level != result.level,
                    result.overlay >= 0};
        }

        static Entry Read(const CellData& cell, WORD overlay, bool selected, bool occupied,
                          bool protectWaypoints = true, bool painted = false, bool ordinarySlope = false)
        {
            occupied |= cell.Structure >= 0 || cell.Terrain >= 0 || cell.Smudge >= 0
                || cell.Aircraft >= 0 || cell.Unit >= 0 || cell.Infantry[0] >= 0
                || cell.Infantry[1] >= 0 || cell.Infantry[2] >= 0
                || cell.CellTag >= 0 || cell.BaseNode.BasenodeID >= 0 || cell.Tube >= 0
                || (cell.TileIndex != 0xFFFF && cell.TileIndexHiPart != 0)
                || cell.Flag.NotAValidCell || cell.Flag.IsHiddenCell;
            // Multiplayer markers need dry ground. Campaign waypoints are
            // coordinates and may sit on any terrain, including water.
            const int tile = cell.TileIndex == 0xFFFF ? 0 : cell.TileIndex;
            const bool marker = protectWaypoints && cell.Waypoint >= 0;
            const bool lift = marker && selected && !occupied && (!tile || painted) && !cell.TileSubIndex
                && overlay == 0xFFFF && cell.Height <= MapGenMaxEditorLevel;
            return {tile, cell.TileSubIndex, cell.Height, overlay == 0xFFFF ? -1 : overlay,
                    cell.OverlayData, selected, occupied || marker, lift, painted, ordinarySlope};
        }
    };

    MapGenSelection(int width, int height)
        : width(width), height(height), stride(width + height), cells(stride * stride) {}

    bool operator==(const MapGenSelection&) const = default;
    bool Contains(int x, int y) const
    {
        if (x <= 0 || x >= stride) return false;
        const auto [first, last] = EditorYRange(x);
        return y >= first && y <= last;
    }

    // All callers use editor X/Y. In the file, X is editor Y and Y is editor X.
    Entry& At(int x, int y) { return cells[y + x * stride]; }
    const Entry& At(int x, int y) const { return cells[y + x * stride]; }

    void Occupy(int x, int y)
    {
        if (x <= 0 || x >= stride) return;
        const auto [first, last] = EditorYRange(x);
        if (y >= first && y <= last)
        {
            auto& entry = At(x, y);
            entry.occupied = true;
            entry.heightOnly = false;
        }
    }

    template<class Visit>
    void ForEach(Visit visit) const
    {
        for (int x = 1; x < stride; ++x)
        {
            const auto [first, last] = EditorYRange(x);
            for (int y = first; y <= last; ++y)
                visit(x, y);
        }
    }

    bool HasEditableCells() const
    {
        return std::any_of(cells.begin(), cells.end(), [](const Entry& c) { return c.Editable(); });
    }

    void Write(std::ostream& out) const
    {
        const bool hasMarkers = std::any_of(cells.begin(), cells.end(), [](const Entry& c) { return c.heightOnly; });
        const bool starts = std::any_of(cells.begin(), cells.end(), [](const Entry& c) { return c.playerStart; });
        out << "FA2SP_SELECTION\t" << (starts ? 3 : hasMarkers ? 2 : 1) << '\t' << width << '\t' << height << '\t'
            << (2 * width - 1) * height << '\n';
        ForEach([&](int x, int y) {
            const auto& c = At(x, y);
            out << y << '\t' << x << '\t' << c.tile << '\t' << c.sub << '\t' << c.level << '\t'
                << c.overlay << '\t' << c.overlayData << '\t' << int(c.selected) << '\t'
                << (c.playerStart ? 3 : c.heightOnly ? 2 : int(c.occupied)) << '\n';
        });
    }

private:
    // Solve CMapData::IsCoordInMap for editor Y at a fixed editor X.
    std::pair<int, int> EditorYRange(int x) const
    {
        return {1 + std::abs(width - x), (std::min)(width + x - 1, width + 2 * height - x)};
    }

    int width, height, stride;
    std::vector<Entry> cells;
};

MapGenSelection CaptureMapGenSelection(const MapGenTarget& target, bool curve = false);

inline std::set<MapCoord> ReadMapGenMask(std::istream& input, const MapGenSelection& map, bool optional = false)
{
    int count;
    if (!(input >> count) || count < (optional ? 0 : 1))
        throw std::runtime_error("invalid_curve_cell_count");
    std::set<MapCoord> cells;
    for (int i = 0; i < count; ++i)
    {
        MapCoord point;
        if (!(input >> point.Y >> point.X) || !map.Contains(point.X, point.Y) || !cells.insert(point).second)
            throw std::runtime_error("invalid_curve_coordinate");
    }
    return cells;
}

inline MapGenCurve ReadMapGenCurve(std::string reference, const MapGenSelection& map)
{
    MapGenCurve curve;
    std::istringstream input(reference);
    if (!(input >> curve.family >> curve.closed >> curve.length) || curve.length <= 0
        || (curve.family != "cliff" && curve.family != "watercliff" && curve.family != "shore"
            && curve.family != "trail" && curve.family != "highway"))
        throw std::runtime_error("invalid_curve_header");
    curve.cells = ReadMapGenMask(input, map);
    curve.reference = std::move(reference);
    return curve;
}

struct MapGenCurveHistory
{
    MapGenCurve before, after;

    MapGenCurveHistory(const MapGenCurve& from, const MapGenCurve& to) : before(from), after(to)
    {
        // MixedRecord already stores terrain. Keep just the two masks,
        // point order and their original guides across undo/redo.
        before.snapshot.reset();
        after.snapshot.reset();
    }

    const MapGenCurve* Selection(unsigned long long session, bool redo) const
    {
        if (!session || before.historySession != session) return nullptr;
        return redo ? &after : &before;
    }
};

inline bool MapGenCurveHasStart(const MapGenCurve& curve, const MapGenSelection& selection)
{
    return std::any_of(curve.cells.begin(), curve.cells.end(), [&](MapCoord p) {
        return selection.Contains(p.X, p.Y) && selection.At(p.X, p.Y).playerStart;
    });
}

enum class MapGenCurvePick { Whole, Begin, Extend };

class MapGenCurveIndex
{
    struct Piece
    {
        int length;
        std::set<MapCoord> cells;
    };
    struct Entry
    {
        MapGenCurve whole;
        std::vector<Piece> pieces;
    };
    struct Location { size_t curve, piece; };
    std::vector<Entry> entries;
    std::unordered_map<MapCoord, Location> locations;

public:
    void Add(std::string line, const std::shared_ptr<const MapGenSelection>& map)
    {
        std::istringstream input(std::move(line));
        std::string version;
        int count;
        if (!(input >> version >> count) || version != "META1" || count <= 0)
            throw std::runtime_error("invalid_curve_metadata");
        Entry entry;
        for (int i = 0; i < count; ++i)
        {
            int length;
            if (!(input >> length) || length < 0)
                throw std::runtime_error("invalid_curve_piece_length");
            entry.pieces.push_back({length, ReadMapGenMask(input, *map)});
        }
        std::string reference;
        std::getline(input >> std::ws, reference);
        entry.whole = ReadMapGenCurve(std::move(reference), *map);
        entry.whole.snapshot = map;
        size_t covered = 0;
        for (size_t i = 0; i < entry.pieces.size(); ++i)
            for (const auto& p : entry.pieces[i].cells)
            {
                if (!entry.whole.cells.contains(p) || !locations.emplace(p, Location{entries.size(), i}).second)
                    throw std::runtime_error("invalid_curve_piece_coverage");
                ++covered;
            }
        if (covered != entry.whole.cells.size())
            throw std::runtime_error("incomplete_curve_piece_coverage");
        entries.push_back(std::move(entry));
    }

    MapGenError Pick(MapCoord click, MapGenCurvePick mode, MapGenCurve& curve) const
    {
        const bool extend = mode == MapGenCurvePick::Extend;
        const auto hit = locations.find(click);
        if (hit == locations.end())
            return extend ? MapGenError::DifferentCurve : MapGenError::GenFailed;
        const auto [id, last] = hit->second;
        const auto& [whole, pieces] = entries[id];
        if (mode == MapGenCurvePick::Whole)
        {
            if (MapGenCurveHasStart(whole, *whole.snapshot)) return MapGenError::PlayerStartBlocked;
            curve = whole;
            return MapGenError::None;
        }

        MapGenCurve next;
        next.family = whole.family;
        next.snapshot = whole.snapshot;
        size_t lo = last, hi = last;
        bool direct = true, wrap = false;
        if (extend)
        {
            if (curve.rangePoints.empty() || !curve.snapshot
                || (curve.snapshot != whole.snapshot && *curve.snapshot != *whole.snapshot))
                return MapGenError::PatchRejected;
            next.rangePoints = curve.rangePoints;
            const auto first = locations.find(next.rangePoints.front());
            if (first == locations.end() || first->second.curve != id) return MapGenError::DifferentCurve;
            lo = (std::min)(first->second.piece, last);
            hi = (std::max)(first->second.piece, last);
            wrap = whole.closed;
            for (const auto& p : next.rangePoints)
            {
                const auto previous = locations.find(p);
                if (previous == locations.end() || previous->second.curve != id)
                    return MapGenError::DifferentCurve;
                const auto at = previous->second.piece;
                if (whole.closed)
                {
                    direct &= lo <= at && at <= hi;
                    wrap &= at <= lo || hi <= at;
                }
                else
                {
                    lo = (std::min)(lo, at);
                    hi = (std::max)(hi, at);
                }
            }
            // A click back inside an established arc can leave neither
            // route through all prior picks. Keep the previous range.
            if (!direct && !wrap) return MapGenError::None;
        }
        if (direct && wrap)
        {
            // Both routes include the endpoint images. Compare only their interiors.
            long long difference = 0;
            for (size_t i = 0; i < pieces.size(); ++i)
                if (i != lo && i != hi)
                    difference += lo < i && i < hi ? pieces[i].length : -pieces[i].length;
            wrap = difference > 0;
        }
        next.rangePoints.push_back(click);
        for (size_t i = 0; i < pieces.size(); ++i)
            if (wrap ? (i <= lo || hi <= i) : (lo <= i && i <= hi))
            {
                next.cells.insert(pieces[i].cells.begin(), pieces[i].cells.end());
                next.length += pieces[i].length;
            }
        if (MapGenCurveHasStart(next, *next.snapshot)) return MapGenError::PlayerStartBlocked;
        next.closed = whole.closed && next.cells.size() == whole.cells.size();
        std::ostringstream reference;
        reference << "RANGE1 " << next.cells.size();
        for (const auto& p : next.cells) reference << ' ' << p.Y << ' ' << p.X;
        next.reference = reference.str();
        curve = std::move(next);
        return MapGenError::None;
    }
};

// Terrain keys encode editor coordinates, independently of CTerrainData's Y/X field order.
inline std::string MapGenTerrainKey(int x, int y)
{
    return std::to_string(1000 * x + y);
}

inline void WriteMapGenTerrain(CINIExt& ini, int x, int y, const char* type)
{
    const auto key = MapGenTerrainKey(x, y);
    ini.WriteString("Terrain", key.c_str(), type);
}

inline bool MatchesMapGenTerrain(CINI& ini, int x, int y, const char* type)
{
    const auto key = MapGenTerrainKey(x, y);
    const auto value = ini.GetString("Terrain", key.c_str());
    return _stricmp(value.GetString(), type) == 0;
}

inline std::string MapGenPatchLocation(const char* code, int x, int y)
{
    return std::string(code) + " at (" + std::to_string(x) + "," + std::to_string(y) + ")";
}


inline const CTileBlockClass* MapGenTileFrame(const CTileTypeClass& image, int sub)
{
    if (!image.TileBlockDatas || sub < 0 || sub >= image.TileBlockCount
        || sub >= static_cast<int>(image.Width) * image.Height)
        return nullptr;
    const auto& frame = image.TileBlockDatas[sub];
    return frame.ImageData ? &frame : nullptr;
}

inline bool IsMapGenOrdinarySlope(const CTileTypeClass& image, int rampBase)
{
    if (rampBase < 0 || image.TileSet != rampBase || image.Width != 1 || image.Height != 1 || image.TileBlockCount != 1)
        return false;
    const auto* frame = MapGenTileFrame(image, 0);
    return frame && frame->RampType && !frame->Height;
}

inline bool IsMapGenPaint(const CTileTypeClass& image, const std::set<int>& floorSets)
{
    if (image.Width != 1 || image.Height != 1 || image.TileBlockCount != 1 || !floorSets.contains(image.TileSet))
        return false;
    const auto* frame = MapGenTileFrame(image, 0);
    return frame && !frame->Height && !frame->RampType;
}

template<class FindReplacement>
bool CheckMapGenFootprint(CMapData& map, const CTileTypeClass* type, int x, int y,
                          const MapGenCell& image, bool original,
                          const FindReplacement& findReplacement, std::string& reason)
{
    if (image.tile == 0xFFFF)
        return true;
    const auto* frame = type ? MapGenTileFrame(*type, image.sub) : nullptr;
    if (!frame)
    {
        if (original)
            return true;
        reason = MapGenPatchLocation("missing_tmp_frame", x, y);
        return false;
    }

    // TMP sub-indices run along the game's X axis, which is editor Y.
    const int anchorX = x - image.sub / type->Width;
    const int anchorY = y - image.sub % type->Width;
    const int datum = image.level - frame->Height;
    bool retainedOutside = false;
    bool changedInside = false;
    for (int sub = 0; sub < type->TileBlockCount; ++sub)
    {
        const auto* part = MapGenTileFrame(*type, sub);
        if (!part)
            continue;
        const int px = anchorX + sub / type->Width;
        const int py = anchorY + sub % type->Width;
        if (!map.IsCoordInMap(px, py))
            continue;
        const auto* replacement = findReplacement(px, py);
        const auto& current = *map.GetCellAt(px, py);
        const int level = datum + part->Height;
        const bool oldMatches = current.TileIndex == image.tile && current.TileSubIndex == sub
            && current.Height == level;
        const bool matches = replacement ? replacement->tile == image.tile && replacement->sub == sub
            && replacement->level == level : oldMatches;
        if (!original && !matches)
        {
            reason = MapGenPatchLocation("tmp_footprint_mismatch", px, py);
            return false;
        }
        retainedOutside |= !replacement && matches;
        changedInside |= replacement && !matches && oldMatches;
    }
    if (original && retainedOutside && changedInside)
    {
        reason = MapGenPatchLocation("selection_splits_existing_tmp", anchorX, anchorY);
        return false;
    }
    return true;
}

template<class Write, class Restore>
bool WriteMapGenTransaction(Write&& write, Restore&& restore, std::string& reason)
{
    try
    {
        write();
    }
    catch (const std::exception& error)
    {
        restore();
        reason = error.what();
        return false;
    }
    catch (...)
    {
        restore();
        reason = "An unexpected error interrupted the map write";
        return false;
    }
    if (!reason.empty())
    {
        restore();
        return false;
    }
    return true;
}

struct GeneratedMap
{
    struct Object { MapCoord coords; std::string type; };
    std::vector<Object> structures, trees;
    std::vector<MapGenCell> cells;
    int stride = 0;
};

// The curve command may replace retained TMP artwork, but only inside its
// explicit mask. Check the complete YRM before granting that exception.
inline void ValidateMapGenRedraw(const GeneratedMap& result, const MapGenSelection& original,
                                 const MapGenTarget& target)
{
    if (!target.mask || !result.trees.empty() || !result.structures.empty())
        throw std::runtime_error("invalid_curve_patch");
    bool changed = false;
    original.ForEach([&](int x, int y) {
        const auto& old = original.At(x, y);
        const auto& cell = result.cells.at(y + x * result.stride);
        // Extended overlays cannot be represented in the byte plane.
        const int overlay = old.overlay >= 255 ? -1 : old.overlay;
        if (cell.overlay != overlay || (overlay >= 0 && cell.overlayData != old.overlayData))
            throw std::runtime_error(MapGenPatchLocation("curve_changes_overlay", x, y));
        if (old.tile == cell.tile && old.sub == cell.sub && old.level == cell.level) return;
        if (!target.Contains(x, y) || !old.Editable() || old.occupied || old.heightOnly)
            throw std::runtime_error(MapGenPatchLocation("curve_changes_protected_cell", x, y));
        changed = true;
    });
    if (!changed) throw std::runtime_error("curve_unchanged");
}

// The host keeps the survey and the accepted delta on the child pipe.
// A result file can veto publication but cannot enlarge this receipt.
class MapGenRedrawReceipt final
{
    std::map<MapCoord, MapGenCell> frames;
    MapGenCurve trace;
    static std::vector<int> Guide(const MapGenCurve& curve)
    {
        const auto tag = curve.reference.find("CURVE1");
        if (tag == std::string::npos) throw std::runtime_error("missing_curve_guide");
        std::istringstream in(curve.reference.substr(tag + 6));
        std::vector<int> values;
        while (!(in >> std::ws).eof())
        {
            int field;
            if (!(in >> field)) throw std::runtime_error("invalid_curve_guide");
            values.push_back(field);
        }
        // Datum, count, two four-field sockets, then the original stations.
        if (values.size() < 10 || values[1] < 2 || (values.size() - 10) % 2 ||
            (values.size() - 10) / 2 != size_t(values[1]))
            throw std::runtime_error("incomplete_curve_guide");
        return values;
    }
public:
    MapGenRedrawReceipt(const std::string& output, const MapGenSelection& map, const MapGenCurve& prior)
    {
        std::istringstream lines(output);
        std::string line;
        std::set<MapCoord> released, permit, margins;
        bool opened = false, closed = false;
        while (std::getline(lines, line))
        {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.starts_with("NG_SCOPE1 "))
            {
                std::istringstream in(line.substr(10));
                if (opened || ReadMapGenMask(in, map) != prior.cells)
                    throw std::runtime_error("foreign_curve_scope");
                released = ReadMapGenMask(in, map);
                permit = ReadMapGenMask(in, map);
                margins = ReadMapGenMask(in, map, true);
                if (!(in >> std::ws).eof()) throw std::runtime_error("invalid_curve_scope");
                for (const auto& p : released)
                    if (!prior.cells.contains(p) || !permit.contains(p))
                        throw std::runtime_error("foreign_curve_release");
                opened = true;
            }
            else if (line.starts_with("NG_SEAL1 "))
            {
                std::istringstream in(line.substr(9));
                int count;
                if (!opened || closed || !(in >> count) || count <= 0)
                    throw std::runtime_error("invalid_curve_seal");
                for (int i = 0; i < count; ++i)
                {
                    MapCoord p;
                    MapGenCell cell;
                    if (!(in >> p.Y >> p.X >> cell.tile >> cell.sub >> cell.level)
                        || (!permit.contains(p) && !margins.contains(p))
                        || (prior.cells.contains(p) && !released.contains(p))
                        || !frames.emplace(p, cell).second)
                        throw std::runtime_error("curve_outside_survey");
                    const auto& old = map.At(p.X, p.Y);
                    if (!old.Editable() || old.occupied || old.heightOnly || old.playerStart)
                        throw std::runtime_error("curve_protected_frame");
                }
                std::string reference;
                std::getline(in >> std::ws, reference);
                trace = ReadMapGenCurve(std::move(reference), map);
                const auto baseline = Guide(trace);
                if (trace.family != prior.family || trace.closed != prior.closed ||
                    (!prior.reference.starts_with("RANGE1 ") && Guide(prior) != baseline))
                    throw std::runtime_error("curve_identity_changed");
                for (const auto& p : prior.cells)
                    if (released.contains(p) ? !frames.contains(p) : !trace.cells.contains(p))
                        throw std::runtime_error("incomplete_curve_release");
                for (const auto& p : trace.cells)
                    if (!(prior.cells.contains(p) && !released.contains(p)) &&
                        (!permit.contains(p) || !frames.contains(p)))
                        throw std::runtime_error("curve_outside_native_permit");
                closed = true;
            }
        }
        if (!closed) throw std::runtime_error("missing_curve_receipt");
    }
    MapGenCurve Trace() const { return trace; }
    std::set<MapCoord> Mask() const
    {
        std::set<MapCoord> cells;
        for (const auto& row : frames) cells.insert(row.first);
        return cells;
    }
    void Check(const GeneratedMap& result, const MapGenTarget& target) const
    {
        if (!target.mask || target.mask->size() != frames.size())
            throw std::runtime_error("curve_mask_mismatch");
        for (const auto& [p, expected] : frames)
        {
            const auto& cell = result.cells.at(p.Y + p.X * result.stride);
            if (!target.Contains(p.X, p.Y) || cell.tile != expected.tile || cell.sub != expected.sub ||
                cell.level != expected.level)
                throw std::runtime_error(MapGenPatchLocation("curve_receipt_mismatch", p.X, p.Y));
        }
    }
};

// Only the two generator commands can consume a completed job. A decoded
// GeneratedMap remains useful for inspection but grants no editor access.
class MapGenPublication final
{
public:
    static MapGenError Run(const MapGenRequest&, int, int, int, int, std::string*);
    static MapGenError RunCurve(MapGenCurve&, std::optional<MapCoord>, int, unsigned,
                                std::string*, MapGenCurvePick = MapGenCurvePick::Whole);
private:
    // The only constructor runs the command. Bind the scope, original
    // snapshot, curve and decoded result for the entire transaction.
    struct Completed final
    {
        const std::shared_ptr<const MapGenSelection> original;
        const std::optional<MapGenCurve> previous;
        const std::optional<MapGenRedrawReceipt> receipt;
        const GeneratedMap result;
        const MapGenRequest request;
        const MapGenTarget target;
        Completed(const std::filesystem::path&, std::shared_ptr<const MapGenSelection>,
                  MapGenRequest, int width, int height, MapGenTarget,
                  const MapGenCurve* = nullptr, int wave = 0);
        Completed(const Completed&) = delete;
        Completed& operator=(const Completed&) = delete;
    };
    static MapGenError Apply(const Completed&, std::string*, MapGenCurve* = nullptr);
};
