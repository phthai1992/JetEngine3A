#pragma once

struct ANativeWindow;
struct ANativeActivity;
struct android_app;

// Invalid fixture: Android native ownership must never enter a public contract.
struct AndroidNativeLeak final {
    ANativeWindow* window = nullptr;
    ANativeActivity* activity = nullptr;
    android_app* glue = nullptr;
};
