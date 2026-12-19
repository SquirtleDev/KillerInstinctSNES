#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
struct SDL_Window;
union SDL_Event;
#include "display_layout.h"
#include "frame_views.h"
void KiFeaturesInit(void);
bool KiSidebarEnabled(void);
void KiPrepareFrame(int drawable_w,int drawable_h,int *frame_w,int *frame_h);
int KiDrawFrame(uint8_t *dst,size_t pitch,const uint8_t *field,int frame_w,int frame_h,double alpha);
int KiPresentFrame(const uint8_t *field,int field_w,int field_h,int drawable_w,int drawable_h,SnesDesktopPresentSurface *out_surface);
void KiComputeViewport(int frame_w,int frame_h,int drawable_w,int drawable_h,SnesDisplayViewport *viewport);
void KiAttachWindow(struct SDL_Window *window);
int KiWindowBaseWidth(int frame_w);
int KiWindowBaseHeight(void);
int KiHandleEvent(const union SDL_Event *event);
bool KiFrameBegin(uint32_t *inputs);
void KiFrameEnd(void);
void KiHaptic(int strength); /* 1 button, 2 hit; iOS bridge / no-op elsewhere */
