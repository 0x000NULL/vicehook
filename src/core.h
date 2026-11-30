#pragma once

void vhLog(const char* fmt, ...);

// overlay.cpp
void overlayStart();
void overlayBeginFrame();  // script thread, before scripts run
void overlayEndFrame();    // script thread, after: publishes the frame's draw list
