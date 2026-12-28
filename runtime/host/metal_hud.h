#pragma once
// APPLE'S METAL OVERLAY (the "Metal Performance HUD"), switched while the game runs. The system
// draws it, in the top right corner, from what it knows about the window's layer. Started with
// MTL_HUD_ENABLED=1 in the environment it belongs to the system for the whole run, and nothing here
// is called. Needs macOS 13.
void MetalHud_Show(void* metalLayer, bool on);
