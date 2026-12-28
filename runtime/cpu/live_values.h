#pragma once
// The hooks that keep the live panel's list of the title's named values true (live_values.cpp).
#include <cstdint>

void LiveValues_Registered(uint8_t* base, uint32_t object, uint32_t name, uint32_t type,
                           uint32_t field);
void LiveValues_Allocated(uint32_t block, uint32_t size);
