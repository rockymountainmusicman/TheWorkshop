// Windows only. Opens The Workshop's plugin window from a real mouse click, once with a standalone-style main window and once
// with The Workshop inside another program's window (as in a DAW), and checks which window is in front.
#include <cstdio>
#include "PluginWindow.h"
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static int failures = 0;
#define CHECK(cond, ...) do { const bool ok = (cond); if (! ok) ++failures; std::printf (ok ? "  ok:   " : "  FAIL: "); std::printf (__VA_ARGS__); std::printf ("\n"); std::fflush (stdout); } while (0)

struct NoEditorProcessor : juce::AudioProcessor
{
    NoEditorProcessor() { addParameter (new juce::AudioParameterFloat ({ "a", 1 }, "A", 0.0f, 1.0f, 0.5f)); }
    const juce::String getName() const override { return "Test"; }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
};

static void pump (int ms = 400) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
static HWND handle (juce::Component& c) { return static_cast<HWND> (c.getWindowHandle()); }
static HWND rootOf (juce::Component& c) { return GetAncestor (handle (c), GA_ROOT); }

static bool isAbove (HWND a, HWND b)      // a nearer to the viewer than b
{
    for (HWND w = GetTopWindow (nullptr); w != nullptr; w = GetWindow (w, GW_HWNDNEXT))
    {
        if (w == a) return true;
        if (w == b) return false;
    }
    return false;
}

static HWND makeForeignWindow (int x, int y, int w, int h)
{
    static const ATOM cls = [] { WNDCLASSW c {}; c.lpfnWndProc = DefWindowProcW; c.hInstance = GetModuleHandleW (nullptr);
                                 c.lpszClassName = L"WorkshopTestHost"; return RegisterClassW (&c); }();
    juce::ignoreUnused (cls);
    HWND hwnd = CreateWindowExW (0, L"WorkshopTestHost", L"Host", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, x, y, w, h,
                                 nullptr, nullptr, GetModuleHandleW (nullptr), nullptr);
    ShowWindow (hwnd, SW_SHOW);
    return hwnd;
}

static void click (juce::Component& c)
{
    RECT r; GetWindowRect (handle (c), &r);
    SetCursorPos (r.left + 40, r.top + 40);
    pump (100);
    INPUT in[2] {};
    in[0].type = in[1].type = INPUT_MOUSE;
    in[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    in[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput (2, in, sizeof (INPUT));
    pump();
}

struct Workshop : juce::Component
{
    Workshop() { setSize (900, 650); addAndMakeVisible (button); button.setBounds (0, 0, 120, 120); }
    juce::TextButton button { "Open plugin window" };
};

static void run (const char* name, Workshop& shop)
{
    std::printf ("%s\n", name);
    NoEditorProcessor proc;
    std::unique_ptr<PluginWindow> win;
    int clicks = 0;
    shop.button.onClick = [&]
    {
        ++clicks;
        if (win != nullptr) win->bringForward();
        else win = std::make_unique<PluginWindow> (proc, "Plugin", shop, [] {});
    };
    pump();
    HWND main = rootOf (shop);

    click (shop);
    if (win == nullptr) { CHECK (false, "the click reached the button"); return; }
    win->setTopLeftPosition (win->getX() + 350, win->getY() + 250);      // clear of the button
    pump (100);
    HWND plug = handle (*win);
    CHECK (isAbove (plug, main), "opens in front");
    CHECK (GetForegroundWindow() == plug, "opens active");

    SetForegroundWindow (main);
    SetWindowPos (main, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    pump();
    CHECK (isAbove (plug, main), "stays in front when the main window is used");

    HWND other = makeForeignWindow (50, 50, 1000, 700);
    SetWindowPos (other, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    pump();
    CHECK (isAbove (other, plug), "another program's window can cover it");
    DestroyWindow (other);
    pump();

    click (shop);
    CHECK (clicks == 2 && isAbove (plug, main) && GetForegroundWindow() == plug, "second click brings it forward and makes it active");

    win->setMinimised (true);
    pump();
    CHECK (IsIconic (plug) != 0, "can be minimised");
    click (shop);
    CHECK (clicks == 3 && ! IsIconic (plug) && isAbove (plug, main), "click brings it back from minimised");

    ShowWindow (main, SW_MINIMIZE);
    pump();
    CHECK (! IsWindowVisible (plug), "goes away with a minimised main window");
    ShowWindow (main, SW_RESTORE);
    pump();
    CHECK (IsWindowVisible (plug) && isAbove (plug, main), "comes back with it");

    win.reset();
    pump();
    CHECK (IsWindow (main) && IsWindowVisible (main), "closing it leaves the main window alone");
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;

    {
        juce::DocumentWindow app ("Standalone", juce::Colours::black, juce::DocumentWindow::allButtons);
        app.setUsingNativeTitleBar (true);
        Workshop shop;
        app.setContentNonOwned (&shop, true);
        app.setTopLeftPosition (60, 60);
        app.setVisible (true);
        app.toFront (true);

        // Without an owner the main window does cover it: this is the fault the owner fixes.
        juce::DocumentWindow loose ("Loose", juce::Colours::black, juce::DocumentWindow::allButtons);
        loose.setUsingNativeTitleBar (true);
        loose.centreWithSize (300, 200);
        loose.setVisible (true);
        loose.toFront (true);
        pump();
        SetWindowPos (rootOf (shop), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        pump();
        std::printf ("Window without an owner\n");
        CHECK (! isAbove (handle (loose), rootOf (shop)), "is covered by the main window (the old behaviour)");
        loose.setVisible (false);

        run ("Standalone", shop);
    }

    HWND host = makeForeignWindow (60, 60, 960, 720);
    {
        Workshop shop;
        shop.addToDesktop (0, host);
        shop.setVisible (true);
        run ("Inside a DAW window", shop);

        std::printf ("DAW moves or closes its window\n");
        NoEditorProcessor proc;
        PluginWindow win (proc, "Plugin", shop, [] {});
        pump();
        HWND host2 = makeForeignWindow (120, 60, 960, 720);
        SetParent (handle (shop), host2);
        win.followOwner();
        SetWindowPos (host2, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        pump();
        CHECK (isAbove (handle (win), host2), "follows The Workshop into another window");
        DestroyWindow (host);
        pump();
        CHECK (! win.nativeWindowLost(), "survives the old window closing");

        SetWindowPos (host2, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        PluginWindow win2 (proc, "Plugin 2", shop, [] {});
        pump();
        SetWindowPos (host2, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        pump();
        CHECK (isAbove (handle (win2), host2), "is in front of an always-on-top DAW window");

        DestroyWindow (host2);
        pump();
        CHECK (win.nativeWindowLost(), "notices when Windows closed it together with the DAW window");
    }

    std::printf (failures == 0 ? "All passed\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
