#include "keybinds.hpp"

#include <GLFW/glfw3.h>

#include <array>
#include <cctype>
#include <fstream>
#include <sstream>

namespace Tomulo {
namespace Keys {
namespace {

constexpr int MouseLeft = MouseBase + GLFW_MOUSE_BUTTON_LEFT;
constexpr int MouseRight = MouseBase + GLFW_MOUSE_BUTTON_RIGHT;
constexpr int MouseMiddle = MouseBase + GLFW_MOUSE_BUTTON_MIDDLE;

// In the order of Action.
const ActionInfo Infos[Count] = {
    {"forward", "Forward", "MOVING", {GLFW_KEY_W, None}},
    {"back", "Back", "MOVING", {GLFW_KEY_S, None}},
    {"left", "Left", "MOVING", {GLFW_KEY_A, None}},
    {"right", "Right", "MOVING", {GLFW_KEY_D, None}},
    {"jump", "Jump (Crouch + Jump: leap)", "MOVING", {GLFW_KEY_SPACE, None}},
    {"crouch", "Crouch (in a sprint: slide)", "MOVING", {GLFW_KEY_LEFT_CONTROL, None}},
    {"sprint", "Sprint (hold)", "MOVING", {GLFW_KEY_LEFT_SHIFT, None}},
    {"roll", "Roll", "MOVING", {GLFW_KEY_LEFT_ALT, None}},
    {"look", "Look around (hold), pick up (click)", "CAMERA", {MouseRight, None}},
    {"camera", "First or third person", "CAMERA", {GLFW_KEY_V, None}},
    {"zoom", "Zoom (hold, turn the wheel)", "CAMERA", {GLFW_KEY_LEFT_CONTROL, None}},
    {"use", "Use, strike, dig, place", "HANDS", {MouseLeft, None}},
    {"interact", "Open, sit, ride, talk", "HANDS", {GLFW_KEY_E, None}},
    {"loot", "Pick up, loot", "HANDS", {GLFW_KEY_F, None}},
    {"remove", "Remove, carve, destroy", "HANDS", {GLFW_KEY_X, GLFW_KEY_DELETE}},
    {"shield", "Raise the shield (hold)", "HANDS", {GLFW_KEY_Q, MouseMiddle}},
    {"turn_piece", "Turn the piece", "BUILDING", {GLFW_KEY_R, None}},
    {"pitch_piece", "Pitch the piece", "BUILDING", {GLFW_KEY_T, None}},
    {"roll_piece", "Roll the piece", "BUILDING", {GLFW_KEY_Y, None}},
    {"reset_rotation", "Straighten the piece", "BUILDING", {GLFW_KEY_BACKSPACE, None}},
    {"smaller", "Smaller pile, chisel: back", "BUILDING", {GLFW_KEY_Z, None}},
    {"larger", "Larger pile, chisel: next", "BUILDING", {GLFW_KEY_C, None}},
    {"behaviour1", "Sculpture behaviour 1", "CHISEL", {GLFW_KEY_J, None}},
    {"behaviour2", "Sculpture behaviour 2", "CHISEL", {GLFW_KEY_K, None}},
    {"lift_sculpture", "Lift off a sculpture", "CHISEL", {GLFW_KEY_P, None}},
    {"put_sculpture", "Put down a sculpture", "CHISEL", {GLFW_KEY_L, None}},
    {"pick_material", "Take the material aimed at", "CHISEL", {MouseMiddle, None}},
    {"fill_block", "Fill the block with the material", "CHISEL", {GLFW_KEY_INSERT, None}},
    {"clear_block", "Clear the block (press twice)", "CHISEL", {GLFW_KEY_END, None}},
    {"chisel_tool", "Chisel tool: add, paint, smooth", "CHISEL", {GLFW_KEY_R, None}},
    {"chisel_shape", "Brush shape: cube, ball, flat", "CHISEL", {GLFW_KEY_T, None}},
    {"chisel_window", "Chisel window", "CHISEL", {GLFW_KEY_TAB, None}},
    {"undo_stroke", "Undo the last stroke", "CHISEL", {GLFW_KEY_BACKSPACE, None}},
    {"skill1", "Skill 1", "FIGHTING", {GLFW_KEY_F1, None}},
    {"skill2", "Skill 2", "FIGHTING", {GLFW_KEY_F2, None}},
    {"skill3", "Skill 3", "FIGHTING", {GLFW_KEY_F3, None}},
    {"skill4", "Skill 4", "FIGHTING", {GLFW_KEY_F4, None}},
    {"combat_style", "Combat style (Shift: back)", "FIGHTING", {GLFW_KEY_H, None}},
    {"inventory", "Inventory", "WINDOWS", {GLFW_KEY_I, None}},
    {"spellbook", "Spell book", "WINDOWS", {GLFW_KEY_G, None}},
    {"skills", "Skills", "WINDOWS", {GLFW_KEY_U, None}},
    {"quests", "Quests", "WINDOWS", {GLFW_KEY_O, None}},
    {"map", "World map (Shift: sound on, off)", "WINDOWS", {GLFW_KEY_M, None}},
    {"chat", "Chat", "WINDOWS", {GLFW_KEY_ENTER, None}},
    {"trade", "Trade: ask, accept, cancel", "WINDOWS", {GLFW_KEY_B, None}},
    {"decline_trade", "Turn down a trade", "WINDOWS", {GLFW_KEY_N, None}},
    {"new_notice", "Board: trade, stall: new lot", "BOARDS AND STALLS", {GLFW_KEY_N, None}},
    {"pin_note", "Board: pin a note", "BOARDS AND STALLS", {GLFW_KEY_T, None}},
    {"set_price", "Stall: set the price", "BOARDS AND STALLS", {GLFW_KEY_P, None}},
    {"hotbar1", "Hotbar 1", "HOTBAR", {GLFW_KEY_1, None}},
    {"hotbar2", "Hotbar 2", "HOTBAR", {GLFW_KEY_2, None}},
    {"hotbar3", "Hotbar 3", "HOTBAR", {GLFW_KEY_3, None}},
    {"hotbar4", "Hotbar 4", "HOTBAR", {GLFW_KEY_4, None}},
    {"hotbar5", "Hotbar 5", "HOTBAR", {GLFW_KEY_5, None}},
    {"hotbar6", "Hotbar 6", "HOTBAR", {GLFW_KEY_6, None}},
    {"hotbar7", "Hotbar 7", "HOTBAR", {GLFW_KEY_7, None}},
    {"hotbar8", "Hotbar 8", "HOTBAR", {GLFW_KEY_8, None}},
    {"hotbar9", "Hotbar 9", "HOTBAR", {GLFW_KEY_9, None}},
};

std::array<std::array<int, Slots>, Count> makeDefaults() {
    std::array<std::array<int, Slots>, Count> codes{};
    for (int a = 0; a < Count; a++) {
        for (int s = 0; s < Slots; s++) codes[a][s] = Infos[a].defaults[s];
    }
    return codes;
}
std::array<std::array<int, Slots>, Count> bound = makeDefaults();

const char* (*layoutNamer)(int key) = nullptr;

struct KeyName {
    int code;
    const char* file;
    const char* shown;
};
const KeyName Names[] = {
    {GLFW_KEY_SPACE, "SPACE", "Space"},
    {GLFW_KEY_APOSTROPHE, "APOSTROPHE", "'"},
    {GLFW_KEY_COMMA, "COMMA", ","},
    {GLFW_KEY_MINUS, "MINUS", "-"},
    {GLFW_KEY_PERIOD, "PERIOD", "."},
    {GLFW_KEY_SLASH, "SLASH", "/"},
    {GLFW_KEY_SEMICOLON, "SEMICOLON", ";"},
    {GLFW_KEY_EQUAL, "EQUAL", "="},
    {GLFW_KEY_LEFT_BRACKET, "LEFT_BRACKET", "["},
    {GLFW_KEY_BACKSLASH, "BACKSLASH", "\\"},
    {GLFW_KEY_RIGHT_BRACKET, "RIGHT_BRACKET", "]"},
    {GLFW_KEY_GRAVE_ACCENT, "GRAVE_ACCENT", "`"},
    {GLFW_KEY_WORLD_1, "WORLD_1", "<"},
    {GLFW_KEY_WORLD_2, "WORLD_2", "World 2"},
    {GLFW_KEY_ENTER, "ENTER", "Enter"},
    {GLFW_KEY_TAB, "TAB", "Tab"},
    {GLFW_KEY_BACKSPACE, "BACKSPACE", "Backspace"},
    {GLFW_KEY_INSERT, "INSERT", "Insert"},
    {GLFW_KEY_DELETE, "DELETE", "Delete"},
    {GLFW_KEY_RIGHT, "RIGHT", "Right arrow"},
    {GLFW_KEY_LEFT, "LEFT", "Left arrow"},
    {GLFW_KEY_DOWN, "DOWN", "Down arrow"},
    {GLFW_KEY_UP, "UP", "Up arrow"},
    {GLFW_KEY_PAGE_UP, "PAGE_UP", "Page up"},
    {GLFW_KEY_PAGE_DOWN, "PAGE_DOWN", "Page down"},
    {GLFW_KEY_HOME, "HOME", "Home"},
    {GLFW_KEY_END, "END", "End"},
    {GLFW_KEY_CAPS_LOCK, "CAPS_LOCK", "Caps lock"},
    {GLFW_KEY_SCROLL_LOCK, "SCROLL_LOCK", "Scroll lock"},
    {GLFW_KEY_NUM_LOCK, "NUM_LOCK", "Num lock"},
    {GLFW_KEY_PRINT_SCREEN, "PRINT_SCREEN", "Print screen"},
    {GLFW_KEY_PAUSE, "PAUSE", "Pause"},
    {GLFW_KEY_KP_DECIMAL, "KP_DECIMAL", "Num ."},
    {GLFW_KEY_KP_DIVIDE, "KP_DIVIDE", "Num /"},
    {GLFW_KEY_KP_MULTIPLY, "KP_MULTIPLY", "Num *"},
    {GLFW_KEY_KP_SUBTRACT, "KP_SUBTRACT", "Num -"},
    {GLFW_KEY_KP_ADD, "KP_ADD", "Num +"},
    {GLFW_KEY_KP_ENTER, "KP_ENTER", "Num Enter"},
    {GLFW_KEY_KP_EQUAL, "KP_EQUAL", "Num ="},
    {GLFW_KEY_LEFT_SHIFT, "LEFT_SHIFT", "Shift"},
    {GLFW_KEY_LEFT_CONTROL, "LEFT_CONTROL", "Ctrl"},
    {GLFW_KEY_LEFT_ALT, "LEFT_ALT", "Left Alt"},
    {GLFW_KEY_LEFT_SUPER, "LEFT_SUPER", "Left Win"},
    {GLFW_KEY_RIGHT_SHIFT, "RIGHT_SHIFT", "Shift"},
    {GLFW_KEY_RIGHT_CONTROL, "RIGHT_CONTROL", "Ctrl"},
    {GLFW_KEY_RIGHT_ALT, "RIGHT_ALT", "Right Alt"},
    {GLFW_KEY_RIGHT_SUPER, "RIGHT_SUPER", "Right Win"},
    {GLFW_KEY_MENU, "MENU", "Menu"},
    {MouseLeft, "MOUSE_LEFT", "left click"},
    {MouseRight, "MOUSE_RIGHT", "right click"},
    {MouseMiddle, "MOUSE_MIDDLE", "middle click"},
};

const KeyName* findName(int code) {
    for (const KeyName& name : Names) {
        if (name.code == code) return &name;
    }
    return nullptr;
}

// Either side of Shift and Ctrl is the one key. (Alt keeps its sides: Right Alt is AltGr, which types the @ and the braces.)
int canonical(int code) {
    if (code == GLFW_KEY_RIGHT_SHIFT) return GLFW_KEY_LEFT_SHIFT;
    if (code == GLFW_KEY_RIGHT_CONTROL) return GLFW_KEY_LEFT_CONTROL;
    return code;
}

bool known(int code) {
    if (code >= MouseBase) return code < MouseBase + MouseButtons;
    if ((code >= GLFW_KEY_A && code <= GLFW_KEY_Z) || (code >= GLFW_KEY_0 && code <= GLFW_KEY_9)) return true;
    if (code >= GLFW_KEY_F1 && code <= GLFW_KEY_F25) return true;
    if (code >= GLFW_KEY_KP_0 && code <= GLFW_KEY_KP_9) return true;
    return findName(code) != nullptr;
}

// The key's name in the layout (UTF-8 from the namer) in the HUD font's letters: printable ASCII and Å Ä Ö as Latin-1. Empty
// when it has none.
std::string layoutName(int code) {
    if (layoutNamer == nullptr) return "";
    const char* utf8 = layoutNamer(code);
    if (utf8 == nullptr || utf8[0] == 0) return "";
    const unsigned char first = static_cast<unsigned char>(utf8[0]);
    if (first >= 0x21 && first <= 0x7E && utf8[1] == 0) {
        return std::string(1, static_cast<char>(std::toupper(first)));
    }
    if (first == 0xC3 && utf8[1] != 0 && utf8[2] == 0) {
        // U+00C0..U+00FF: Latin-1 itself. The font has Å Ä Ö (and their small ones, shown capital).
        unsigned char latin = static_cast<unsigned char>(0xC0 + (static_cast<unsigned char>(utf8[1]) & 0x3F));
        if (latin == 0xE4 || latin == 0xE5 || latin == 0xF6) latin = static_cast<unsigned char>(latin - 0x20);
        if (latin == 0xC4 || latin == 0xC5 || latin == 0xD6) return std::string(1, static_cast<char>(latin));
    }
    return "";
}

std::string upperText(std::string text) {
    for (char& c : text) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x80) c = static_cast<char>(std::toupper(u));
        else if (u == 0xE4 || u == 0xE5 || u == 0xF6) c = static_cast<char>(u - 0x20);
    }
    return text;
}

bool inDefaults(int action, int code) {
    for (int s = 0; s < Slots; s++) {
        if (Infos[action].defaults[s] != None && same(Infos[action].defaults[s], code)) return true;
    }
    return false;
}

} // namespace

const ActionInfo& info(Action action) {
    return Infos[action];
}

int code(Action action, int slot) {
    if (action < 0 || action >= Count || slot < 0 || slot >= Slots) return None;
    return bound[action][slot];
}

void bind(Action action, int slot, int code) {
    if (action < 0 || action >= Count || slot < 0 || slot >= Slots) return;
    if (code != None && !bindable(code)) return;
    if (code != None) code = canonical(code);
    bound[action][slot] = code;
    // One key twice in an action is once.
    for (int other = 0; other < Slots; other++) {
        if (other != slot && code != None && same(bound[action][other], code)) bound[action][other] = None;
    }
}

void resetDefaults() {
    bound = makeDefaults();
}

void setLayoutNamer(const char* (*namer)(int key)) {
    layoutNamer = namer;
}

std::string keyName(int code) {
    if (code == None) return "unbound";
    if (code >= MouseBase) {
        if (const KeyName* name = findName(code)) return name->shown;
        return "mouse " + std::to_string(code - MouseBase + 1);
    }
    if ((code >= GLFW_KEY_A && code <= GLFW_KEY_Z) || (code >= GLFW_KEY_0 && code <= GLFW_KEY_9) || code == GLFW_KEY_APOSTROPHE
        || (code >= GLFW_KEY_COMMA && code <= GLFW_KEY_SLASH) || code == GLFW_KEY_SEMICOLON || code == GLFW_KEY_EQUAL
        || (code >= GLFW_KEY_LEFT_BRACKET && code <= GLFW_KEY_RIGHT_BRACKET) || code == GLFW_KEY_GRAVE_ACCENT
        || code == GLFW_KEY_WORLD_1 || code == GLFW_KEY_WORLD_2) {
        const std::string layout = layoutName(code);
        if (!layout.empty()) return layout;
    }
    if ((code >= GLFW_KEY_A && code <= GLFW_KEY_Z) || (code >= GLFW_KEY_0 && code <= GLFW_KEY_9)) {
        return std::string(1, static_cast<char>(code));
    }
    if (code >= GLFW_KEY_F1 && code <= GLFW_KEY_F25) return "F" + std::to_string(code - GLFW_KEY_F1 + 1);
    if (code >= GLFW_KEY_KP_0 && code <= GLFW_KEY_KP_9) return "Num " + std::to_string(code - GLFW_KEY_KP_0);
    if (const KeyName* name = findName(code)) return name->shown;
    return "Key " + std::to_string(code);
}

std::string label(Action action, bool upper) {
    std::string text;
    for (int s = 0; s < Slots; s++) {
        const int c = code(action, s);
        if (c == None) continue;
        text += (text.empty() ? "" : " or ") + keyName(c);
    }
    if (text.empty()) text = "unbound";
    return upper ? upperText(text) : text;
}

std::string first(Action action, bool upper) {
    int c = code(action, 0);
    if (c == None) c = code(action, 1);
    const std::string text = keyName(c);
    return upper ? upperText(text) : text;
}

bool same(int a, int b) {
    return a != None && b != None && canonical(a) == canonical(b);
}

bool bindable(int code) {
    return code != None && code != GLFW_KEY_ESCAPE && known(code);
}

std::vector<Action> conflicts(Action action, int slot) {
    std::vector<Action> found;
    const int mine = code(action, slot);
    if (mine == None) return found;
    for (int other = 0; other < Count; other++) {
        if (other == action) continue;
        for (int s = 0; s < Slots; s++) {
            if (!same(bound[other][s], mine)) continue;
            // Shared by design (Ctrl crouches and zooms with the wheel, T pitches a piece and pins a note at a board).
            if (inDefaults(action, mine) && inDefaults(other, mine)) continue;
            found.push_back(static_cast<Action>(other));
            break;
        }
    }
    return found;
}

bool anyConflict() {
    for (int a = 0; a < Count; a++) {
        for (int s = 0; s < Slots; s++) {
            if (!conflicts(static_cast<Action>(a), s).empty()) return true;
        }
    }
    return false;
}

std::string fileName(int code) {
    if (code == None) return "-";
    if (code >= GLFW_KEY_A && code <= GLFW_KEY_Z) return std::string(1, static_cast<char>(code));
    if (code >= GLFW_KEY_0 && code <= GLFW_KEY_9) return std::string(1, static_cast<char>(code));
    if (code >= GLFW_KEY_F1 && code <= GLFW_KEY_F25) return "F" + std::to_string(code - GLFW_KEY_F1 + 1);
    if (code >= GLFW_KEY_KP_0 && code <= GLFW_KEY_KP_9) return "KP_" + std::to_string(code - GLFW_KEY_KP_0);
    if (code >= MouseBase && code < MouseBase + MouseButtons) {
        if (const KeyName* name = findName(code)) return name->file;
        return "MOUSE_" + std::to_string(code - MouseBase + 1);
    }
    if (const KeyName* name = findName(code)) return name->file;
    return "-";
}

int parseFileName(const std::string& name) {
    if (name.size() == 1 && ((name[0] >= 'A' && name[0] <= 'Z') || (name[0] >= '0' && name[0] <= '9'))) return name[0];
    for (const KeyName& entry : Names) {
        if (name == entry.file) return entry.code;
    }
    auto number = [&](size_t from, int& value) {
        if (name.size() <= from || name.size() > from + 2) return false;
        value = 0;
        for (size_t i = from; i < name.size(); i++) {
            if (name[i] < '0' || name[i] > '9') return false;
            value = value * 10 + (name[i] - '0');
        }
        return true;
    };
    int value = 0;
    if (name[0] == 'F' && number(1, value) && value >= 1 && value <= 25) return GLFW_KEY_F1 + value - 1;
    if (name.rfind("KP_", 0) == 0 && number(3, value) && value <= 9) return GLFW_KEY_KP_0 + value;
    if (name.rfind("MOUSE_", 0) == 0 && number(6, value) && value >= 1 && value <= MouseButtons) return MouseBase + value - 1;
    return None;
}

bool load(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) return false;
    std::string line;
    while (std::getline(file, line)) {
        std::istringstream words(line);
        std::string id;
        if (!(words >> id) || id[0] == '#') continue;
        int action = -1;
        for (int a = 0; a < Count; a++) {
            if (id == Infos[a].id) action = a;
        }
        if (action < 0) continue;
        std::array<int, Slots> codes;
        codes.fill(None);
        std::string word;
        for (int s = 0; s < Slots && words >> word; s++) {
            const int parsed = parseFileName(word);
            codes[s] = bindable(parsed) ? canonical(parsed) : None;
        }
        bound[action] = codes;
        if (same(codes[0], codes[1])) bound[action][1] = None;
    }
    return true;
}

bool save(const std::string& path) {
    std::ofstream file(path);
    if (!file.is_open()) return false;
    file << "# Hiili key bindings: action, key, second key (- for none). Change them in the game: Esc, CONTROLS.\n";
    for (int a = 0; a < Count; a++) {
        file << Infos[a].id;
        for (int s = 0; s < Slots; s++) file << " " << fileName(bound[a][s]);
        file << "\n";
    }
    return static_cast<bool>(file);
}

std::string fillDefaults(const std::string& text) {
    std::string out;
    size_t at = 0;
    while (at < text.size()) {
        const size_t open = text.find('[', at);
        const size_t close = open == std::string::npos ? std::string::npos : text.find(']', open);
        if (close == std::string::npos) {
            out += text.substr(at);
            break;
        }
        out += text.substr(at, open - at);
        const std::string inside = text.substr(open + 1, close - open - 1);
        int action = -1;
        for (int a = 0; a < Count && action < 0 && !inside.empty(); a++) {
            const int c = Infos[a].defaults[0];
            const KeyName* name = findName(c);
            const std::string plain = (c >= GLFW_KEY_A && c <= GLFW_KEY_Z) || (c >= GLFW_KEY_0 && c <= GLFW_KEY_9) ? std::string(1, static_cast<char>(c))
                                    : c >= GLFW_KEY_F1 && c <= GLFW_KEY_F25 ? "F" + std::to_string(c - GLFW_KEY_F1 + 1)
                                    : name != nullptr ? name->shown : "";
            if (plain == inside) action = a;
        }
        out += action >= 0 ? first(static_cast<Action>(action)) : text.substr(open, close - open + 1);
        at = close + 1;
    }
    return out;
}

} // namespace Keys
} // namespace Tomulo
