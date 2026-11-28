// Handing keyboard focus back to the host (Windows).
//
// The plugin window is a web view, and a web view lives in its own process. Clicking it moves keyboard focus
// out of the host's process. FL Studio then treats the plugin as unfocused and stops sending it the MIDI keyboard
// until another channel is selected. The cure is to give focus straight back to a window that belongs to the host.
// Mouse capture is separate from keyboard focus, so a drag that is under way carries on.
#if defined(_WIN32)
 #define WIN32_LEAN_AND_MEAN
 #define NOMINMAX
 #include <windows.h>

void kalimbaReturnFocusToHost (void* nativeHandle)
{
    HWND mine = (HWND) nativeHandle;
    if (mine == nullptr) return;
    HWND host = GetParent (mine);
    if (host == nullptr) return;                                     // standalone app: there is no host to hand back to

    GUITHREADINFO info;
    info.cbSize = sizeof (info);
    if (! GetGUIThreadInfo (0, &info)) return;                       // 0 = whichever thread owns the foreground window
    HWND focus = info.hwndFocus;
    if (focus == nullptr || focus == mine || ! IsChild (mine, focus)) return;   // focus is not inside our web view: leave it alone

    if (HWND above = GetParent (host)) host = above;                 // FL Studio listens on the window above the plugin's container
    SetFocus (host);
}
#else
void kalimbaReturnFocusToHost (void*) {}
#endif
