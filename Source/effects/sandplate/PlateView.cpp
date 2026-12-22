#include "PlateView.h"
#include "Look.h"

using namespace juce::gl;

namespace
{
constexpr float half = 1.25f, plateY = 0.77f, tau = juce::MathConstants<float>::twoPi;
float across (float v) { return (v - 0.5f) * 2.0f * half; }

const char* solidVertex = R"(#version 150
in vec3 p; in vec3 n; in vec2 h;
uniform mat4 vp; uniform float sh;
out vec3 P; out vec3 N; out vec2 H;
const vec3 L = vec3(-0.45, 0.8, 0.4);
void main() {
    vec3 q = p;
    if (sh > 0.5) { q = p - L * (max(p.y, 0.0) / L.y); q.y = 0.004; }   // the shadow: the same shape laid on the floor
    P = q; N = n; H = h; gl_Position = vp * vec4(q, 1.0);
})";

const char* solidFragment = R"(#version 150
in vec3 P; in vec3 N; in vec2 H;
uniform vec3 eye; uniform vec3 wash; uniform float dens; uniform float dark; uniform float sh;
out vec4 o;
const vec3 INK = vec3(0.11, 0.12, 0.125);
const vec3 MIST = vec3(0.788, 0.804, 0.788);
float line(float h, float d) {
    float w = fwidth(h) + 1e-5, l = abs(fract(h) - 0.5) * 2.0;
    return d <= 0.01 ? 0.0 : mix(smoothstep(1.0 - d - w * 1.6, 1.0 - d + w * 1.6, l), d, smoothstep(0.35, 0.9, w));
}
void main() {
    float fog = smoothstep(6.0, 17.0, distance(P, eye));
    if (sh > 0.5) {
        float c = line((P.x * 0.8 + P.z) * 22.0 + sin(P.x * 5.0) * 0.1, 0.5);
        if (c < 0.35) discard;
        o = vec4(mix(INK, MIST, max(fog, 0.25)), 1.0); return;
    }
    vec3 n = normalize(N), v = normalize(eye - P);
    if (dot(n, v) < 0.0) n = -n;
    float l = dot(n, normalize(vec3(-0.45, 0.8, 0.4))) * 0.5 + 0.5, rim = pow(1.0 - abs(dot(n, v)), 3.0);
    float d = clamp(dark + (1.0 - l) * 1.1 + rim * 0.6 - 0.04, 0.0, 0.96);
    float wob = sin(H.x * 2.3 + H.y * 0.7) * 0.12 + sin(H.x * 7.1) * 0.05;      // a hand that isn't quite steady
    float c = max(line(H.y * dens + wob, d), line(H.x * dens + wob, clamp((d - 0.42) * 1.4, 0.0, 0.9)));
    o = vec4(mix(mix(wash * (0.86 + 0.22 * l), INK, c * 0.92), MIST, fog), 1.0);
})";

const char* dotVertex = R"(#version 150
in vec3 p; uniform mat4 vp; uniform float s;
void main() { gl_Position = vp * vec4(p, 1.0); gl_PointSize = clamp(s / gl_Position.w, 1.2, 12.0); })";

const char* dotFragment = R"(#version 150
out vec4 o;
void main() { vec2 q = gl_PointCoord - 0.5; if (dot(q, q) > 0.25) discard; vec3 c = vec3(0.3, 0.17, 0.1); o = vec4(q.x + q.y < -0.15 ? c * 1.9 : c, 1.0); })";

const juce::Colour brass { 0xffdbbd73 }, copperWash { 0xffd48c66 }, ironWash { 0xff99a2a3 }, wood { 0xff9e7054 }, floorWash { 0xffc9c3b8 }, paleWash { 0xffdee2dc };
}

//==============================================================================
PlateView::PlateView (SandPlateProcessor& p) : proc (p)
{
    const int w = grid + 1;
    shapes.resize ((size_t) (plate::numPatterns * w * w)); field.assign ((size_t) (w * w), 0.0f); shake = field;
    for (int k = 0; k < plate::numPatterns; ++k) for (int j = 0; j < w; ++j) for (int i = 0; i < w; ++i)
        shapes[(size_t) ((k * w + j) * w + i)] = (float) plate::shapeAt (plate::patterns()[(size_t) k], i / (double) grid, j / (double) grid);
    sand.resize (grains * 2); for (auto& s : sand) s = rnd.nextFloat();
    dotData.resize (grains * 3);
    setOpaque (true);
    setTitle ("Plate with two horns");
    startTimerHz (60);
    setFlat (false);
}

PlateView::~PlateView() { stopTimer(); context.detach(); }

void PlateView::setFlat (bool f)
{
    flat = f; waited = 0;
    if (f) { if (attached) context.detach(); attached = false; }
    else if (! attached)
    {
        ready = false; failed = false;
        context.setOpenGLVersionRequired (juce::OpenGLContext::openGL3_2);
        juce::OpenGLPixelFormat pf; pf.multisamplingLevel = 4; pf.depthBufferBits = 24;
        context.setPixelFormat (pf); context.setMultisamplingEnabled (true);
        context.setRenderer (this); context.setComponentPaintingEnabled (false); context.setContinuousRepainting (false);
        context.attachTo (*this); attached = true;
    }
    repaint();
}

void PlateView::timerCallback()
{
    if (! isShowing()) return;
    if (flat) { if ((++waited & 1) == 0) repaint(); return; }                 // 30 pictures a second is plenty here
    if (ready) context.triggerRepaint();
    else if (failed || ++waited > 240) { setFlat (true); if (onFallback) onFallback(); }      // no working OpenGL within 4 seconds
}

//==============================================================================
PlateView::Camera PlateView::camera (float aspect) const
{
    const float a = yaw, b = pitch, d = zoom * juce::jmax (1.0f, 1.25f / aspect); const V3 t { 0, 0.75f, 0 };
    Camera c; c.front = { -std::sin (a) * std::cos (b), -std::sin (b), -std::cos (a) * std::cos (b) };
    c.eye = { t.x - d * c.front.x, t.y - d * c.front.y, t.z - d * c.front.z };
    c.right = { std::cos (a), 0, -std::sin (a) };
    const auto &r = c.right, &f = c.front;
    c.up = { r.y * f.z - r.z * f.y, r.z * f.x - r.x * f.z, r.x * f.y - r.y * f.x };
    const auto& u = c.up; auto dot = [&c] (const V3& q) { return q.x * c.eye.x + q.y * c.eye.y + q.z * c.eye.z; };
    const float F = 1.0f / std::tan (0.36f), k = F / aspect, n = 0.1f, z = 60.0f, A = -(z + n) / (z - n), B = -2 * z * n / (z - n);
    c.tanX = aspect / F; c.tanY = 1.0f / F;
    c.m = { k * r.x, F * u.x, -A * f.x, f.x, k * r.y, F * u.y, -A * f.y, f.y, k * r.z, F * u.z, -A * f.z, f.z, -k * dot (r), -F * dot (u), A * dot (f) + B, -dot (f) };
    return c;
}

void PlateView::ray (juce::Point<float> q, V3& o, V3& d) const
{
    const float w = (float) juce::jmax (1, getWidth()), h = (float) juce::jmax (1, getHeight()); const auto c = camera (w / h);
    const float x = (q.x / w * 2 - 1) * c.tanX, y = (1 - q.y / h * 2) * c.tanY; o = c.eye;
    d = { c.front.x + c.right.x * x + c.up.x * y, c.front.y + c.right.y * x + c.up.y * y, c.front.z + c.right.z * x + c.up.z * y };
}

float PlateView::hornHeight() const { return 0.84f + proc.apvts.getRawParameterValue ("height")->load() * 0.0075f; }

juce::Rectangle<float> PlateView::flatPlate() const
{
    const auto b = getLocalBounds().toFloat(); const float s = juce::jmin (b.getWidth(), b.getHeight()) * 0.8f; return b.withSizeKeepingCentre (s, s);
}

juce::Point<float> PlateView::plateAt (juce::Point<float> q, float height) const
{
    if (flat) { const auto r = flatPlate(); return { (q.x - r.getX()) / r.getWidth(), (q.y - r.getY()) / r.getHeight() }; }
    V3 o, d; ray (q, o, d); if (d.y > -0.02f) return { -9, -9 };
    const float t = (height - o.y) / d.y; return { (o.x + d.x * t) / (2 * half) + 0.5f, (o.z + d.z * t) / (2 * half) + 0.5f };
}

int PlateView::hornAt (juce::Point<float> q) const
{
    float best[2];
    for (int k = 0; k < 2; ++k)
    {
        const float hx = proc.picture.horn[(size_t) k * 2], hy = proc.picture.horn[(size_t) k * 2 + 1];
        if (flat) { const auto r = flatPlate(); best[k] = q.getDistanceFrom ({ r.getX() + hx * r.getWidth(), r.getY() + hy * r.getHeight() }) / r.getWidth() * 2.5f; continue; }
        V3 o, d; ray (q, o, d); const float l = std::sqrt (d.x * d.x + d.y * d.y + d.z * d.z); d = { d.x / l, d.y / l, d.z / l };
        const V3 c { across (hx) - o.x, hornHeight() + 0.16f - o.y, across (hy) - o.z }; const float t = c.x * d.x + c.y * d.y + c.z * d.z;
        best[k] = std::sqrt (juce::jmax (0.0f, c.x * c.x + c.y * c.y + c.z * c.z - t * t));
    }
    const int k = best[0] < best[1] ? 0 : 1; return best[k] < 0.36f ? k : -1;
}

void PlateView::mouseMove (const juce::MouseEvent& e)
{
    const bool h = hornAt (e.position) >= 0; if (h != hot) { hot = h; setMouseCursor (h ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); }
}

void PlateView::mouseDown (const juce::MouseEvent& e)
{
    held = hornAt (e.position); lastDrag = e.position; if (held < 0) return;
    // the horn is on its way round, so what is dragged is the middle of its path
    const juce::String id = held ? "r_" : "l_"; auto *x = proc.apvts.getParameter (id + "x"), *y = proc.apvts.getParameter (id + "y");
    grab = juce::Point<float> (x->getValue(), y->getValue()) - plateAt (e.position, hornHeight()); x->beginChangeGesture(); y->beginChangeGesture();
}

void PlateView::mouseDrag (const juce::MouseEvent& e)
{
    if (held >= 0)
    {
        const auto at = plateAt (e.position, hornHeight()); if (at.x < -5) return;
        const auto to = at + grab; const juce::String id = held ? "r_" : "l_";
        proc.apvts.getParameter (id + "x")->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, to.x)); proc.apvts.getParameter (id + "y")->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, to.y));
        return;
    }
    if (flat) return;
    const auto d = e.position - lastDrag; lastDrag = e.position; const float s = 560.0f / (float) juce::jmax (200, getHeight());
    yaw = yaw - d.x * 0.006f * s; pitch = juce::jlimit (0.12f, 1.45f, pitch + d.y * 0.005f * s);
}

void PlateView::mouseUp (const juce::MouseEvent& e)
{
    if (e.mouseWasDraggedSinceMouseDown()) mouseDrag (e);          // the last stretch, if the computer was too busy to report it
    if (held >= 0) { const juce::String id = held ? "r_" : "l_"; proc.apvts.getParameter (id + "x")->endChangeGesture(); proc.apvts.getParameter (id + "y")->endChangeGesture(); }
    held = -1;
}

void PlateView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int k = hornAt (e.position); if (k < 0) { resetCamera(); zoom = 4.6f; return; }
    for (auto* c : { "x", "y" }) { auto* p = proc.apvts.getParameter (juce::String (k ? "r_" : "l_") + c); p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
}

void PlateView::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) { zoom = juce::jlimit (3.2f, 8.0f, zoom - w.deltaY * 1.6f); }

//==============================================================================
void PlateView::moveSand (int steps)
{
    const int w = grid + 1; float tot = 1e-9f, e2[plate::numPatterns];
    for (int k = 0; k < plate::numPatterns; ++k)
    {
        const float a = proc.picture.level[(size_t) k * 2], b = proc.picture.level[(size_t) k * 2 + 1]; e2[k] = a * a + b * b; tot += e2[k];
        for (int s = 0; s < steps; ++s) slow[(size_t) k] += (e2[k] - slow[(size_t) k]) * 0.04f;
    }
    // the sand follows the loudest pattern, and only changes its mind when another one is clearly louder
    const int top = (int) (std::max_element (slow.begin(), slow.end()) - slow.begin()); if (slow[(size_t) top] > slow[(size_t) lead] * 1.4f) lead = top;
    amp = juce::jmin (1.0f, std::sqrt (tot) * 5.0f); if (amp < 0.0015f) amp = 0.0f;
    std::fill (field.begin(), field.end(), 0.0f); float mx = 1e-5f; const float* ls = shapes.data() + lead * w * w;
    for (int k = 0; k < plate::numPatterns; ++k)
    {
        const float a = std::sqrt (e2[k] / tot) * std::cos (clock * (9.0f + (float) k * 2.3f)); const float* t = shapes.data() + k * w * w;
        for (size_t i = 0; i < field.size(); ++i) field[i] += a * t[i];
    }
    for (size_t i = 0; i < shake.size(); ++i) { shake[i] = ls[i] * ls[i]; mx = juce::jmax (mx, shake[i]); }
    auto cell = [w] (float x, float y) { return juce::jlimit (0, grid, juce::roundToInt (y * grid)) * w + juce::jlimit (0, grid, juce::roundToInt (x * grid)); };
    const int last = (int) shake.size() - 1;
    for (int n = 0; n < grains; ++n)
    {
        float& x = sand[(size_t) n * 2]; float& y = sand[(size_t) n * 2 + 1]; float s = 0;
        for (int st = 0; st < steps && amp > 0; ++st)
        {
            const int g = cell (x, y); s = std::sqrt (shake[(size_t) g] / mx) * amp;
            const float gx = shake[(size_t) juce::jmin (last, g + 1)] - shake[(size_t) juce::jmax (0, g - 1)], gy = shake[(size_t) juce::jmin (last, g + w)] - shake[(size_t) juce::jmax (0, g - w)];
            x += (rnd.nextFloat() - 0.5f) * 0.05f * s - gx / mx * amp * 0.005f; y += (rnd.nextFloat() - 0.5f) * 0.05f * s - gy / mx * amp * 0.005f;
            if (x < 0.005f || x > 0.995f || y < 0.005f || y > 0.995f) { x = rnd.nextFloat(); y = rnd.nextFloat(); }     // off the edge: a new grain falls
        }
        float* d = dotData.data() + n * 3; d[0] = across (x); d[1] = plateY + 0.013f + field[(size_t) cell (x, y)] * amp * 0.07f + s * rnd.nextFloat() * 0.07f; d[2] = across (y);
    }
}

template <typename Fn> void PlateView::surface (Mesh& m, int nu, int nv, Fn&& f)
{
    const int W = nu + 1; const auto base = (juce::uint32) (m.v.size() / 8); const size_t start = m.v.size(); m.v.resize (start + (size_t) (W * (nv + 1) * 8)); float* a = m.v.data() + start;
    for (int j = 0; j <= nv; ++j) for (int i = 0; i <= nu; ++i) { const std::array<float, 5> q = f ((float) i / (float) nu, (float) j / (float) nv); float* o = a + (j * W + i) * 8; o[0] = q[0]; o[1] = q[1]; o[2] = q[2]; o[6] = q[3]; o[7] = q[4]; }
    for (int j = 0; j <= nv; ++j) for (int i = 0; i <= nu; ++i)
    {
        const float *l = a + (j * W + juce::jmax (0, i - 1)) * 8, *r = a + (j * W + juce::jmin (nu, i + 1)) * 8, *u = a + (juce::jmax (0, j - 1) * W + i) * 8, *d = a + (juce::jmin (nv, j + 1) * W + i) * 8;
        const float ax = r[0] - l[0], ay = r[1] - l[1], az = r[2] - l[2], bx = d[0] - u[0], by = d[1] - u[1], bz = d[2] - u[2];
        const float x = ay * bz - az * by, y = az * bx - ax * bz, z = ax * by - ay * bx, n = std::sqrt (x * x + y * y + z * z) + 1e-12f; float* o = a + (j * W + i) * 8; o[3] = x / n; o[4] = y / n; o[5] = z / n;
    }
    for (int j = 0; j < nv; ++j) for (int i = 0; i < nu; ++i) { const auto q = base + (juce::uint32) (j * W + i), s = (juce::uint32) W; for (auto k : { q, q + 1, q + s, q + 1, q + s + 1, q + s }) m.i.push_back (k); }
}

void PlateView::addHorn (Mesh& m, float x, float y, float z)
{
    surface (m, 28, 14, [=] (float u, float v) -> std::array<float, 5> { const float t = u * tau, r = 0.035f + 0.2f * std::pow (1 - v, 2.6f); return { x + r * std::cos (t), y + v * 0.55f, z + r * std::sin (t), u * 3, v * 0.9f }; });
    // the bent neck, leaning away from the plate
    const float side = x < 0 ? -1.0f : 1.0f; auto at = [=] (float a) -> V3 { return { x + std::sin (a * 1.5f) * 0.3f * side, y + 0.55f + a * 0.45f, z - a * 0.5f }; };
    surface (m, 8, 15, [=] (float u, float v) -> std::array<float, 5>
    {
        const auto p = at (v), q = at (v + 0.01f); V3 T { q.x - p.x, q.y - p.y, q.z - p.z }; float n = std::sqrt (T.x * T.x + T.y * T.y + T.z * T.z); T = { T.x / n, T.y / n, T.z / n };
        V3 A { 0, T.z, -T.y }; n = std::sqrt (A.y * A.y + A.z * A.z) + 1e-9f; A = { 0, A.y / n, A.z / n }; const V3 B { T.y * A.z - T.z * A.y, T.z * A.x - T.x * A.z, T.x * A.y - T.y * A.x };
        const float c = std::cos (u * tau) * 0.03f, s = std::sin (u * tau) * 0.03f; return { p.x + A.x * c + B.x * s, p.y + A.y * c + B.y * s, p.z + A.z * c + B.z * s, u, v * 4.5f };
    });
}

void PlateView::upload (Buffers& b, const Mesh& m)
{
    const bool fresh = b.vao == 0;
    if (fresh) { glGenVertexArrays (1, &b.vao); glGenBuffers (1, &b.vbo); glGenBuffers (1, &b.ibo); }
    glBindVertexArray (b.vao); glBindBuffer (GL_ARRAY_BUFFER, b.vbo); glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (m.v.size() * sizeof (float)), m.v.data(), GL_DYNAMIC_DRAW);
    if (! fresh) return;
    glBindBuffer (GL_ELEMENT_ARRAY_BUFFER, b.ibo); glBufferData (GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr) (m.i.size() * 4), m.i.data(), GL_STATIC_DRAW); b.count = (int) m.i.size();
    const int sizes[] = { 3, 3, 2 }; const char* names[] = { "p", "n", "h" }; size_t off = 0;
    for (int k = 0; k < 3; ++k)
    {
        const GLint loc = glGetAttribLocation (solid->getProgramID(), names[k]);
        if (loc >= 0) { glEnableVertexAttribArray ((GLuint) loc); glVertexAttribPointer ((GLuint) loc, sizes[k], GL_FLOAT, GL_FALSE, 32, (void*) off); }
        off += (size_t) sizes[k] * 4;
    }
}

void PlateView::draw (const Buffers& b, juce::Colour wash, float dens, float dark, bool shadow)
{
    solid->setUniform ("wash", wash.getFloatRed(), wash.getFloatGreen(), wash.getFloatBlue()); solid->setUniform ("dens", dens); solid->setUniform ("dark", dark);
    glBindVertexArray (b.vao);
    if (shadow) { solid->setUniform ("sh", 1.0f); glDrawElements (GL_TRIANGLES, b.count, GL_UNSIGNED_INT, nullptr); }
    solid->setUniform ("sh", 0.0f); glDrawElements (GL_TRIANGLES, b.count, GL_UNSIGNED_INT, nullptr);
}

void PlateView::newOpenGLContextCreated()
{
    // Without a graphics driver (a remote desktop, a virtual machine) Windows hands out OpenGL 1.1, where these functions don't exist.
    GLint major = 0, minor = 0; glGetIntegerv (GL_MAJOR_VERSION, &major); glGetIntegerv (GL_MINOR_VERSION, &minor); juce::ignoreUnused (glGetError());
    if (major * 10 + minor < 32 || glCreateShader == nullptr || glGenVertexArrays == nullptr) { failed = true; return; }

    auto make = [this] (const char* v, const char* f) { auto p = std::make_unique<juce::OpenGLShaderProgram> (context); if (! (p->addVertexShader (v) && p->addFragmentShader (f) && p->link())) { DBG (p->getLastError()); p.reset(); } return p; };
    solid = make (solidVertex, solidFragment); dots = make (dotVertex, dotFragment);
    if (solid == nullptr || dots == nullptr) { failed = true; return; }

    using A5 = std::array<float, 5>;
    { Mesh m; surface (m, 60, 60, [] (float u, float v) -> A5 { const float x = (u - 0.5f) * 44, z = (v - 0.5f) * 44 - 6; return { x, 0, z, x * 0.16f, z }; }); upload (floorB, m); }
    {   // tall arched windows, far off in the mist
        Mesh m; auto bar = [&m] (V3 a, V3 b, float r) { const bool up = std::abs (b.y - a.y) > std::abs (b.x - a.x); surface (m, 5, 1, [=] (float u, float v) -> A5 { const float c = std::cos (u * tau) * r, s = std::sin (u * tau) * r; return { a.x + (b.x - a.x) * v + (up ? c : 0), a.y + (b.y - a.y) * v + (up ? 0 : c), a.z + s, u, v * 3 }; }); };
        for (int side = 0; side < 4; ++side) for (int k = -2; k <= 2; ++k)
        {
            Mesh one; std::swap (one, m); const float x = (float) k * 3.4f;
            surface (m, 5, 24, [=] (float u, float v) -> A5 { const float a = v * juce::MathConstants<float>::pi, r = 1.05f + 0.06f * std::cos (u * tau); return { x + std::cos (a) * r, 4.2f + std::sin (a) * r, -11 + 0.06f * std::sin (u * tau), u, v * 6 }; });
            for (float dx : { -1.05f, -0.52f, 0.0f, 0.52f, 1.05f }) bar ({ x + dx, 1.1f, -11 }, { x + dx, 4.2f + std::sqrt (juce::jmax (0.0f, 1.1f - dx * dx)), -11 }, std::abs (dx) > 1 ? 0.06f : 0.03f);
            for (float y : { 1.1f, 1.9f, 2.7f, 3.5f, 4.2f }) bar ({ x - 1.05f, y, -11 }, { x + 1.05f, y, -11 }, y < 1.5f ? 0.08f : 0.03f);
            for (size_t i = 0; i < m.v.size(); i += 8) for (size_t o : { (size_t) 0, (size_t) 3 })       // one row on each wall of the room
                for (int t = 0; t < side; ++t) { const float a = m.v[i + o], c = m.v[i + o + 2]; m.v[i + o] = -c; m.v[i + o + 2] = a; }
            const auto base = (juce::uint32) (one.v.size() / 8); one.v.insert (one.v.end(), m.v.begin(), m.v.end()); for (auto q : m.i) one.i.push_back (q + base); m = std::move (one);
        }
        upload (wallB, m);
    }
    {
        static const float pr[][2] = { { 0, 0 }, { .62f, 0 }, { .62f, .07f }, { .5f, .1f }, { .16f, .17f }, { .09f, .3f }, { .13f, .42f }, { .08f, .5f }, { .08f, .66f }, { .15f, .7f }, { .15f, .72f }, { 0, .72f } };
        std::array<float, 12> len {}; for (size_t i = 1; i < 12; ++i) len[i] = len[i - 1] + std::hypot (pr[i][0] - pr[i - 1][0], pr[i][1] - pr[i - 1][1]);
        Mesh m; surface (m, 40, 11, [&] (float u, float v) -> A5 { const auto i = (size_t) juce::roundToInt (v * 11); return { pr[i][0] * std::cos (u * tau), pr[i][1], pr[i][0] * std::sin (u * tau), u * 4, len[i] }; }); upload (footB, m);
    }
    {   // the rim and underside, so the plate has thickness
        Mesh m; const float t = 0.7175f, b = 0.7525f;
        for (int s = 0; s < 4; ++s) surface (m, 1, 1, [=] (float u, float v) -> A5 { float x = (u * 2 - 1) * half, z = half; for (int k = 0; k < s; ++k) { const float q = x; x = -z; z = q; } return { x, t + (b - t) * v, z, u * 2.5f, v * 0.035f }; });
        for (float y : { t, b }) surface (m, 1, 1, [=] (float u, float v) -> A5 { return { across (u), y, across (v), across (u), across (v) }; });
        upload (edgeB, m);
    }
    glGenVertexArrays (1, &dotVao); glGenBuffers (1, &dotVbo); glBindVertexArray (dotVao); glBindBuffer (GL_ARRAY_BUFFER, dotVbo);
    if (const GLint loc = glGetAttribLocation (dots->getProgramID(), "p"); loc >= 0) { glEnableVertexAttribArray ((GLuint) loc); glVertexAttribPointer ((GLuint) loc, 3, GL_FLOAT, GL_FALSE, 0, nullptr); }
    glBindVertexArray (0);
    ready = true;
}

void PlateView::openGLContextClosing()
{
    ready = false;
    for (auto* b : { &floorB, &wallB, &footB, &edgeB, &plateB, &hornB[0], &hornB[1] })
        if (b->vao != 0) { glDeleteVertexArrays (1, &b->vao); glDeleteBuffers (1, &b->vbo); glDeleteBuffers (1, &b->ibo); *b = {}; }
    if (dotVao != 0) { glDeleteVertexArrays (1, &dotVao); glDeleteBuffers (1, &dotVbo); dotVao = dotVbo = 0; }
    solid.reset(); dots.reset();
}

void PlateView::renderOpenGL()
{
    if (! ready) return;
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001, dt = juce::jlimit (0.0, 0.1, now - lastTime); lastTime = now; clock = std::fmod (clock + (float) dt, 1000.0f);
    owed += dt * 60.0; const int steps = juce::jmin (4, (int) owed); owed -= (int) owed; moveSand (steps);

    const float scale = (float) context.getRenderingScale(); const int w = juce::roundToInt (scale * (float) getWidth()), h = juce::roundToInt (scale * (float) getHeight()); if (w < 2 || h < 2) return;
    const auto cam = camera ((float) w / (float) h);
    glViewport (0, 0, w, h); juce::OpenGLHelpers::clear (look::mist); glEnable (GL_DEPTH_TEST); glDepthFunc (GL_LESS); glDepthMask (GL_TRUE); glClear (GL_DEPTH_BUFFER_BIT); glDisable (GL_BLEND); glDisable (GL_CULL_FACE); glEnable (GL_PROGRAM_POINT_SIZE); glEnable (GL_MULTISAMPLE);

    Mesh top, horn[2]; const int W = grid + 1;
    surface (top, grid, grid, [&] (float u, float v) -> std::array<float, 5> { const float q = field[(size_t) (juce::roundToInt (v * grid) * W + juce::roundToInt (u * grid))] * amp; return { across (u), plateY + q * 0.07f, across (v), across (u), across (v) }; });
    for (size_t k = 0; k < 2; ++k) addHorn (horn[k], across (proc.picture.horn[k * 2]), hornHeight(), across (proc.picture.horn[k * 2 + 1]));

    solid->use(); solid->setUniformMat4 ("vp", cam.m.data(), 1, false); solid->setUniform ("eye", cam.eye.x, cam.eye.y, cam.eye.z);
    upload (plateB, top); upload (hornB[0], horn[0]); upload (hornB[1], horn[1]);
    draw (floorB, floorWash, 5.5f, 0.02f, false); glClear (GL_DEPTH_BUFFER_BIT);
    draw (wallB, paleWash, 5.0f, 0.2f, false);
    draw (footB, wood, 34.0f, 0.0f, true); draw (edgeB, brass, 60.0f, 0.0f, false); draw (plateB, brass, 17.0f, -0.1f, true);
    draw (hornB[0], copperWash, 34.0f, 0.12f, true); draw (hornB[1], ironWash, 34.0f, 0.12f, true);

    dots->use(); dots->setUniformMat4 ("vp", cam.m.data(), 1, false); dots->setUniform ("s", (float) h * 0.021f);
    glBindVertexArray (dotVao); glBindBuffer (GL_ARRAY_BUFFER, dotVbo); glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (dotData.size() * sizeof (float)), dotData.data(), GL_DYNAMIC_DRAW); glDrawArrays (GL_POINTS, 0, grains);
    glBindVertexArray (0); glBindBuffer (GL_ARRAY_BUFFER, 0); glDisable (GL_DEPTH_TEST);
}

//==============================================================================
void PlateView::paint (juce::Graphics& g)
{
    if (! flat) { g.fillAll (look::mist); return; }
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001; owed += juce::jlimit (0.0, 0.1, now - lastTime) * 60.0; lastTime = now; const int steps = juce::jmin (4, (int) owed); owed -= (int) owed; moveSand (steps);
    const auto r = flatPlate(); const float s = r.getWidth();
    g.fillAll (look::mist); g.setColour (look::ink.withAlpha (0.5f)); for (float y = 0; y < (float) getHeight(); y += 7) g.drawHorizontalLine ((int) y, 0, (float) getWidth());
    g.setColour (look::ink.withAlpha (0.55f)); g.fillRect (r.translated (s * 0.025f, s * 0.025f)); g.setColour (brass); g.fillRect (r); g.setColour (look::ink); g.drawRect (r, 1.6f);
    g.setColour (juce::Colour (0xff4d2b1a)); juce::RectangleList<float> l; l.ensureStorageAllocated (grains / 2); const float d = juce::jmax (1.2f, s * 0.005f);
    for (size_t n = 0; n < grains; n += 2) l.addWithoutMerging ({ r.getX() + sand[n * 2] * s - d / 2, r.getY() + sand[n * 2 + 1] * s - d / 2, d, d });
    g.fillRectList (l);
    for (size_t k = 0; k < 2; ++k)
    {
        const juce::Point<float> c { r.getX() + proc.picture.horn[k * 2] * s, r.getY() + proc.picture.horn[k * 2 + 1] * s };
        for (int i = 0; i < 5; ++i) { const float q = s * 0.085f * (1.0f - (float) i * 0.19f); g.setColour ((k ? ironWash : copperWash).darker ((float) i * 0.14f)); g.fillEllipse (c.x - q, c.y - q, q * 2, q * 2); g.setColour (look::ink); g.drawEllipse (c.x - q, c.y - q, q * 2, q * 2, 1.1f); }
    }
}
