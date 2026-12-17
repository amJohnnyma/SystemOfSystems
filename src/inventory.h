#ifndef INVENTORY_H
#define INVENTORY_H

#include "item.h"
#include "world_types.h"
#include <cstdint>
#include <cstddef>
#include <vector>
#include <algorithm>



struct Inventory
{
// special slots (why no enum? idk)
    static constexpr int QuickHotbar = -1;
    static constexpr int QuickMain = -2;



    // All slots live in ONE vector.
    // Slots 0-8 are the hotbar by default.
    std::vector<ItemStack> slots;

    // Number of slots reserved for the hotbar.
    size_t hotbar_size;

    // Currently selected hotbar position.
    size_t selected_hotbar_slot;

    explicit Inventory(
            size_t slot_count = 54,
            size_t hotbar_count = 10
            )
        : slots(slot_count),
        hotbar_size(std::min(slot_count, hotbar_count)),
        selected_hotbar_slot(hotbar_size)
    {
    }

    const ItemStack* selectedItem() const
    {
        if (selected_hotbar_slot >= hotbar_size)
            return nullptr;

        return &slots[selected_hotbar_slot];
    }

    size_t size() const
    {
        return slots.size();
    }

    // Which item and where in the inventory
    // CAN BE RECURSIVE
    ItemStack insertItem(const ItemStack& is, int index, const ItemRegistry& registry)
    {

        if (is.empty()) return ItemStack();

        const ItemDefinition& def = registry.at(is.item_id);

        if (index >= 0)
        {
            return insertAt(is, static_cast<size_t>(index), def);
        }

        if (index == QuickHotbar || index == QuickMain)
        {
            return quickInsert(is, index, def);
        }

        return is; // invalid index nothing placed

    }

    private:
    bool isHotbarSlot(size_t index) const {return index < hotbar_size;}

    // may this stack be placed in this slot at all
    // Add new rules here
    bool canPlace(size_t index, const ItemDefinition& def) const
    {
        if (isHotbarSlot(index) && !def.can_go_hotbar) return false;
        // New rule example:
        // e.g. if (isArmorSlot(index) && def.category != ItemCategory::Armor) return false;
        return true;
    }

    bool canMerge(const ItemStack& slot, const ItemStack& incoming) const
    {
        return slot.item_id == incoming.item_id;
        // examples of more rules
        // && slot.instance_uid == 0 && incoming.instance_uid == 0
        // cannot merge if item uses durability 
    }

    bool canSwap(size_t index, const ItemStack& incoming, const ItemDefinition& def) const
    {
        return canPlace(index, def) && incoming.count <= def.max_stack;
    }


    ItemStack placeInto(size_t index, const ItemStack& is, const ItemDefinition& def)
    {
        ItemStack& slot = slots[index];

        if (!canPlace(index, def)) return is;
        if (!slot.empty() && !canMerge(slot,is)) return is;

        const uint32_t current = slot.empty() ? 0 : slot.count;
        const uint32_t space = def.max_stack > current ? def.max_stack - current : 0;
        const uint32_t moved = std::min(is.count, space);

        if (moved == 0) return is;

        if (slot.empty()) slot = is;
        slot.count = current + moved;

        ItemStack rest = is;
        rest.count -= moved;
        return rest.empty() ? ItemStack() : rest;
    }

    ItemStack insertAt(const ItemStack& is, size_t index, const ItemDefinition& def)
    {
        if (index >= slots.size()) return is;

        ItemStack& slot = slots[index];

        // occupied by something that cant merge
        if (!slot.empty() && !canMerge(slot,is))
        {
            if (!canSwap(index, is, def)) return is;

            ItemStack displaced = slot;
            slot = is;
            return displaced;
        }

        return placeInto(index, is, def);
    }

    ItemStack quickInsert(ItemStack is, int mode, const ItemDefinition& def)
    {
        const size_t begin = (mode == QuickHotbar) ? 0 : hotbar_size;
        const size_t end = (mode == QuickHotbar) ? hotbar_size : slots.size();

        for (int pass = 0; pass < 2 && !is.empty(); pass++)
        {
            const bool want_empty = (pass == 1);

            for (size_t i = begin; i < end && !is.empty(); i ++)
            {
                if (slots[i].empty() != want_empty) continue;
                is = placeInto(i, is, def);
            }
        }

        return is.empty() ? ItemStack() : is;
    }
    

};

#endif
