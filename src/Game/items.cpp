#include "items.hpp"

namespace Tomulo {
    namespace Items {
        const std::vector<Item>& catalog() {
            static const std::vector<Item> items = {
                {"hand", "Empty hand", Kind::Hand, ""},
                {"crafting_table", "Crafting table", Kind::Placeable, "crafting_table"},
                {"shovel", "Shovel", Kind::Shovel, ""},
                {"pickaxe", "Pickaxe", Kind::Pickaxe, ""},
                {"axe", "Axe", Kind::Axe, ""},
                {"bucket", "Bucket", Kind::Bucket, ""},
                {"iron_bucket", "Iron bucket", Kind::Bucket, ""},
                {"chisel", "Chisel", Kind::Chisel, ""},
                {"fishing_rod", "Fishing rod", Kind::FishingRod, ""},
                {"sword", "Sword", Kind::Sword, ""},
                {"bow", "Bow", Kind::Bow, ""},
                {"leveller", "Leveller", Kind::Leveller, ""},
                {"staff", "Staff", Kind::Staff, ""},
            };
            return items;
        }

        const Item* find(const std::string& id) {
            for (const Item& item : catalog()) {
                if (item.id == id) {
                    return &item;
                }
            }
            return nullptr;
        }

        bool removesWithLeftClick(const Item&) {
            return false;
        }

        bool removesWithRightClick(const Item& item) {
            return item.kind == Kind::Hand;
        }

        bool digs(const Item& item) {
            return item.kind == Kind::Shovel || item.kind == Kind::Pickaxe || item.kind == Kind::Bucket || item.kind == Kind::Leveller;
        }

        bool chops(const Item& item) {
            return item.kind == Kind::Axe;
        }

        Hotbar::Hotbar() {
            setSlots(defaultLoadout());
        }

        std::vector<std::string> Hotbar::defaultLoadout() {
            // Empty hands: the shovel and axe the server gives go in their own slots (Application::loadBag), and
            // everything else (the pickaxe, the chisel, the buckets, the crafting table) is crafted and put on the
            // hotbar by hand once there is one to put there.
            return {"hand", "hand", "hand", "hand", "hand", "hand", "hand", "hand", "hand"};
        }

        void Hotbar::setSlots(const std::vector<std::string>& itemIds) {
            slots.clear();
            for (const std::string& id : itemIds) {
                if (slots.size() == MaxSlots) {
                    break;
                }
                const Item* item = find(id);
                slots.push_back(item != nullptr ? item : find("hand"));
            }
            if (slots.empty()) {
                slots.push_back(find("hand"));
            }

            if (selectedIndex >= slots.size()) {
                selectedIndex = 0;
            }
        }

        size_t Hotbar::size() const {
            return slots.size();
        }

        const Item& Hotbar::slot(size_t index) const {
            return *slots.at(index);
        }

        size_t Hotbar::getSelectedIndex() const {
            return selectedIndex;
        }

        const Item& Hotbar::selected() const {
            return *slots[selectedIndex];
        }

        bool Hotbar::select(size_t index) {
            if (index >= slots.size() || index == selectedIndex) {
                return false;
            }
            selectedIndex = index;
            return true;
        }

        bool Hotbar::cycle(int steps) {
            long count = static_cast<long>(slots.size());
            long index = (static_cast<long>(selectedIndex) + steps) % count;
            if (index < 0) {
                index += count;
            }
            return select(static_cast<size_t>(index));
        }
    }
}
