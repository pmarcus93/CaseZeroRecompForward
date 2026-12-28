// See metal_hud.h.
#import <QuartzCore/CAMetalLayer.h>

#include "metal_hud.h"

#include <cstdio>

void MetalHud_Show(void* metalLayer, bool on)
{
    @autoreleasepool
    {
        CAMetalLayer* layer = (__bridge CAMetalLayer*)metalLayer;
        if (@available(macOS 13.0, *))
        {
            // The one key and value Apple documents; nil is the layer's default, no overlay.
            layer.developerHUDProperties = on ? @{ @"mode" : @"default" } : nil;
            fprintf(stderr, "[host] Metal overlay %s\n", on ? "on" : "off");
        }
        else
            fprintf(stderr, "[host] the Metal overlay needs macOS 13\n");
    }
}
