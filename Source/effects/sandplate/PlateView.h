#pragma once
#include "PluginProcessor.h"
#include <juce_opengl/juce_opengl.h>

// The moving picture: a brass plate with sand on it and two horns you can drag. Drawn with OpenGL in engraved lines.
// If OpenGL is missing, or the user asks for the flat view, the same plate is drawn from above with ordinary 2D graphics.
class PlateView : public juce::Component, private juce::OpenGLRenderer, private juce::Timer
{
public:
    explicit PlateView (SandPlateProcessor&);
    ~PlateView() override;

    void setFlat (bool);
    bool isFlat() const { return flat; }
    void resetCamera() { yaw = -0.45f; pitch = 0.62f; }
    std::function<void()> onFallback;              // called once if OpenGL could not start

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    struct V3 { float x = 0, y = 0, z = 0; };
    struct Camera { V3 eye, right, up, front; float tanX = 1, tanY = 1; std::array<float, 16> m {}; };
    struct Mesh { std::vector<float> v; std::vector<juce::uint32> i; };       // position 3, normal 3, line coordinate 2
    struct Buffers { juce::uint32 vao = 0, vbo = 0, ibo = 0; int count = 0; };

    void newOpenGLContextCreated() override;
    void renderOpenGL() override;
    void openGLContextClosing() override;
    void timerCallback() override;

    Camera camera (float aspect) const;
    void ray (juce::Point<float>, V3& from, V3& dir) const;
    int hornAt (juce::Point<float>) const;                                    // 0 left, 1 right, -1 none
    juce::Point<float> plateAt (juce::Point<float>, float height) const;      // 0..1 across and front to back
    juce::Rectangle<float> flatPlate() const;
    float hornHeight() const;

    void moveSand (int steps);
    template <typename Fn> static void surface (Mesh&, int nu, int nv, Fn&&);
    static void addHorn (Mesh&, float x, float y, float z);
    void upload (Buffers&, const Mesh&);
    void draw (const Buffers&, juce::Colour wash, float dens, float dark, bool shadow);

    SandPlateProcessor& proc;
    juce::OpenGLContext context;
    std::unique_ptr<juce::OpenGLShaderProgram> solid, dots;
    juce::uint32 dotVao = 0, dotVbo = 0;
    Buffers floorB, wallB, footB, edgeB, plateB, hornB[2];
    std::atomic<bool> ready { false }, failed { false };
    std::atomic<float> yaw { -0.45f }, pitch { 0.62f }, zoom { 4.6f };
    bool flat = false, attached = false; int waited = 0;

    // sand and plate movement, touched by one drawing thread at a time
    static constexpr int grid = 40, grains = 9000;
    std::vector<float> shapes, field, shake, sand, dotData;
    std::array<float, plate::numPatterns> slow {}; int lead = 0; float amp = 0, clock = 0; juce::Random rnd;
    double lastTime = 0, owed = 0;

    int held = -1; juce::Point<float> grab, lastDrag; bool hot = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PlateView)
};
