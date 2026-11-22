#pragma once

#include <string>
#include <vector>

namespace Tomulo {
    // The player's key bindings: every game action the keyboard or the mouse does, with two keys each (the second is
    // optional), the names the hint text shows, the conflicts the CONTROLS page (Esc, CONTROLS) warns about, and the file
    // they are kept in (hiili-keys.txt). CameraController::down/pressed read an action through these.
    //
    // A key is a code: a GLFW key (GLFW_KEY_*), or MouseBase + a GLFW mouse button. Shift and Ctrl count either side, so a
    // binding to Left Shift is Shift. Esc is never bound (it opens the menu and cancels). Keys that menus and text fields use
    // by themselves (arrows, Enter, Backspace, Tab in their own pages) are not actions; they stay as they are.
    //
    // No GLFW calls here (only its key numbers), so the probe needs no window: tools/keysprobe.cpp.
    namespace Keys {
        enum Action : int {
            // Moving.
            Forward, Back, Left, Right, Jump, Crouch, Sprint, Roll,
            // The camera.
            Look, CameraMode, Zoom,
            // The hands.
            Use, Interact, Loot, Remove, Shield,
            // Building: the piece in hand.
            TurnPiece, PitchPiece, RollPiece, ResetRotation, Smaller, Larger,
            // The chisel.
            Behaviour1, Behaviour2, LiftSculpture, PutSculpture, PickMaterial, FillBlock, ClearBlock, ChiselTool, ChiselShape, ChiselWindow, UndoStroke,
            // Fighting.
            Skill1, Skill2, Skill3, Skill4, CombatStyle,
            // Windows.
            Inventory, Spellbook, SkillsPanel, Quests, Map, Chat, Trade, DeclineTrade,
            // Boards and stalls.
            NewNotice, PinNote, SetPrice,
            // The hotbar.
            Hotbar1, Hotbar2, Hotbar3, Hotbar4, Hotbar5, Hotbar6, Hotbar7, Hotbar8, Hotbar9,
            Count
        };
        // No key.
        constexpr int None = -1;
        // MouseBase + GLFW_MOUSE_BUTTON_n (0 = left, 1 = right, 2 = middle, 3.. the side buttons).
        constexpr int MouseBase = 1000;
        constexpr int MouseButtons = 8;
        constexpr int Slots = 2;

        struct ActionInfo {
            // In the file (never change one: a player's saved keys would be lost).
            const char* id;
            // On the CONTROLS page.
            const char* name;
            // The heading it is listed under; actions of one group are next to each other.
            const char* group;
            int defaults[Slots];
        };
        const ActionInfo& info(Action action);

        // The bound keys now (None for an empty slot).
        int code(Action action, int slot);
        void bind(Action action, int slot, int code);
        void resetDefaults();
        // A key's name for the player ("W", "Space", "Shift", "left click", "mouse 4", "Num 5": mouse buttons in small
        // letters, as said in a sentence). Letters, digits and symbols are named by the keyboard's layout when a namer is set
        // (the client sets glfwGetKeyName); else as on a US keyboard.
        std::string keyName(int code);
        void setLayoutNamer(const char* (*namer)(int key));
        // The keys of an action as a hint shows them: "E", "X or Delete", "unbound". upper: "X OR DELETE" for the HUD lines.
        std::string label(Action action, bool upper = false);
        // Only the first bound key ("X"), for hints that name one key.
        std::string first(Action action, bool upper = false);
        // Two keys are the same binding (Left and Right Shift are; a key and itself are).
        bool same(int a, int b);
        // Esc and unknown keys cannot be bound.
        bool bindable(int code);

        // The other actions this action's slot shares its key with (not counting the pairs that share a key by default, as Z
        // is both the dump pile's size and the chisel's material: they are used apart).
        std::vector<Action> conflicts(Action action, int slot);
        // Any action with a conflicting key at all.
        bool anyConflict();

        // The file: one line per action, "id key key" (key names of the file, e.g. LEFT_SHIFT, MOUSE_RIGHT, -). Unknown ids
        // and keys are skipped; actions not in the file keep their defaults. load returns false when there is no file.
        bool load(const std::string& path);
        bool save(const std::string& path);
        // The file's name of a key, and back (None for "-" or an unknown name).
        std::string fileName(int code);
        int parseFileName(const std::string& name);

        // Server texts name keys by their default in brackets ("Press [F] by it"); this puts the player's key in its place
        // (the action whose first default is that key; brackets of no such key are left as they are).
        std::string fillDefaults(const std::string& text);
    }
}
