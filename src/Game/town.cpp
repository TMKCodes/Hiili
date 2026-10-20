#include "town.hpp"

#include "Game/building.hpp"
#include "Game/cooking.hpp"
#include "Game/crafting.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Tomulo {
    namespace Town {
        namespace {
            constexpr float WallLift = Tomulo::Building::StoreyHeight * 0.5f;
            constexpr float PlankLift = 0.06f;
            // A plank lid on the walls: the wall top is one storey up, and the plank is 0.12 m thick.
            constexpr float RoofLift = Tomulo::Building::StoreyHeight + PlankLift;
            // Furniture stands on the plank floor (planks are 0.12 m thick, their center at PlankLift).
            constexpr float OnFloor = 0.12f;
            constexpr float WalkSpeed = 1.1f;
            // 0 sits each piece on the ground under it. A shared number is one floor.
            int pieceSeat = 0;

            void add(std::vector<Piece>& out, std::string asset, float x, float z, float yaw, float lift, float pitch = 0.0f) {
                out.push_back(Piece{std::move(asset), x, z, yaw, lift, pieceSeat, pitch});
            }

            std::string woodId(const char* piece, const char* wood) { return std::string(piece) + "_" + wood; }

            // A gable over a house of `width` by `depth` floor planks and `storeys` floors. Roof boards climb from
            // each eave to a ridge along Z, and a beam sits on the peak. The flat planks under it stay, as the
            // ceiling. A board rises toward its local +Z; yaw 90 climbs toward +X and yaw 270 toward -X. The gable
            // is the ends of those boards. Under an upper course the triangle would be open, so each end gets the
            // same boards again, two to a square, down to the wall. Pitch 180 is the other half of that square.
            void gable(std::vector<Piece>& out, float cx, float cz, int width, int depth, int storeys, const char* wood) {
                const float halfW = static_cast<float>(width) * 0.5f;
                const int courses = (width + 1) / 2;
                // The top ceiling plank is 0.12 thick, so the roof sits on top of it.
                const float seat = static_cast<float>(storeys) * Tomulo::Building::StoreyHeight + 0.12f;
                const float rise = Tomulo::Building::StairRise;
                const std::string board = woodId("roof", wood);
                for (int iz = 0; iz < depth; iz++) {
                    const float z = cz + (static_cast<float>(iz) - (static_cast<float>(depth) - 1.0f) * 0.5f);
                    for (int course = 0; course < courses; course++) {
                        const float lift = seat + (static_cast<float>(course) + 0.5f) * rise;
                        const float step = static_cast<float>(course);
                        add(out, board, cx - halfW + step, z, 90.0f, lift);
                        add(out, board, cx + halfW - step, z, 270.0f, lift);
                    }
                }
                if (depth >= 2) {
                    const int ends[2] = {0, depth - 1};
                    for (int end : ends) {
                        const float z = cz + (static_cast<float>(end) - (static_cast<float>(depth) - 1.0f) * 0.5f);
                        for (int course = 1; course < courses; course++) {
                            const float step = static_cast<float>(course);
                            const float xLeft = cx - halfW + step;
                            const float xRight = cx + halfW - step;
                            for (int row = 0; row < course; row++) {
                                const float lift = seat + (static_cast<float>(row) + 0.5f) * rise;
                                add(out, board, xLeft, z, 90.0f, lift);
                                add(out, board, xLeft, z, 90.0f, lift, 180.0f);
                                add(out, board, xRight, z, 270.0f, lift);
                                add(out, board, xRight, z, 270.0f, lift, 180.0f);
                            }
                        }
                    }
                }
                const float peak = seat + static_cast<float>(courses) * rise + 0.14f;
                const float half = static_cast<float>(depth) * 0.5f;
                const float zEnd = cz + half;
                float at = cz - half + 1.0f;
                for (int guard = 0; guard < 10; guard++) {
                    if (at + 1.0f > zEnd) {
                        at = zEnd - 1.0f;
                    }
                    add(out, woodId("beam", wood), cx, at, 90.0f, peak);
                    if (at + 1.0f >= zEnd - 0.01f) {
                        break;
                    }
                    at += 2.0f;
                }
            }

            // One tread of the flight that leaves `storey`. A plank is the half-way landing; a stair rises toward +Z
            // of its own yaw. The ceiling over every tread stays open: a step up lifts the whole body, and the head
            // needs that room from the first step, not only the last.
            struct Tread {
                int ix;
                int iz;
                float yaw;
                float lift;
                bool plank;
            };

            // Two storeys use a switchback against the back-left, clear of the door. A three-storey tower is only
            // three wide, so the upper flight is an L on the other side of the room: the same cells again would
            // fill the shaft at the next floor and stop the climb halfway. A wider house, were it three storeys,
            // mirrors the switchback onto the opposite wall.
            void flight(int storey, int width, int depth, int floors, bool facePlusZ, Tread* out, int& count) {
                count = 0;
                if (floors < 2 || width < 3 || depth < 3 || storey < 0 || storey >= floors - 1) {
                    return;
                }
                const int dir = facePlusZ ? 1 : -1;
                const int row0 = facePlusZ ? 0 : depth - 1;
                const int row1 = row0 + dir;
                const int row2 = row0 + 2 * dir;
                const float floorY = static_cast<float>(storey) * Tomulo::Building::StoreyHeight + OnFloor;
                const float rise = Tomulo::Building::StairRise;
                const float yawBack = dir > 0 ? 180.0f : 0.0f;
                const float yawFront = dir > 0 ? 0.0f : 180.0f;
                auto push = [&](int ix, int iz, float yaw, float lift, bool plank) {
                    out[count++] = Tread{ix, iz, yaw, lift, plank};
                };
                if (width < 4 && floors >= 3) {
                    if ((storey % 2) == 0) {
                        push(0, row1, yawBack, floorY + 0.5f * rise, false);
                        push(0, row0, yawBack, floorY + 1.5f * rise, false);
                        push(1, row0, 90.0f, floorY + 2.5f * rise, false);
                        push(2, row0, 90.0f, floorY + 3.5f * rise, false);
                    } else {
                        push(2, row1, yawFront, floorY + 0.5f * rise, false);
                        push(2, row2, yawFront, floorY + 1.5f * rise, false);
                        push(1, row2, 270.0f, floorY + 2.5f * rise, false);
                        push(0, row2, 270.0f, floorY + 3.5f * rise, false);
                    }
                    return;
                }
                int ax = 0;
                int bx = width >= 4 ? 1 : 2;
                if (width >= 4 && (storey % 2) == 1) {
                    ax = width - 1;
                    bx = width - 2;
                }
                push(ax, row1, yawBack, floorY + 0.5f * rise, false);
                push(ax, row0, yawBack, floorY + 1.5f * rise, false);
                const float land = floorY + 2.0f * rise - PlankLift;
                push(bx, row0, 0.0f, land, true);
                if (width < 4) {
                    push(1, row0, 0.0f, land, true);
                }
                push(bx, row1, yawFront, floorY + 2.5f * rise, false);
                push(bx, row2, yawFront, floorY + 3.5f * rise, false);
            }

            bool stairHole(int ix, int iz, int width, int depth, int storey, int floors, bool facePlusZ) {
                Tread treads[8];
                int count = 0;
                flight(storey, width, depth, floors, facePlusZ, treads, count);
                for (int i = 0; i < count; i++) {
                    if (treads[i].ix == ix && treads[i].iz == iz) {
                        return true;
                    }
                }
                return false;
            }

            // The first tread is one low step above the floor, and the last tread is the next floor.
            void interiorStairs(std::vector<Piece>& out, float cx, float cz, int width, int depth, int floors, const char* wood, bool facePlusZ) {
                if (floors < 2 || width < 3 || depth < 3) {
                    return;
                }
                auto floorX = [&](int i) { return cx + (static_cast<float>(i) - (static_cast<float>(width) - 1.0f) * 0.5f); };
                auto floorZ = [&](int i) { return cz + (static_cast<float>(i) - (static_cast<float>(depth) - 1.0f) * 0.5f); };
                for (int storey = 0; storey < floors - 1; storey++) {
                    Tread treads[8];
                    int count = 0;
                    flight(storey, width, depth, floors, facePlusZ, treads, count);
                    for (int i = 0; i < count; i++) {
                        const Tread& tread = treads[i];
                        add(out, woodId(tread.plank ? "plank" : "stairs", wood), floorX(tread.ix), floorZ(tread.iz), tread.yaw, tread.lift);
                    }
                }
            }

            // Which row of a wide house gets the door into the stair hall. It is never a stair cell: the flight
            // takes the back three rows, and the door is the next one toward the front.
            int sideDoorRow(int depth, int floors, bool facePlusZ) {
                const int dir = facePlusZ ? 1 : -1;
                const int back = facePlusZ ? 0 : depth - 1;
                const int front = facePlusZ ? depth - 1 : 0;
                auto stair = [&](int iz) {
                    if (floors < 2) {
                        return false;
                    }
                    for (int step = 0; step < 3; step++) {
                        if (iz == back + step * dir) {
                            return true;
                        }
                    }
                    return false;
                };
                const int preferred = floors >= 2 ? back + 3 * dir : front - dir;
                if (preferred >= 0 && preferred < depth && !stair(preferred)) {
                    return preferred;
                }
                for (int step = 0; step < depth; step++) {
                    const int iz = front - step * dir;
                    if (iz >= 0 && iz < depth && !stair(iz)) {
                        return iz;
                    }
                }
                return front;
            }

            // A wide house has a wall just past the stair, with a door, so the stair is its own room. One five
            // planks deep or more also walls off the back two rows of the main room, with a door. Eleven planks
            // wide, and not as deep as the hall, splits the main room once more. E opens those doors. The stair
            // wall stops at the stair columns, and no door is on a tread.
            void interiorRooms(std::vector<Piece>& out, float cx, float cz, int width, int depth, int floors, const char* wood, bool facePlusZ) {
                if (width < 7 || depth < 4) {
                    return;
                }
                auto floorX = [&](int i) { return cx + (static_cast<float>(i) - (static_cast<float>(width) - 1.0f) * 0.5f); };
                auto floorZ = [&](int i) { return cz + (static_cast<float>(i) - (static_cast<float>(depth) - 1.0f) * 0.5f); };
                const int dir = facePlusZ ? 1 : -1;
                const int back = facePlusZ ? 0 : depth - 1;
                const float splitX = 0.5f * (floorX(1) + floorX(2));
                const int doorRow = sideDoorRow(depth, floors, facePlusZ);
                const bool cross = depth >= 5;
                const int crossNear = back + dir;
                const int crossFar = back + 2 * dir;
                const int crossDoor = width / 2;
                const bool extra = width >= 11 && depth <= 7;
                const float splitLong = extra ? 0.5f * (floorX(6) + floorX(7)) : 0.0f;
                const int front = facePlusZ ? depth - 1 : 0;
                const int longRow = front - dir;
                for (int storey = 0; storey < floors; storey++) {
                    const float lift = WallLift + static_cast<float>(storey) * Tomulo::Building::StoreyHeight;
                    for (int iz = 0; iz < depth; iz++) {
                        const bool opening = iz == doorRow;
                        add(out, woodId(opening ? "door" : "wall", wood), splitX, floorZ(iz), 90.0f, lift);
                    }
                    if (cross && crossNear >= 0 && crossFar >= 0 && crossNear < depth && crossFar < depth) {
                        const float splitZ = 0.5f * (floorZ(crossNear) + floorZ(crossFar));
                        for (int ix = 2; ix < width; ix++) {
                            const bool opening = ix == crossDoor || (extra && ix == width - 3);
                            add(out, woodId(opening ? "door" : "wall", wood), floorX(ix), splitZ, 0.0f, lift);
                        }
                    }
                    if (extra && longRow >= 0 && longRow < depth) {
                        for (int iz = 0; iz < depth; iz++) {
                            const bool opening = iz == longRow;
                            add(out, woodId(opening ? "door" : "wall", wood), splitLong, floorZ(iz), 90.0f, lift);
                        }
                    }
                }
            }

            // width and depth are how many floor planks. The door is in the middle of the ground floor and opens
            // inward: a door's leaf swings toward its local -Z (Building::DoorSwing). facePlusZ puts that door on the
            // +Z wall. Upper floors have a window there. Odd widths meet in a ridge. A house of seven is wide enough
            // for rooms (interiorRooms). storeys is 1, 2 or 3. The ceiling of one floor is the floor of the next,
            // except over the stair well.
            void house(std::vector<Piece>& out, float cx, float cz, int width, int depth, int storeys, const char* wood, bool facePlusZ) {
                const int floors = storeys < 1 ? 1 : (storeys > 3 ? 3 : storeys);
                const float face = facePlusZ ? 1.0f : -1.0f;
                const float halfW = static_cast<float>(width) * 0.5f;
                const float halfD = static_cast<float>(depth) * 0.5f;
                const float front = cz + halfD * face;
                const float back = cz - halfD * face;
                const float doorYaw = facePlusZ ? 0.0f : 180.0f;
                const int doorAt = width / 2;
                auto floorX = [&](int i) { return cx + (static_cast<float>(i) - (static_cast<float>(width) - 1.0f) * 0.5f); };
                auto floorZ = [&](int i) { return cz + (static_cast<float>(i) - (static_cast<float>(depth) - 1.0f) * 0.5f); };
                for (int storey = 0; storey < floors; storey++) {
                    const float lift = static_cast<float>(storey) * Tomulo::Building::StoreyHeight;
                    for (int i = 0; i < width; i++) {
                        const float x = floorX(i);
                        const bool middle = i == doorAt;
                        const bool door = storey == 0 && middle;
                        // A wide front has a window at each end as well as over the door. Eleven planks wide adds two more.
                        const bool endLight = width >= 7 && (i == 0 || i == width - 2 || (width >= 11 && (i == 3 || i == width - 4)));
                        add(out, woodId(door ? "door" : ((middle || endLight) ? "window" : "wall"), wood), x, front, door ? doorYaw : 0.0f, WallLift + lift);
                        add(out, woodId(middle ? "window" : "wall", wood), x, back, 0.0f, WallLift + lift);
                    }
                    for (int side = -1; side <= 1; side += 2) {
                        const float x = cx + halfW * static_cast<float>(side);
                        for (int i = 0; i < depth; i++) {
                            add(out, woodId("wall", wood), x, floorZ(i), 90.0f, WallLift + lift);
                        }
                    }
                    for (int iz = 0; iz < depth; iz++) {
                        for (int ix = 0; ix < width; ix++) {
                            if (storey == 0) {
                                add(out, woodId("plank", wood), floorX(ix), floorZ(iz), 0.0f, PlankLift);
                            }
                            if (storey == floors - 1 || !stairHole(ix, iz, width, depth, storey, floors, facePlusZ)) {
                                add(out, woodId("plank", wood), floorX(ix), floorZ(iz), 0.0f, RoofLift + lift);
                            }
                        }
                    }
                }
                interiorStairs(out, cx, cz, width, depth, floors, wood, facePlusZ);
                interiorRooms(out, cx, cz, width, depth, floors, wood, facePlusZ);
                gable(out, cx, cz, width, depth, floors, wood);
            }

            // An open stall: four posts and a low plank roof, with a table and goods under it.
            void stall(std::vector<Piece>& out, float cx, float cz, const char* wood) {
                const float corner = 1.5f;
                add(out, woodId("pillar", wood), cx - corner, cz - corner, 0.0f, 1.3f);
                add(out, woodId("pillar", wood), cx + corner, cz - corner, 0.0f, 1.3f);
                add(out, woodId("pillar", wood), cx - corner, cz + corner, 0.0f, 1.3f);
                add(out, woodId("pillar", wood), cx + corner, cz + corner, 0.0f, 1.3f);
                for (int iz = -1; iz <= 1; iz++) {
                    for (int ix = -1; ix <= 1; ix++) {
                        add(out, woodId("plank", wood), cx + static_cast<float>(ix), cz + static_cast<float>(iz), 0.0f, 2.66f);
                    }
                }
                add(out, woodId("table", wood), cx, cz, 0.0f, OnFloor + 0.39f);
                add(out, woodId("crate", wood), cx - 1.0f, cz - 0.25f, 0.0f, OnFloor + 0.5f);
                add(out, woodId("barrel", wood), cx + 1.0f, cz - 0.25f, 0.0f, OnFloor + 0.45f);
                add(out, woodId("shelf", wood), cx, cz + 1.0f, 0.0f, OnFloor + 0.5f);
                add(out, woodId("lantern", wood), cx - corner, cz - corner - 0.5f, 0.0f, 0.225f);
            }

            void furnishHouse(std::vector<Piece>& out, float cx, float cz, int width, int depth, int floors, const char* wood, bool facePlusZ) {
                const float face = facePlusZ ? 1.0f : -1.0f;
                const float halfW = static_cast<float>(width) * 0.5f;
                const float halfD = static_cast<float>(depth) * 0.5f;
                const float back = cz - halfD * face;
                const float front = cz + halfD * face;
                auto floorX = [&](int i) { return cx + (static_cast<float>(i) - (static_cast<float>(width) - 1.0f) * 0.5f); };
                auto floorZ = [&](int i) { return cz + (static_cast<float>(i) - (static_cast<float>(depth) - 1.0f) * 0.5f); };
                const int backRow = facePlusZ ? 0 : depth - 1;
                const int frontRow = facePlusZ ? depth - 1 : 0;
                if (width >= 7) {
                    // The bed is in the back room, on the right, upstairs when there is an upstairs. The barrel is on
                    // the ground in that room, clear of the bed. A stool sits in the stair hall and one in the front room.
                    const int bedFloor = floors >= 3 ? floors - 1 : (floors >= 2 ? 1 : 0);
                    const float bedLift = OnFloor + static_cast<float>(bedFloor) * Tomulo::Building::StoreyHeight + 0.275f;
                    const float bx = 0.5f * (floorX(width - 2) + floorX(width - 1));
                    add(out, woodId("bed", wood), bx, floorZ(backRow), 90.0f, bedLift);
                    add(out, woodId("barrel", wood), floorX(width >= 11 ? 3 : 2), floorZ(backRow), 0.0f, OnFloor + 0.45f);
                    add(out, woodId("stool", wood), floorX(0), floorZ(frontRow), 0.0f, OnFloor + 0.24f);
                    add(out, woodId("stool", wood), floorX(width - 2), floorZ(frontRow), 0.0f, OnFloor + 0.24f);
                } else if (floors >= 2) {
                    // The bed is on a floor the stair well does not take. A tower's upper flight uses the front, so
                    // the bed is on the top floor against the back, and the barrel stays out of the ground flight.
                    const bool tower = floors >= 3 && width < 4;
                    const bool topBed = floors >= 3;
                    const float bedLift = OnFloor + static_cast<float>(topBed ? floors - 1 : 1) * Tomulo::Building::StoreyHeight + 0.275f;
                    if (width >= 4) {
                        // A third storey puts the upper flight on the right, so the bed moves to the top floor on the left.
                        const int i0 = topBed ? 0 : width - 2;
                        const int i1 = topBed ? 1 : width - 1;
                        const float bx = 0.5f * (floorX(i0) + floorX(i1));
                        add(out, woodId("bed", wood), bx, floorZ(backRow), 90.0f, bedLift);
                    } else if (tower) {
                        const float bx = 0.5f * (floorX(0) + floorX(1));
                        add(out, woodId("bed", wood), bx, floorZ(backRow), 90.0f, bedLift);
                    } else {
                        const float bx = 0.5f * (floorX(0) + floorX(1));
                        add(out, woodId("bed", wood), bx, floorZ(frontRow), 90.0f, bedLift);
                    }
                    add(out, woodId("stool", wood), cx, cz, 0.0f, OnFloor + 0.24f);
                    const int barrelX = tower ? 0 : width - 1;
                    const int barrelRow = tower ? frontRow : backRow;
                    add(out, woodId("barrel", wood), floorX(barrelX), floorZ(barrelRow), 0.0f, OnFloor + 0.45f);
                } else {
                    add(out, woodId("bed", wood), cx, back + 0.75f * face, 90.0f, OnFloor + 0.275f);
                    add(out, woodId("stool", wood), cx + 0.75f, cz, 0.0f, OnFloor + 0.24f);
                    add(out, woodId("barrel", wood), cx - 0.75f, cz, 0.0f, OnFloor + 0.45f);
                }
                add(out, woodId("lantern", wood), cx - halfW - 0.5f, front + 0.5f * face, 0.0f, 0.225f);
            }

            // The crafting table and the chest sit against the back wall, in the back room of a wide hall, near the
            // middle so a 4 m reach stays close to the side walls. The same places on one storey and two, so where
            // people walk can stay clear of both. The chest stays the first chest in the village.
            void furnishHall(std::vector<Piece>& out, float cx, float cz, int width, int depth, int floors, bool facePlusZ, const char* wood) {
                const float face = facePlusZ ? 1.0f : -1.0f;
                const float halfD = static_cast<float>(depth) * 0.5f;
                const float back = cz - face * (halfD - 0.75f);
                const float front = cz + face * (halfD - 1.0f);
                // On a wide hall the table and the chest sit to the right of the back-room door, so the way in stays open.
                const float tableX = width >= 7 ? cx + 1.0f : (floors >= 2 ? cx + 0.5f : cx - 1.0f);
                const float chestX = width >= 7 ? cx + 2.5f : (floors >= 2 ? cx + 2.0f : cx + 1.25f);
                const float lanternX = width >= 7 ? cx - 1.0f : (floors >= 2 ? cx + 1.25f : cx - 1.5f);
                add(out, Tomulo::Crafting::TableAsset, tableX, back, 0.0f, OnFloor + 0.45f);
                add(out, woodId("chest", wood), chestX, back, 0.0f, OnFloor + 0.4f);
                add(out, woodId("bench", wood), width >= 7 ? cx + 1.5f : cx, front, 0.0f, OnFloor + 0.225f);
                if (width >= 7) {
                    auto floorX = [&](int i) { return cx + (static_cast<float>(i) - (static_cast<float>(width) - 1.0f) * 0.5f); };
                    auto floorZ = [&](int i) { return cz + (static_cast<float>(i) - (static_cast<float>(depth) - 1.0f) * 0.5f); };
                    const int frontRow = facePlusZ ? depth - 1 : 0;
                    add(out, woodId("barrel", wood), floorX(width - 1), floorZ(frontRow), 0.0f, OnFloor + 0.45f);
                } else {
                    add(out, woodId("barrel", wood), cx + 1.25f, cz, 0.0f, OnFloor + 0.45f);
                }
                add(out, woodId("lantern", wood), lanternX, back, 0.0f, OnFloor + 0.225f);
            }

            void furnishWorkshop(std::vector<Piece>& out, float cx, float cz, int width, int depth, int floors, bool facePlusZ, const char* wood) {
                const float face = facePlusZ ? 1.0f : -1.0f;
                const float halfD = static_cast<float>(depth) * 0.5f;
                const float back = cz - face * (halfD - 0.75f);
                const float front = cz + face * (halfD + 0.5f);
                auto floorX = [&](int i) { return cx + (static_cast<float>(i) - (static_cast<float>(width) - 1.0f) * 0.5f); };
                auto floorZ = [&](int i) { return cz + (static_cast<float>(i) - (static_cast<float>(depth) - 1.0f) * 0.5f); };
                // The plinth is the first one. The shrine's plinth, if this village has one, comes later.
                if (width >= 7) {
                    const float backZ = cz - face * (halfD - 0.75f);
                    const int frontRow = facePlusZ ? depth - 1 : 0;
                    const int dir = facePlusZ ? 1 : -1;
                    const int shelfRow = frontRow - dir;
                    add(out, woodId("plinth", wood), cx, backZ, 0.0f, 0.45f);
                    add(out, woodId("crate", wood), floorX(width - 1), floorZ(frontRow), 0.0f, OnFloor + 0.5f);
                    const int row = shelfRow >= 0 && shelfRow < depth ? shelfRow : frontRow;
                    add(out, woodId("shelf", wood), floorX(width - 3), floorZ(row), 0.0f, OnFloor + 0.5f);
                } else if (floors >= 2) {
                    const int backRow = facePlusZ ? 0 : depth - 1;
                    const int frontRow = facePlusZ ? depth - 1 : 0;
                    add(out, woodId("plinth", wood), floorX(width - 1), floorZ(backRow), 0.0f, 0.45f);
                    add(out, woodId("crate", wood), floorX(0), floorZ(frontRow), 0.0f, OnFloor + 0.5f);
                } else {
                    add(out, woodId("plinth", wood), cx, back, 0.0f, 0.45f);
                    add(out, woodId("crate", wood), cx + 0.75f, cz, 0.0f, OnFloor + 0.5f);
                }
                if (width < 7) {
                    add(out, woodId("shelf", wood), cx, cz, 0.0f, OnFloor + 0.5f);
                }
                add(out, woodId("lantern", wood), cx - 1.0f, front, 0.0f, 0.225f);
            }

            void furnishBarn(std::vector<Piece>& out, float cx, float cz, int width, int depth, bool facePlusZ, const char* wood) {
                const float face = facePlusZ ? 1.0f : -1.0f;
                const float halfD = static_cast<float>(depth) * 0.5f;
                const float front = cz + face * (halfD + 0.5f);
                if (width >= 7) {
                    auto floorX = [&](int i) { return cx + (static_cast<float>(i) - (static_cast<float>(width) - 1.0f) * 0.5f); };
                    auto floorZ = [&](int i) { return cz + (static_cast<float>(i) - (static_cast<float>(depth) - 1.0f) * 0.5f); };
                    const int backRow = facePlusZ ? 0 : depth - 1;
                    const int frontRow = facePlusZ ? depth - 1 : 0;
                    // One crate in the side room. The main room keeps its crates off the doorway and off the dividing wall.
                    add(out, woodId("crate", wood), floorX(0), floorZ(frontRow), 0.0f, OnFloor + 0.5f);
                    add(out, woodId("crate", wood), floorX(width - 2), floorZ(frontRow), 0.0f, OnFloor + 0.5f);
                    add(out, woodId("barrel", wood), floorX(width - 1), floorZ(backRow), 0.0f, OnFloor + 0.45f);
                    add(out, woodId("crate", wood), floorX(3), floorZ(backRow), 0.0f, OnFloor + 0.5f);
                } else {
                    add(out, woodId("crate", wood), cx - 0.75f, cz, 0.0f, OnFloor + 0.5f);
                    add(out, woodId("crate", wood), cx + 0.75f, cz - 0.75f, 0.0f, OnFloor + 0.5f);
                    add(out, woodId("barrel", wood), cx, cz + 0.75f, 0.0f, OnFloor + 0.45f);
                }
                add(out, woodId("lantern", wood), cx, front, 0.0f, 0.225f);
            }

            // Turns the pieces added since `from` around (cx, cz). Quarter 1 faces a +Z door to the west, 3 to the east.
            void pivot(std::vector<Piece>& out, size_t from, float cx, float cz, int quarter) {
                quarter &= 3;
                if (quarter == 0) {
                    return;
                }
                const float turn = static_cast<float>(quarter * 90);
                for (size_t i = from; i < out.size(); i++) {
                    float lx = out[i].x - cx;
                    float lz = out[i].z - cz;
                    float nx = 0.0f;
                    float nz = 0.0f;
                    localToWorld(turn, lx, lz, nx, nz);
                    out[i].x = cx + nx;
                    out[i].z = cz + nz;
                    float yaw = std::fmod(out[i].yaw + turn, 360.0f);
                    if (yaw < 0.0f) {
                        yaw += 360.0f;
                    }
                    out[i].yaw = yaw;
                }
            }

            constexpr int KindHouse = 0;
            constexpr int KindHall = 1;
            constexpr int KindStall = 2;
            constexpr int KindWorkshop = 3;
            constexpr int KindTower = 4;
            constexpr int KindBarn = 5;

            struct Spot {
                float x;
                float z;
                int width;
                int depth;
                int storeys;
                int quarter;
                int kind;
                int optional;
                int doorPlus;
            };
            struct Dress {
                float woodX;
                float woodZ;
                int woodYaw;
                float gardenX;
                float gardenZ;
                float gateX;
                float gateZ;
            };

            void buildSpot(std::vector<Piece>& out, const Spot& spot, const char* wood) {
                const size_t from = out.size();
                const bool face = spot.quarter == 0 ? spot.doorPlus != 0 : true;
                const int floors = spot.storeys < 1 ? 1 : (spot.storeys > 3 ? 3 : spot.storeys);
                if (spot.kind == KindStall) {
                    stall(out, spot.x, spot.z, wood);
                } else if (spot.kind == KindWorkshop) {
                    house(out, spot.x, spot.z, spot.width, spot.depth, floors, wood, face);
                    furnishWorkshop(out, spot.x, spot.z, spot.width, spot.depth, floors, face, wood);
                } else if (spot.kind == KindHall) {
                    house(out, spot.x, spot.z, spot.width, spot.depth, floors, wood, face);
                    furnishHall(out, spot.x, spot.z, spot.width, spot.depth, floors, face, wood);
                } else if (spot.kind == KindBarn) {
                    house(out, spot.x, spot.z, spot.width, spot.depth, floors, wood, face);
                    furnishBarn(out, spot.x, spot.z, spot.width, spot.depth, face, wood);
                } else {
                    house(out, spot.x, spot.z, spot.width, spot.depth, floors, wood, face);
                    furnishHouse(out, spot.x, spot.z, spot.width, spot.depth, floors, wood, face);
                }
                pivot(out, from, spot.x, spot.z, spot.quarter);
            }

            // The green every plan leaves empty. The yew beam is the mark of this layout.
            void plaza(std::vector<Piece>& out, const char* wood) {
                add(out, LayoutMarkerAsset, LayoutMarkerX, LayoutMarkerZ, 0.0f, LayoutMarkerLift);
                add(out, Tomulo::Cooking::CampfireAsset, 0.0f, 0.0f, 0.0f, 0.25f);
                add(out, woodId("noticeboard", wood), 0.0f, 1.75f, 0.0f, 1.0f);
                add(out, woodId("bench", wood), -4.5f, 0.5f, 90.0f, 0.225f);
                add(out, woodId("bench", wood), 4.5f, 0.5f, 90.0f, 0.225f);
                add(out, woodId("bench", wood), 0.0f, -3.75f, 0.0f, 0.225f);
                add(out, woodId("lantern", wood), -4.75f, -3.5f, 0.0f, 0.225f);
                add(out, woodId("lantern", wood), 4.75f, -3.5f, 0.0f, 0.225f);
                add(out, woodId("lantern", wood), -4.75f, 3.5f, 0.0f, 0.225f);
                add(out, woodId("lantern", wood), 4.75f, 3.5f, 0.0f, 0.225f);
            }

            void well(std::vector<Piece>& out, float x, float z, const char* wood) {
                add(out, woodId("pillar", wood), x - 0.75f, z, 0.0f, 1.3f);
                add(out, woodId("pillar", wood), x + 0.75f, z, 0.0f, 1.3f);
                add(out, woodId("beam", wood), x, z, 0.0f, 2.75f);
                add(out, woodId("fence", wood), x, z - 1.0f, 0.0f, 0.575f);
                add(out, woodId("fence", wood), x, z + 1.0f, 0.0f, 0.575f);
            }

            void shrine(std::vector<Piece>& out, float x, float z, const char* wood) {
                add(out, woodId("plinth", wood), x, z, 0.0f, 0.45f);
                add(out, woodId("pillar", wood), x, z - 0.75f, 0.0f, 1.3f);
                add(out, woodId("lantern", wood), x, z + 0.75f, 0.0f, 0.225f);
            }

            void gate(std::vector<Piece>& out, float x, float z, const char* wood) {
                add(out, woodId("pillar", wood), x - 1.0f, z, 0.0f, 1.3f);
                add(out, woodId("pillar", wood), x + 1.0f, z, 0.0f, 1.3f);
                add(out, woodId("beam", wood), x, z, 0.0f, 2.75f);
                add(out, woodId("lantern", wood), x, z - 0.75f, 0.0f, 0.225f);
            }

            void pen(std::vector<Piece>& out, float x, float z, const char* wood) {
                for (int i = 0; i < 3; i++) {
                    add(out, woodId("fence", wood), x + static_cast<float>(i), z, 0.0f, 0.575f);
                    add(out, woodId("fence", wood), x + static_cast<float>(i), z + 2.0f, 0.0f, 0.575f);
                }
                add(out, woodId("fence", wood), x, z + 1.0f, 90.0f, 0.575f);
                add(out, woodId("fence", wood), x + 2.0f, z + 1.0f, 90.0f, 0.575f);
            }

            void woodpile(std::vector<Piece>& out, float x, float z, int yaw, const char* wood) {
                const float along = yaw == 0 ? 0.0f : 90.0f;
                const float across = yaw == 0 ? 90.0f : 0.0f;
                add(out, woodId("beam", wood), x, z, along, 0.14f);
                add(out, woodId("beam", wood), x, z, across, 0.42f);
                add(out, woodId("beam", wood), x, z, along, 0.70f);
                add(out, woodId("beam", wood), x, z, across, 0.98f);
                if (yaw == 0) {
                    add(out, woodId("crate", wood), x, z + 1.25f, 0.0f, OnFloor + 0.5f);
                } else {
                    add(out, woodId("crate", wood), x + 1.25f, z, 0.0f, OnFloor + 0.5f);
                }
            }

            // Four plans. A house is eleven metres across, with a stair hall, a back room and a room beside that.
            // The hall is deeper and keeps one undivided main room, so its table stays clear of a wall. Each plan
            // keeps the campfire, the benches and the lanterns on the green, and the hall's chest on the far side
            // of its hall. Optional spots may be left out. A mirror across X is applied later.
            void fillLayout(int layout, Spot* spots, int& count, Dress& dress) {
                if (layout == 1) {
                    const Spot plan[] = {
                        {-22.0f, 14.0f, 3, 3, 3, 0, KindTower, 0, 0},
                        {-8.0f, 15.0f, 3, 3, 1, 2, KindStall, 0, 1},
                        {8.0f, 14.5f, 11, 8, 2, 0, KindHall, 0, 0},
                        {-19.0f, 0.0f, 11, 7, 1, 1, KindWorkshop, 0, 1},
                        {19.0f, 1.0f, 11, 7, 2, 3, KindHouse, 0, 1},
                        {0.0f, -14.5f, 11, 7, 1, 0, KindBarn, 1, 1},
                        {14.0f, -14.5f, 11, 7, 2, 0, KindHouse, 0, 1},
                        {-14.0f, -14.5f, 11, 7, 1, 0, KindHouse, 1, 1},
                    };
                    count = 8;
                    for (int i = 0; i < count; i++) spots[i] = plan[i];
                    dress = {23.0f, -8.0f, 0, 22.0f, 7.75f, 0.0f, 6.5f};
                } else if (layout == 2) {
                    const Spot plan[] = {
                        {-8.0f, 14.5f, 11, 8, 2, 0, KindHall, 0, 0},
                        {8.0f, 14.25f, 11, 7, 2, 0, KindHouse, 0, 0},
                        {22.0f, 14.0f, 3, 3, 3, 0, KindTower, 1, 0},
                        {19.0f, -2.0f, 11, 7, 1, 3, KindWorkshop, 0, 1},
                        {0.0f, -14.5f, 11, 7, 2, 0, KindHouse, 0, 1},
                        {-14.0f, -14.5f, 11, 7, 1, 0, KindHouse, 1, 1},
                        {-20.0f, 0.0f, 3, 3, 1, 2, KindStall, 0, 1},
                    };
                    count = 7;
                    for (int i = 0; i < count; i++) spots[i] = plan[i];
                    dress = {23.0f, -16.0f, 0, 22.0f, 6.25f, 0.0f, 6.5f};
                } else if (layout == 3) {
                    const Spot plan[] = {
                        {-20.0f, 14.5f, 3, 3, 1, 2, KindStall, 0, 1},
                        {-18.0f, -6.0f, 11, 7, 1, 1, KindWorkshop, 0, 1},
                        {6.0f, 14.5f, 11, 8, 2, 0, KindHall, 0, 0},
                        {22.0f, 14.5f, 3, 3, 3, 0, KindTower, 1, 0},
                        {-2.0f, -14.5f, 11, 7, 2, 0, KindHouse, 0, 1},
                        {12.0f, -14.5f, 11, 7, 1, 0, KindHouse, 1, 1},
                        {19.0f, -1.0f, 11, 7, 2, 3, KindHouse, 0, 1},
                    };
                    count = 7;
                    for (int i = 0; i < count; i++) spots[i] = plan[i];
                    dress = {23.0f, -16.0f, 0, -22.0f, 6.25f, 0.0f, 6.5f};
                } else {
                    const Spot plan[] = {
                        {0.0f, 14.5f, 11, 8, 2, 0, KindHall, 0, 0},
                        {19.0f, 15.0f, 3, 3, 1, 2, KindStall, 0, 1},
                        {-19.0f, 1.0f, 11, 7, 1, 1, KindWorkshop, 0, 1},
                        {-22.0f, -12.0f, 3, 3, 3, 0, KindTower, 1, 0},
                        {19.0f, -1.0f, 11, 7, 2, 3, KindHouse, 0, 1},
                        {6.0f, -14.5f, 11, 7, 2, 0, KindHouse, 0, 1},
                        {-10.0f, -14.5f, 11, 7, 1, 0, KindHouse, 1, 1},
                    };
                    count = 7;
                    for (int i = 0; i < count; i++) spots[i] = plan[i];
                    dress = {22.0f, -17.0f, 0, -23.0f, 7.75f, 0.0f, 6.5f};
                }
            }

            uint32_t mixTrade(uint32_t seed, int cellX, int cellZ, int who, int salt);

            std::vector<Piece> makePieces(uint32_t seed, int cellX, int cellZ) {
                const uint32_t pick = mixTrade(seed, cellX, cellZ, 0, 40);
                const int layout = static_cast<int>(pick % 4u);
                const bool mirror = ((pick >> 4) & 1u) != 0;
                const int wood0 = static_cast<int>(mixTrade(seed, cellX, cellZ, 0, 41) % 8u);
                static const char* woods[8] = {"oak", "pine", "birch", "maple", "cherry", "willow", "mahogany", "yew"};
                Spot spots[8];
                int count = 0;
                Dress dress{};
                fillLayout(layout, spots, count, dress);
                int floors[8];
                bool use[8];
                bool tall = false;
                for (int i = 0; i < count; i++) {
                    const uint32_t h = mixTrade(seed, cellX, cellZ, i, 42);
                    use[i] = !(spots[i].optional != 0 && (h & 1u) != 0);
                    int storeys = spots[i].storeys;
                    if (spots[i].kind == KindTower) {
                        storeys = 2 + static_cast<int>((h >> 1) & 1u);
                    } else if (storeys >= 2 && ((h >> 2) & 3u) == 0u) {
                        storeys -= 1;
                    }
                    floors[i] = storeys;
                    if (use[i] && storeys >= 2) {
                        tall = true;
                    }
                }
                if (!tall) {
                    for (int i = 0; i < count; i++) {
                        if (use[i] && spots[i].kind == KindHall) {
                            floors[i] = 2;
                        }
                    }
                }
                std::vector<Piece> out;
                pieceSeat = 0;
                plaza(out, woods[wood0]);
                int seat = 1;
                for (int i = 0; i < count; i++) {
                    if (!use[i]) {
                        continue;
                    }
                    Spot spot = spots[i];
                    spot.storeys = floors[i];
                    if (mirror) {
                        spot.x = -spot.x;
                        if (spot.quarter == 1) {
                            spot.quarter = 3;
                        } else if (spot.quarter == 3) {
                            spot.quarter = 1;
                        }
                    }
                    pieceSeat = seat++;
                    buildSpot(out, spot, woods[(wood0 + i * 3) % 8]);
                }
                if (mirror) {
                    dress.woodX = -dress.woodX;
                    dress.gardenX = -dress.gardenX;
                    dress.gateX = -dress.gateX;
                }
                const char* propWood = woods[(wood0 + 3) % 8];
                pieceSeat = seat++;
                woodpile(out, dress.woodX, dress.woodZ, dress.woodYaw, propWood);
                pieceSeat = seat++;
                pen(out, dress.gardenX, dress.gardenZ, propWood);
                pieceSeat = seat++;
                gate(out, dress.gateX, dress.gateZ, propWood);
                const uint32_t adorn = mixTrade(seed, cellX, cellZ, 0, 43);
                const float wellX = (adorn & 1u) != 0 ? 2.75f : -2.75f;
                pieceSeat = seat++;
                if ((adorn & 4u) != 0) {
                    shrine(out, wellX, -1.5f, propWood);
                } else {
                    well(out, wellX, -1.5f, propWood);
                }
                pieceSeat = 0;
                return out;
            }

            Tomulo::Appearance::Look person(uint8_t body, uint8_t skin, uint8_t style, uint8_t hair, uint8_t shirt, uint8_t trousers) {
                Tomulo::Appearance::Look look;
                look.body = body;
                look.skin = skin;
                look.hairStyle = style;
                look.hair = hair;
                look.shirt = shirt;
                look.trousers = trousers;
                return look;
            }

            // Open ground, local meters, one rectangle per plan. A mirrored plan flips x. The rectangles stay off the
            // walls, the well, the shrine and the yew beam, and the hall's chest and crafting table stay more than 4 m
            // away, so E still reaches a person. Order is Saimi, Onni, Helmi, Taavi, Aune, Eero, Lilja, Toivo.
            struct Yard {
                float x0, z0, x1, z1;
            };
            const Yard yardPlan[4][ResidentCount] = {
                {
                    {-16.25f, -9.75f, -8.25f, -5.50f},
                    {6.25f, -9.75f, 14.25f, -3.75f},
                    {-16.25f, 13.00f, -8.25f, 19.00f},
                    {8.25f, 13.00f, 16.25f, 19.00f},
                    {-14.25f, -7.50f, -6.25f, -1.50f},
                    {6.25f, -7.50f, 14.25f, -1.50f},
                    {-16.25f, 10.75f, -8.25f, 16.75f},
                    {8.25f, 10.75f, 16.25f, 16.75f},
                },
                {
                    {-14.25f, -9.75f, -6.25f, -3.75f},
                    {8.25f, -9.75f, 16.25f, -5.75f},
                    {-16.25f, 6.50f, -8.25f, 12.25f},
                    {6.25f, 4.00f, 14.25f, 10.00f},
                    {-14.25f, -7.50f, -6.25f, -1.50f},
                    {6.25f, -7.50f, 14.25f, -1.50f},
                    {-13.25f, -9.00f, -5.25f, -3.00f},
                    {-11.25f, 4.00f, -3.25f, 10.00f},
                },
                {
                    {-19.25f, -9.75f, -11.25f, -3.75f},
                    {8.25f, -19.00f, 16.25f, -13.00f},
                    {-19.25f, 4.00f, -11.25f, 10.00f},
                    {8.25f, 4.50f, 16.25f, 9.50f},
                    {6.75f, -16.75f, 14.75f, -10.75f},
                    {-11.25f, -9.75f, -3.25f, -4.00f},
                    {-19.25f, 2.75f, -11.25f, 8.75f},
                    {6.25f, 1.25f, 14.25f, 7.25f},
                },
                {
                    {-13.25f, -11.00f, -8.75f, -5.00f},
                    {-13.25f, -0.75f, -5.25f, 5.25f},
                    {-17.25f, 13.00f, -9.25f, 19.00f},
                    {8.25f, 5.75f, 16.25f, 10.00f},
                    {-19.00f, 3.75f, -11.00f, 9.75f},
                    {-9.75f, 5.00f, -1.75f, 11.00f},
                    {5.25f, 1.75f, 13.25f, 7.75f},
                    {6.25f, -9.00f, 14.25f, -3.00f},
                },
            };
            Yard yardFor(uint32_t seed, int cellX, int cellZ, int who) {
                const uint32_t pick = mixTrade(seed, cellX, cellZ, 0, 40);
                Yard yard = yardPlan[static_cast<int>(pick % 4u)][who];
                if (((pick >> 4) & 1u) != 0) {
                    const float left = -yard.x1;
                    yard.x1 = -yard.x0;
                    yard.x0 = left;
                }
                return yard;
            }
            uint32_t mix(int person, int64_t cycle, int step, int salt) {
                uint32_t h = static_cast<uint32_t>(cycle) ^ (static_cast<uint32_t>(cycle >> 32) * 0x9E3779B9u);
                h ^= static_cast<uint32_t>(person) * 0x85EBCA6Bu;
                h ^= static_cast<uint32_t>(step) * 0xC2B2AE35u;
                h ^= static_cast<uint32_t>(salt) * 0x27D4EB2Fu;
                h ^= h >> 16;
                h *= 0x7FEB352Du;
                h ^= h >> 15;
                h *= 0x846CA68Bu;
                h ^= h >> 16;
                return h;
            }
            float unit(uint32_t h) {
                return static_cast<float>(h & 0xFFFFFFu) / static_cast<float>(0x1000000);
            }
            const Resident people[ResidentCount] = {
                {"Saimi", "Saimi keeps the cottages. The street is swept every morning.", person(Tomulo::Appearance::Female, 1, 1, 4, 4, 5)},
                {"Onni", "Onni says the lake is full of roach, if you have the patience.", person(Tomulo::Appearance::Male, 4, 2, 0, 6, 0)},
                {"Helmi", "Helmi minds the west cottage. The bed is hers.", person(Tomulo::Appearance::Female, 2, 4, 3, 2, 4)},
                {"Taavi", "Taavi keeps the hall. The table is for anyone.", person(Tomulo::Appearance::Male, 5, 0, 7, 1, 2)},
                {"Aune", "Aune keeps the stall. What is on the table is for the village.", person(Tomulo::Appearance::Female, 6, 5, 0, 8, 3)},
                {"Eero", "Eero works the wood. The plinth is there for a chisel.", person(Tomulo::Appearance::Male, 3, 0, 6, 5, 4)},
                {"Lilja", "Lilja keeps the east cottages. Both beds are made.", person(Tomulo::Appearance::Female, 0, 1, 5, 9, 1)},
                {"Toivo", "Toivo keeps the fire. It has not gone out.", person(Tomulo::Appearance::Male, 7, 3, 8, 10, 6)},
            };

            // Barter, each a little worse than making the thing. None of these is one of Aino's three trades.
            const Tomulo::Npc::Deal TradePool[] = {
                {Tomulo::Terrain::lootItem(2), 3, Tomulo::Terrain::lootItem(Tomulo::Terrain::CookedBeefLoot), 1,
                 "The beef goes on the fire. One cooked piece comes back."},
                {Tomulo::Terrain::lootItem(3), 4, Tomulo::Terrain::woodPieceItem(Tomulo::Terrain::PieceBed, 0), 1,
                 "The leather covers an oak bed."},
                {Tomulo::Terrain::woodItem(1), 8, Tomulo::Terrain::woodPieceItem(Tomulo::Terrain::PieceDoor, 2), 1,
                 "The pine is made into a birch door."},
                {Tomulo::Terrain::materialItem(Tomulo::Terrain::Coal), 4, Tomulo::Terrain::lootItem(9), 2,
                 "The coal lights two torches."},
                {Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstFishLoot + 3), 4, Tomulo::Terrain::lootItem(Tomulo::Terrain::CookedFishLoot), 2,
                 "The perch is cooked, and half is kept."},
                {Tomulo::Terrain::lootItem(Tomulo::Terrain::WoolLoot), 6, Tomulo::Terrain::woodPieceItem(Tomulo::Terrain::PieceBed, 2), 1,
                 "The wool stuffs a birch bed."},
                {Tomulo::Terrain::materialItem(Tomulo::Terrain::IronOre), 3, Tomulo::Terrain::lootItem(6), 1,
                 "Three ore for an iron ingot. The coal is theirs."},
                {Tomulo::Terrain::materialItem(Tomulo::Terrain::TinOre), 4, Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot), 1,
                 "The tin is smelted into a bronze bar."},
                {Tomulo::Terrain::lootItem(1), 12, Tomulo::Terrain::lootItem(Tomulo::Terrain::ArrowLoot), 8,
                 "A dozen feathers make eight arrows."},
                {Tomulo::Terrain::woodItem(0), 6, Tomulo::Terrain::woodPieceItem(Tomulo::Terrain::PieceStairs, 0), 4,
                 "The oak becomes a flight of stairs."},
                {Tomulo::Terrain::lootItem(Tomulo::Terrain::RawMeatLoot), 2, Tomulo::Terrain::lootItem(Tomulo::Terrain::CookedMeatLoot), 1,
                 "The meat is cooked, and one piece is kept."},
                {Tomulo::Terrain::materialItem(Tomulo::Terrain::CopperOre), 6, Tomulo::Terrain::lootItem(7), 1,
                 "Six ore for one copper ingot. The fire is not free."},
                {Tomulo::Terrain::lootItem(0), 4, Tomulo::Terrain::lootItem(Tomulo::Terrain::CookedChickenLoot), 1,
                 "Four raw chickens for one cooked. The rest feeds the house."},
                {Tomulo::Terrain::woodItem(2), 10, Tomulo::Terrain::woodPieceItem(Tomulo::Terrain::PieceChest, 2), 1,
                 "The birch is made into a chest."},
                {Tomulo::Terrain::lootItem(Tomulo::Terrain::BoneLoot), 8, Tomulo::Terrain::lootItem(Tomulo::Terrain::ArrowLoot), 6,
                 "The bones are tipped into arrows."},
                {Tomulo::Terrain::materialItem(Tomulo::Terrain::GoldOre), 2, Tomulo::Terrain::lootItem(8), 1,
                 "The gold ore comes back as an ingot."},
                {Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstFishLoot), 8, Tomulo::Terrain::lootItem(Tomulo::Terrain::FishingRodLoot), 1,
                 "A string of roach for a fishing rod."},
                {Tomulo::Terrain::materialItem(Tomulo::Terrain::Sand), 8, Tomulo::Terrain::lootItem(5), 2,
                 "The sand is fired into glass."},
                {Tomulo::Terrain::woodItem(3), 6, Tomulo::Terrain::woodPieceItem(Tomulo::Terrain::PieceTable, 3), 1,
                 "The maple is made into a table."},
                {Tomulo::Terrain::lootItem(3), 3, Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstShieldLoot), 1,
                 "The leather is stretched over a wooden shield."},
            };
            constexpr int TradePoolCount = static_cast<int>(sizeof(TradePool) / sizeof(TradePool[0]));

            uint32_t mixTrade(uint32_t seed, int cellX, int cellZ, int who, int salt) {
                uint32_t h = seed;
                h ^= static_cast<uint32_t>(cellX) * 0x9E3779B9u;
                h ^= static_cast<uint32_t>(cellZ) * 0x85EBCA6Bu;
                h ^= static_cast<uint32_t>(who) * 0xC2B2AE35u;
                h ^= static_cast<uint32_t>(salt) * 0x27D4EB2Fu;
                h ^= h >> 16;
                h *= 0x7FEB352Du;
                h ^= h >> 15;
                h *= 0x846CA68Bu;
                h ^= h >> 16;
                return h;
            }
        }

        std::vector<Piece> pieces(uint32_t seed, int cellX, int cellZ) {
            return makePieces(seed, cellX, cellZ);
        }

        void localToWorld(float yawDegrees, float lx, float lz, float& x, float& z) {
            int yaw = static_cast<int>(std::lround(yawDegrees)) % 360;
            if (yaw < 0) {
                yaw += 360;
            }
            if (yaw == 90) {
                x = lz;
                z = -lx;
            } else if (yaw == 180) {
                x = -lx;
                z = -lz;
            } else if (yaw == 270) {
                x = -lz;
                z = lx;
            } else {
                x = lx;
                z = lz;
            }
        }

        const Resident& resident(int index) {
            const int count = ResidentCount;
            const int i = ((index % count) + count) % count;
            return people[i];
        }

        void placeResident(const Tomulo::Terrain::TownSite& site, int index, double seconds, const Tomulo::Terrain::Field& terrain, glm::dvec3& feet, float& yaw, bool& walking) {
            const int who = ((index % ResidentCount) + ResidentCount) % ResidentCount;
            const Yard yard = yardFor(terrain.getSeed(), site.cellX, site.cellZ, who);
            // A fresh set of spots every two minutes. The last bit of each stretch is spent walking to where the
            // next one begins, so nobody jumps when it rolls over.
            constexpr double Cycle = 120.0;
            double wrapped = std::fmod(seconds, Cycle);
            if (wrapped < 0.0) {
                wrapped += Cycle;
            }
            const int64_t cycle = static_cast<int64_t>(std::floor(seconds / Cycle));
            auto spot = [&](int64_t which, int step) {
                const float u = unit(mix(who, which, step, 1));
                const float v = unit(mix(who, which, step, 2));
                return glm::vec2(yard.x0 + u * (yard.x1 - yard.x0), yard.z0 + v * (yard.z1 - yard.z0));
            };
            glm::vec2 here = spot(cycle, 0);
            const glm::vec2 nextAnchor = spot(cycle + 1, 0);
            glm::vec2 face(1.0f, 0.0f);
            walking = false;
            double t = 0.0;
            bool placed = false;
            for (int step = 1; step < 220 && !placed; step++) {
                const double remain = Cycle - t;
                glm::vec2 goal = spot(cycle, step);
                double travel = static_cast<double>(glm::length(goal - here)) / static_cast<double>(WalkSpeed);
                double pause = 0.8 + 1.4 * static_cast<double>(unit(mix(who, cycle, step, 3)));
                const double backAfter = static_cast<double>(glm::length(nextAnchor - goal)) / static_cast<double>(WalkSpeed);
                bool last = false;
                if (travel + pause + backAfter > remain) {
                    goal = nextAnchor;
                    travel = static_cast<double>(glm::length(goal - here)) / static_cast<double>(WalkSpeed);
                    pause = std::max(0.0, remain - travel);
                    last = true;
                }
                const glm::vec2 delta = goal - here;
                if (glm::dot(delta, delta) > 1.0e-6f) {
                    face = delta;
                }
                if (wrapped <= t + travel) {
                    if (travel > 1.0e-5) {
                        const float u = std::clamp(static_cast<float>((wrapped - t) / travel), 0.0f, 1.0f);
                        here += delta * u;
                        walking = u < 1.0f;
                    } else {
                        here = goal;
                    }
                    placed = true;
                } else if (wrapped < t + travel + pause) {
                    here = goal;
                    placed = true;
                } else {
                    here = goal;
                    t += travel + pause;
                    if (last || t >= Cycle) {
                        placed = true;
                    }
                }
            }
            if (!placed) {
                here = nextAnchor;
            }
            const glm::vec2 at = here;
            const glm::vec2 dir = face;
            float ox = 0.0f;
            float oz = 0.0f;
            localToWorld(site.yaw, at.x, at.y, ox, oz);
            const double x = site.x + ox;
            const double z = site.z + oz;
            feet = glm::dvec3(x, terrain.groundHeight(x, z, site.ground + 3.0f), z);
            float dx = 0.0f;
            float dz = 0.0f;
            localToWorld(site.yaw, dir.x, dir.y, dx, dz);
            yaw = -glm::degrees(std::atan2(dz, dx));
        }

        Tomulo::Npc::Deal residentTrade(uint32_t seed, int cellX, int cellZ, int resident, int slot) {
            const int who = ((resident % ResidentCount) + ResidentCount) % ResidentCount;
            if (slot < 0 || slot >= TradeSlots || TradePoolCount < TradeSlots) {
                return {};
            }
            int chosen[TradeSlots] = {};
            for (int place = 0; place < TradeSlots; place++) {
                const uint32_t h = mixTrade(seed, cellX, cellZ, who, place + 1);
                int pick = static_cast<int>(h % static_cast<uint32_t>(TradePoolCount - place));
                int seen = 0;
                for (int i = 0; i < TradePoolCount; i++) {
                    bool used = false;
                    for (int earlier = 0; earlier < place; earlier++) {
                        if (chosen[earlier] == i) {
                            used = true;
                        }
                    }
                    if (used) {
                        continue;
                    }
                    if (seen == pick) {
                        chosen[place] = i;
                        break;
                    }
                    seen++;
                }
            }
            return TradePool[chosen[slot]];
        }

        bool residentWithin(uint32_t seed, int index, double x, float y, double z, double seconds, const Tomulo::Terrain::Field& terrain, float reach, float vertical, Tomulo::Terrain::TownSite& site, glm::dvec3& feet) {
            if (reach <= 0.0f) {
                return false;
            }
            const int who = ((index % ResidentCount) + ResidentCount) % ResidentCount;
            const int cx = static_cast<int>(std::floor(x / Tomulo::Terrain::TownCellSize));
            const int cz = static_cast<int>(std::floor(z / Tomulo::Terrain::TownCellSize));
            bool found = false;
            float best = reach;
            for (int dz = -1; dz <= 1; dz++) {
                for (int dx = -1; dx <= 1; dx++) {
                    Tomulo::Terrain::TownSite plot;
                    if (!Tomulo::Terrain::townSite(cx + dx, cz + dz, seed, plot)) {
                        continue;
                    }
                    glm::dvec3 at;
                    float yaw = 0.0f;
                    bool walking = false;
                    placeResident(plot, who, seconds, terrain, at, yaw, walking);
                    const float across = static_cast<float>(glm::length(glm::dvec2(x - at.x, z - at.z)));
                    if (across <= best && std::fabs(y - at.y) <= vertical) {
                        best = across;
                        site = plot;
                        feet = at;
                        found = true;
                    }
                }
            }
            return found;
        }

        bool nearestResident(uint32_t seed, double x, float y, double z, double seconds, const Tomulo::Terrain::Field& terrain, float reach, float vertical, int& index, Tomulo::Terrain::TownSite& site, glm::dvec3& feet) {
            bool found = false;
            float best = reach;
            for (int who = 0; who < ResidentCount; who++) {
                Tomulo::Terrain::TownSite plot;
                glm::dvec3 at;
                if (!residentWithin(seed, who, x, y, z, seconds, terrain, best, vertical, plot, at)) {
                    continue;
                }
                const float across = static_cast<float>(glm::length(glm::dvec2(x - at.x, z - at.z)));
                if (across <= best) {
                    best = across;
                    index = who;
                    site = plot;
                    feet = at;
                    found = true;
                }
            }
            return found;
        }

        bool nearestSite(uint32_t seed, double x, double z, float within, Tomulo::Terrain::TownSite& site) {
            if (within <= 0.0f) {
                return false;
            }
            const int span = static_cast<int>(std::ceil(within / Tomulo::Terrain::TownCellSize)) + 1;
            const int cx = static_cast<int>(std::floor(x / Tomulo::Terrain::TownCellSize));
            const int cz = static_cast<int>(std::floor(z / Tomulo::Terrain::TownCellSize));
            bool found = false;
            float best = within;
            for (int dz = -span; dz <= span; dz++) {
                for (int dx = -span; dx <= span; dx++) {
                    Tomulo::Terrain::TownSite candidate;
                    if (!Tomulo::Terrain::townSite(cx + dx, cz + dz, seed, candidate)) {
                        continue;
                    }
                    const float ddx = static_cast<float>(candidate.x - x);
                    const float ddz = static_cast<float>(candidate.z - z);
                    const float distance = std::sqrt(ddx * ddx + ddz * ddz);
                    if (distance <= best) {
                        best = distance;
                        site = candidate;
                        found = true;
                    }
                }
            }
            return found;
        }
    }
}
