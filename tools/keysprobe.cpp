// Keys probe: the key bindings of Input/keybinds.hpp with no window. Checks that the defaults are the keys the game always
// had and clash nowhere but where they share a key by design, that every key has a name and a file name that reads back,
// that hiili-keys.txt round-trips (and a broken one is survived), that a key bound twice is warned about, that Esc can't be
// bound, and that the server's "[F]" texts get the player's key. Prints what it checks; exits 1 on the first failure.
#include "Input/keybinds.hpp"

#include <GLFW/glfw3.h>

#include <cstdio>
#include <fstream>
#include <iostream>
#include <set>
#include <string>

using namespace Tomulo;

namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << std::endl;
    if (!ok) failures++;
}
}

int main(int argc, char** argv) {
    const std::string path = argc > 1 ? argv[1] : "keysprobe-keys.txt";

    std::cout << "Defaults" << std::endl;
    check(Keys::code(Keys::Forward, 0) == GLFW_KEY_W && Keys::code(Keys::Interact, 0) == GLFW_KEY_E && Keys::code(Keys::Loot, 0) == GLFW_KEY_F,
          "W forward, E interact, F loot");
    check(Keys::code(Keys::Use, 0) == Keys::MouseBase + GLFW_MOUSE_BUTTON_LEFT && Keys::code(Keys::Look, 0) == Keys::MouseBase + GLFW_MOUSE_BUTTON_RIGHT,
          "left click uses, right click looks");
    check(Keys::code(Keys::Remove, 0) == GLFW_KEY_X && Keys::code(Keys::Remove, 1) == GLFW_KEY_DELETE, "X or Delete removes");
    check(Keys::code(Keys::Hotbar9, 0) == GLFW_KEY_9 && Keys::code(Keys::Skill4, 0) == GLFW_KEY_F4, "9 the ninth slot, F4 the fourth skill");
    check(!Keys::anyConflict(), "no clashes among the defaults");
    std::set<std::string> ids;
    bool named = true, bindable = true;
    for (int a = 0; a < Keys::Count; a++) {
        const Keys::ActionInfo& info = Keys::info(static_cast<Keys::Action>(a));
        ids.insert(info.id);
        named = named && info.name[0] != 0 && info.group[0] != 0;
        for (int s = 0; s < Keys::Slots; s++) {
            if (info.defaults[s] != Keys::None) bindable = bindable && Keys::bindable(info.defaults[s]);
        }
    }
    check(static_cast<int>(ids.size()) == Keys::Count, "every action has its own id (" + std::to_string(ids.size()) + ")");
    check(named && bindable, "every action is named and its defaults can be bound");

    std::cout << "Names" << std::endl;
    check(Keys::keyName(GLFW_KEY_SPACE) == "Space" && Keys::keyName(GLFW_KEY_RIGHT_SHIFT) == "Shift" && Keys::keyName(GLFW_KEY_F12) == "F12",
          "Space, Shift, F12");
    check(Keys::keyName(Keys::MouseBase + 3) == "mouse 4" && Keys::keyName(GLFW_KEY_KP_5) == "Num 5", "mouse 4, Num 5");
    check(Keys::label(Keys::Remove) == "X or Delete" && Keys::label(Keys::Remove, true) == "X OR DELETE", "the hint says X or Delete");
    check(Keys::first(Keys::Use, true) == "LEFT CLICK", "the HUD says LEFT CLICK");
    bool roundTrip = true;
    for (int code = GLFW_KEY_SPACE; code <= GLFW_KEY_LAST; code++) {
        if (!Keys::bindable(code)) continue;
        roundTrip = roundTrip && Keys::parseFileName(Keys::fileName(code)) == code && Keys::keyName(code).rfind("Key ", 0) != 0;
    }
    for (int code = Keys::MouseBase; code < Keys::MouseBase + Keys::MouseButtons; code++) {
        roundTrip = roundTrip && Keys::parseFileName(Keys::fileName(code)) == code;
    }
    check(roundTrip, "every bindable key has a name, and its file name reads back");
    check(!Keys::bindable(GLFW_KEY_ESCAPE) && !Keys::bindable(Keys::None) && !Keys::bindable(GLFW_KEY_UNKNOWN), "Esc and no key can't be bound");
    Keys::setLayoutNamer([](int key) -> const char* { return key == GLFW_KEY_SEMICOLON ? "\xC3\xB6" : key == GLFW_KEY_Q ? "a" : nullptr; });
    check(Keys::keyName(GLFW_KEY_SEMICOLON) == "\xD6" && Keys::keyName(GLFW_KEY_Q) == "A" && Keys::keyName(GLFW_KEY_W) == "W",
          "a Finnish layout's \xC3\xB6 key is \xC3\x96, an AZERTY Q is A");
    Keys::setLayoutNamer(nullptr);

    std::cout << "Binding" << std::endl;
    Keys::bind(Keys::Interact, 0, GLFW_KEY_F);
    std::vector<Keys::Action> with = Keys::conflicts(Keys::Interact, 0);
    check(with.size() == 1 && with[0] == Keys::Loot && Keys::anyConflict(), "E moved to F clashes with loot");
    check(Keys::first(Keys::Interact) == "F", "the hint says F");
    Keys::bind(Keys::Interact, 1, GLFW_KEY_F);
    check(Keys::code(Keys::Interact, 0) == Keys::None && Keys::code(Keys::Interact, 1) == GLFW_KEY_F, "one key twice in an action is once");
    Keys::bind(Keys::Interact, 0, GLFW_KEY_ESCAPE);
    check(Keys::code(Keys::Interact, 0) == Keys::None, "binding Esc does nothing");
    Keys::bind(Keys::Sprint, 0, GLFW_KEY_RIGHT_CONTROL);
    with = Keys::conflicts(Keys::Sprint, 0);
    check(with.size() == 2, "Right Ctrl for sprint clashes with Ctrl's crouch and zoom (" + std::to_string(with.size()) + ")");
    check(Keys::conflicts(Keys::Crouch, 0).size() == 1, "crouch and zoom still share Ctrl by design: crouch clashes only with sprint");
    Keys::bind(Keys::Shield, 1, Keys::None);
    check(Keys::label(Keys::Shield) == "Q", "an emptied second key is gone from the hint");
    Keys::bind(Keys::Map, 0, Keys::MouseBase + 4);

    std::cout << "File" << std::endl;
    check(Keys::save(path), "saved to " + path);
    Keys::resetDefaults();
    check(!Keys::anyConflict() && Keys::code(Keys::Interact, 0) == GLFW_KEY_E, "reset to defaults");
    check(Keys::load(path), "loaded");
    check(Keys::code(Keys::Interact, 0) == Keys::None && Keys::code(Keys::Interact, 1) == GLFW_KEY_F && Keys::code(Keys::Sprint, 0) == GLFW_KEY_LEFT_CONTROL
              && Keys::code(Keys::Shield, 1) == Keys::None && Keys::code(Keys::Map, 0) == Keys::MouseBase + 4,
          "what was saved came back");
    {
        std::ofstream broken(path);
        broken << "# a comment\nforward UP -\nno_such_action W\njump NOT_A_KEY ESCAPE\nloot\nback S S\n";
    }
    Keys::resetDefaults();
    check(Keys::load(path), "a hand-edited file loads");
    check(Keys::code(Keys::Forward, 0) == GLFW_KEY_UP && Keys::code(Keys::Jump, 0) == Keys::None && Keys::code(Keys::Jump, 1) == Keys::None
              && Keys::code(Keys::Loot, 0) == Keys::None && Keys::code(Keys::Back, 1) == Keys::None && Keys::code(Keys::Use, 0) == Keys::MouseBase,
          "its keys are read, the bad ones skipped, the missing actions kept");
    std::remove(path.c_str());
    Keys::resetDefaults();
    check(!Keys::load(path), "no file: the defaults");

    std::cout << "Server texts" << std::endl;
    Keys::bind(Keys::Loot, 0, GLFW_KEY_G);
    check(Keys::fillDefaults("has been slain! Press [F] by it for a share of its hoard.") == "has been slain! Press G by it for a share of its hoard.",
          "Press [F] becomes Press G");
    check(Keys::fillDefaults("Get off first ([E])") == "Get off first (E)" && Keys::fillDefaults("map ([M]): go") == "map (M): go", "[E] and [M]");
    check(Keys::fillDefaults("[1] list [unknown] and [") == "1 list [unknown] and [", "an unknown bracket stays");
    Keys::resetDefaults();

    std::cout << (failures == 0 ? "All passed" : std::to_string(failures) + " failed") << std::endl;
    return failures == 0 ? 0 : 1;
}
