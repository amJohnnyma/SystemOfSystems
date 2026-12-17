#ifndef INVENTORY_H
#define INVENTORY_H

#include "item.h"
#include <cstdint>
#include <cstddef>
#include <vector>
#include <algorithm>

struct ItemStack
{
    // References an ItemDefinition in ItemRegistry.
    // ID 0 is reserved for empty slots.
    uint32_t item_id = 0;

    // Number of identical items in this slot.
    uint32_t count = 0;

    // Unique identity when necessary, e.g. a specific sword.
    // 0 means no unique identity is assigned.
    uint64_t instance_uid = 0;

    // Remaining durability, for nonstackable equipment.
    uint32_t durability = 0;

    bool empty() const
    {
        return item_id == 0 || count == 0;
    }
    ItemStack() = default;
    ItemStack(const ItemStack&) = default;

    ItemStack& operator=(const ItemStack& other)
    {
        if (this == &other) return *this; // self-assignment guard

        item_id      = other.item_id;
        count        = other.count;
        instance_uid = other.instance_uid;
        durability   = other.durability;
        return *this;
    }

};

// can be either open or matching, depends on the use
struct ValidIndex
{
    std::vector<int> matching_indices;
    int open_index = -1;
};

struct Inventory
{
    // All slots live in ONE vector.
    // Slots 0-8 are the hotbar by default.
    std::vector<ItemStack> slots;

    // Number of slots reserved for the hotbar.
    size_t hotbar_size = 10;

    // Currently selected hotbar position.
    size_t selected_hotbar_slot = hotbar_size;

    explicit Inventory(
            size_t slot_count = 54,
            size_t hotbar_count = 10
            )
        : slots(slot_count),
        hotbar_size(std::min(slot_count, hotbar_count))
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
        ItemStack overflow = is;

        ValidIndex vIdx;

        // first check for "quick insert" (find first open slot)
        if (index == -1 || index == -2)
        {
            vIdx = findOpenIndex(index, is.item_id); 

            if (vIdx.open_index == -1 && vIdx.matching_indices.empty())
            {
                // No space found
                return overflow;
            }

            // insert matching first
            for (const auto& idx : vIdx.matching_indices)
            {
                // RECURSIVE
                ItemStack tmp = insertItem(overflow, idx, registry);
                overflow = tmp;

                if (overflow.count <= 0)
                {
                    return ItemStack();
                }
            }
            // if there is still an overflow then insert into empty
            if (vIdx.open_index != -1)
            {
                return insertItem(overflow, vIdx.open_index, registry);
            }
            return overflow;


        }
        else if (index >= 0 && index < slots.size())
        {
            return insert(is, index, registry);
        }

        return overflow;




    }



    // IN RECURSIVE CALLS
    ItemStack insert(const ItemStack& is, int index, const ItemRegistry& registry)
    {
        // Merge
        if (slots[index].item_id == is.item_id)
        {
            return merge(is, index, registry);
        }
        // no item in slot just insert
        else if (slots[index].item_id == 0)
        {
            return insertIntoEmpty(is, index, registry);
        }

        if (index < hotbar_size && !itemCanGoHotbar(is.item_id, registry)) return is;
        if (is.count > registry.at(is.item_id).max_stack) return is;

// theres already an item in this slot so switch
        ItemStack curr = slots[index];
        slots[index] = is;        

        return curr; 
    }


    ItemStack merge(const ItemStack& is, int index, const ItemRegistry& registry)
    {
        ItemStack& slot = slots[index];
        if (index < hotbar_size && !itemCanGoHotbar(is.item_id, registry))
        {
            return is;
        }

        const uint32_t max_stack = registry.at(is.item_id).max_stack;
        const uint32_t space = max_stack > slot.count ? max_stack - slot.count : 0;
        const uint32_t moved = std::min(is.count, space);

        slot.count += moved;
        ItemStack overflow = is;
        overflow.count -= moved;
        return overflow.count == 0 ? ItemStack() : overflow;
    }

    ItemStack insertIntoEmpty(const ItemStack& is, int index, const ItemRegistry& registry)
    {

        if (index < hotbar_size && !itemCanGoHotbar(is.item_id, registry))
        {
            return is;
        }

        const uint32_t moved = std::min(is.count, registry.at(is.item_id).max_stack);

        slots[index] = is;
        slots[index].count = moved;

        ItemStack rest = is;
        rest.count -= moved;
        return rest.count == 0 ? ItemStack() : rest;
    }


    ValidIndex findOpenIndex(int type, uint32_t item_id)
    {
        ValidIndex ret;
        ret.matching_indices = {};
        ret.open_index= -1;
        // Searches for hotbar slot
        if (type == -1)
        {
            for (int i = 0; i < hotbar_size; i ++)
            {
                if (slots[i].item_id == item_id)
                {
                    ret.matching_indices.push_back(i);
                }
                if (slots[i].empty() && ret.open_index == -1)
                {
                    ret.open_index = i;
                }
            }
        }
        // Searches for non hotbar slot
        else if (type == -2)
        {

            for (int i = hotbar_size; i < slots.size(); i ++)
            {
                if (slots[i].item_id == item_id)
                {
                    ret.matching_indices.push_back(i);
                }
                if (slots[i].item_id == 0 && ret.open_index == -1)
                {
                    ret.open_index = i;
                }
            }
        }
        return ret; // returns an empty struct on failed conditions
    }

    const bool itemCanGoHotbar(uint32_t ID, const ItemRegistry& registry)
    {
        return registry.at(ID).can_go_hotbar;
    }
};

#endif
