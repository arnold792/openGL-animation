#include <GL/glut.h>
#include <cmath>
#include <vector>
#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <string>
#include <sstream>
#include <iomanip>

// ============================================================
// CONSTANTS & CONFIGURATION
// ============================================================
namespace Config {
    const int WINDOW_WIDTH = 900;
    const int WINDOW_HEIGHT = 900;
    const float PI = 3.14159265358979f;
    const float TWO_PI = 2.0f * PI;
    const int TARGET_FPS = 60;
    const float DELTA_TIME = 1.0f / TARGET_FPS;
    const int MAX_PARTICLES = 2000;
    const int NUM_SCENES = 4;
}

// ============================================================
// UTILITY STRUCTURES
// ============================================================
struct Vec2 {
    float x, y;
    Vec2(float x = 0, float y = 0) : x(x), y(y) {}
    Vec2 operator+(const Vec2& v) const { return Vec2(x + v.x, y + v.y); }
    Vec2 operator-(const Vec2& v) const { return Vec2(x - v.x, y - v.y); }
    Vec2 operator*(float s) const { return Vec2(x * s, y * s); }
    float length() const { return sqrt(x * x + y * y); }
    Vec2 normalize() const { 
        float len = length();
        return len > 0 ? Vec2(x/len, y/len) : Vec2(0, 0);
    }
    float dot(const Vec2& v) const { return x * v.x + y * v.y; }
};

struct Color {
    float r, g, b, a;
    Color(float r = 1, float g = 1, float b = 1, float a = 1) 
        : r(r), g(g), b(b), a(a) {}
    Color operator*(float s) const { return Color(r*s, g*s, b*s, a); }
    Color withAlpha(float newA) const { return Color(r, g, b, newA); }
    void apply() const { glColor4f(r, g, b, a); }
};

// ============================================================
// COLOR UTILITIES
// ============================================================
namespace ColorUtils {
    Color hsvToRgb(float h, float s, float v, float a = 1.0f) {
        h = fmod(h, 360.0f);
        if (h < 0) h += 360.0f;
        
        float c = v * s;
        float x = c * (1 - fabs(fmod(h / 60.0f, 2) - 1));
        float m = v - c;
        float r, g, b;
        
        if (h < 60)       { r = c; g = x; b = 0; }
        else if (h < 120) { r = x; g = c; b = 0; }
        else if (h < 180) { r = 0; g = c; b = x; }
        else if (h < 240) { r = 0; g = x; b = c; }
        else if (h < 300) { r = x; g = 0; b = c; }
        else              { r = c; g = 0; b = x; }
        
        return Color(r + m, g + m, b + m, a);
    }
    
    Color lerp(const Color& a, const Color& b, float t) {
        return Color(
            a.r + (b.r - a.r) * t,
            a.g + (b.g - a.g) * t,
            a.b + (b.b - a.b) * t,
            a.a + (b.a - a.a) * t
        );
    }
    
    Color rainbow(float t) {
        return hsvToRgb(t * 360.0f, 0.9f, 1.0f);
    }
}

// ============================================================
// EASING FUNCTIONS
// ============================================================
namespace Easing {
    float linear(float t) { return t; }
    
    float easeInQuad(float t) { return t * t; }
    float easeOutQuad(float t) { return t * (2 - t); }
    float easeInOutQuad(float t) {
        return t < 0.5f ? 2 * t * t : -1 + (4 - 2 * t) * t;
    }
    
    float easeInCubic(float t) { return t * t * t; }
    float easeOutCubic(float t) { return (--t) * t * t + 1; }
    
    float easeOutElastic(float t) {
        if (t == 0 || t == 1) return t;
        return pow(2, -10 * t) * sin((t - 0.075f) * Config::TWO_PI / 0.3f) + 1;
    }
    
    float easeOutBounce(float t) {
        if (t < 1/2.75f) return 7.5625f * t * t;
        else if (t < 2/2.75f) return 7.5625f * (t -= 1.5f/2.75f) * t + 0.75f;
        else if (t < 2.5f/2.75f) return 7.5625f * (t -= 2.25f/2.75f) * t + 0.9375f;
        else return 7.5625f * (t -= 2.625f/2.75f) * t + 0.984375f;
    }
    
    float pulse(float t, float freq = 1.0f) {
        return 0.5f + 0.5f * sin(t * freq * Config::TWO_PI);
    }
}

// ============================================================
// PARTICLE SYSTEM
// ============================================================
struct Particle {
    Vec2 pos, vel, acc;
    Color color;
    float life, maxLife;
    float size, startSize;
    float rotation, rotationSpeed;
    int type; // 0: circle, 1: square, 2: star
    
    Particle() : life(0), maxLife(1), size(0.01f), startSize(0.01f), 
                 rotation(0), rotationSpeed(0), type(0) {}
    
    void update(float dt) {
        vel = vel + acc * dt;
        pos = pos + vel * dt;
        life -= dt;
        rotation += rotationSpeed * dt;
        size = startSize * (life / maxLife);
    }
    
    bool isDead() const { return life <= 0; }
    
    float getAlpha() const { 
        return std::max(0.0f, std::min(1.0f, life / maxLife)); 
    }
};

class ParticleSystem {
public:
    std::vector<Particle> particles;
    
    void emit(Vec2 pos, int count, const Color& baseColor, 
              float speedMin = 0.1f, float speedMax = 0.5f,
              float lifeMin = 0.5f, float lifeMax = 2.0f,
              float sizeMin = 0.005f, float sizeMax = 0.02f,
              int type = 0) {
        for (int i = 0; i < count && particles.size() < Config::MAX_PARTICLES; i++) {
            Particle p;
            p.pos = pos;
            
            float angle = ((float)rand() / RAND_MAX) * Config::TWO_PI;
            float speed = speedMin + ((float)rand() / RAND_MAX) * (speedMax - speedMin);
            p.vel = Vec2(cos(angle) * speed, sin(angle) * speed);
            
            p.acc = Vec2(0, -0.3f); // Gravity
            p.color = baseColor;
            p.life = lifeMin + ((float)rand() / RAND_MAX) * (lifeMax - lifeMin);
            p.maxLife = p.life;
            p.startSize = sizeMin + ((float)rand() / RAND_MAX) * (sizeMax - sizeMin);
            p.size = p.startSize;
            p.rotation = ((float)rand() / RAND_MAX) * 360.0f;
            p.rotationSpeed = ((float)rand() / RAND_MAX - 0.5f) * 360.0f;
            p.type = type;
            
            particles.push_back(p);
        }
    }
    
    void emitFirework(Vec2 pos, int count, const Color& baseColor) {
        for (int i = 0; i < count && particles.size() < Config::MAX_PARTICLES; i++) {
            Particle p;
            p.pos = pos;
            
            float angle = ((float)rand() / RAND_MAX) * Config::TWO_PI;
            float speed = 0.3f + ((float)rand() / RAND_MAX) * 0.4f;
            p.vel = Vec2(cos(angle) * speed, sin(angle) * speed);
            
            p.acc = Vec2(0, -0.5f);
            p.color = ColorUtils::hsvToRgb(
                fmod(baseColor.r * 360 + ((float)rand() / RAND_MAX) * 60 - 30, 360),
                0.9f, 1.0f
            );
            p.life = 1.0f + ((float)rand() / RAND_MAX) * 1.5f;
            p.maxLife = p.life;
            p.startSize = 0.008f + ((float)rand() / RAND_MAX) * 0.015f;
            p.size = p.startSize;
            p.type = rand() % 3;
            
            particles.push_back(p);
        }
    }
    
    void emitTrail(Vec2 pos, Vec2 vel, const Color& baseColor) {
        if (particles.size() >= Config::MAX_PARTICLES) return;
        
        Particle p;
        p.pos = pos;
        p.vel = vel * 0.2f + Vec2(
            ((float)rand() / RAND_MAX - 0.5f) * 0.1f,
            ((float)rand() / RAND_MAX - 0.5f) * 0.1f
        );
        p.acc = Vec2(0, 0);
        p.color = baseColor;
        p.life = 0.3f + ((float)rand() / RAND_MAX) * 0.3f;
        p.maxLife = p.life;
        p.startSize = 0.005f + ((float)rand() / RAND_MAX) * 0.01f;
        p.size = p.startSize;
        p.type = 0;
        
        particles.push_back(p);
    }
    
    void update(float dt) {
        for (auto& p : particles) {
            p.update(dt);
        }
        
        particles.erase(
            std::remove_if(particles.begin(), particles.end(),
                [](const Particle& p) { return p.isDead(); }),
            particles.end()
        );
    }
    
    void clear() { particles.clear(); }
    
    size_t count() const { return particles.size(); }
};

// ============================================================
// CELESTIAL OBJECTS
// ============================================================
struct CelestialBody {
    float orbitRadius;
    float orbitSpeed;
    float angle;
    float size;
    Color color;
    std::string name;
    bool hasMoon;
    float moonAngle;
    float moonOrbitRadius;
    float moonSpeed;
    
    CelestialBody() : orbitRadius(0), orbitSpeed(0), angle(0), size(0.01f),
                      hasMoon(false), moonAngle(0), moonOrbitRadius(0.03f), moonSpeed(2) {}
    
    Vec2 getPosition() const {
        return Vec2(orbitRadius * cos(angle), orbitRadius * sin(angle));
    }
    
    Vec2 getMoonPosition() const {
        Vec2 pos = getPosition();
        return pos + Vec2(moonOrbitRadius * cos(moonAngle), moonOrbitRadius * sin(moonAngle));
    }
    
    void update(float dt) {
        angle += orbitSpeed * dt;
        if (hasMoon) moonAngle += moonSpeed * dt;
    }
};

// ============================================================
// STAR BACKGROUND
// ============================================================
struct Star {
    Vec2 pos;
    float brightness;
    float twinkleSpeed;
    float phase;
    float size;
    
    float getBrightness(float time) const {
        return brightness * (0.5f + 0.5f * sin(time * twinkleSpeed + phase));
    }
};

// ============================================================
// DRAWING PRIMITIVES
// ============================================================
namespace Draw {
    void circle(float cx, float cy, float r, int segments = 32, bool filled = true) {
        if (filled) {
            glBegin(GL_TRIANGLE_FAN);
            glVertex2f(cx, cy);
        } else {
            glBegin(GL_LINE_LOOP);
        }
        
        for (int i = 0; i <= segments; i++) {
            float theta = Config::TWO_PI * i / segments;
            glVertex2f(cx + r * cos(theta), cy + r * sin(theta));
        }
        glEnd();
    }
    
    void ring(float cx, float cy, float innerR, float outerR, int segments = 64) {
        glBegin(GL_QUAD_STRIP);
        for (int i = 0; i <= segments; i++) {
            float theta = Config::TWO_PI * i / segments;
            float c = cos(theta), s = sin(theta);
            glVertex2f(cx + innerR * c, cy + innerR * s);
            glVertex2f(cx + outerR * c, cy + outerR * s);
        }
        glEnd();
    }
    
    void star(float cx, float cy, float outerR, float innerR, int points) {
        glBegin(GL_TRIANGLE_FAN);
        glVertex2f(cx, cy);
        for (int i = 0; i <= points * 2; i++) {
            float r = (i % 2 == 0) ? outerR : innerR;
            float theta = Config::PI / 2 + i * Config::PI / points;
            glVertex2f(cx + r * cos(theta), cy + r * sin(theta));
        }
        glEnd();
    }
    
    void polygon(float cx, float cy, float r, int sides) {
        glBegin(GL_POLYGON);
        for (int i = 0; i < sides; i++) {
            float theta = Config::TWO_PI * i / sides - Config::PI / 2;
            glVertex2f(cx + r * cos(theta), cy + r * sin(theta));
        }
        glEnd();
    }
    
    void spiral(float cx, float cy, float startR, float endR, 
                int turns, int segments = 200, float time = 0) {
        glBegin(GL_LINE_STRIP);
        for (int i = 0; i <= segments; i++) {
            float t = (float)i / segments;
            float theta = turns * Config::TWO_PI * t;
            float r = startR + (endR - startR) * t;
            
            Color c = ColorUtils::hsvToRgb(fmod(t * 360 + time * 50, 360), 0.9f, 1.0f, 1 - t * 0.7f);
            c.apply();
            
            glVertex2f(cx + r * cos(theta), cy + r * sin(theta));
        }
        glEnd();
    }
    
    void bezierCurve(const Vec2& p0, const Vec2& p1, const Vec2& p2, const Vec2& p3, 
                     int segments = 50) {
        glBegin(GL_LINE_STRIP);
        for (int i = 0; i <= segments; i++) {
            float t = (float)i / segments;
            float u = 1 - t;
            float x = u*u*u*p0.x + 3*u*u*t*p1.x + 3*u*t*t*p2.x + t*t*t*p3.x;
            float y = u*u*u*p0.y + 3*u*u*t*p1.y + 3*u*t*t*p2.y + t*t*t*p3.y;
            glVertex2f(x, y);
        }
        glEnd();
    }
    
    void waveform(float y, float amplitude, float frequency, float phase, 
                  float time, int segments = 200) {
        glBegin(GL_LINE_STRIP);
        for (int i = 0; i <= segments; i++) {
            float x = -1 + 2.0f * i / segments;
            float yOffset = amplitude * sin(x * frequency + phase + time);
            Color c = ColorUtils::rainbow((x + 1) / 2 + time * 0.1f);
            c.withAlpha(0.8f).apply();
            glVertex2f(x, y + yOffset);
        }
        glEnd();
    }
    
    void grid(float spacing, float alpha = 0.1f) {
        glColor4f(1, 1, 1, alpha);
        glBegin(GL_LINES);
        for (float x = -1; x <= 1; x += spacing) {
            glVertex2f(x, -1);
            glVertex2f(x, 1);
        }
        for (float y = -1; y <= 1; y += spacing) {
            glVertex2f(-1, y);
            glVertex2f(1, y);
        }
        glEnd();
    }
    
    void gradientBackground(const Color& top, const Color& bottom) {
        glBegin(GL_QUADS);
        bottom.apply(); glVertex2f(-1, -1); glVertex2f(1, -1);
        top.apply();    glVertex2f(1, 1);   glVertex2f(-1, 1);
        glEnd();
    }
    
    void text(float x, float y, const std::string& str, void* font = GLUT_BITMAP_HELVETICA_12) {
        glRasterPos2f(x, y);
        for (char c : str) {
            glutBitmapCharacter(font, c);
        }
    }
    
    void particle(const Particle& p) {
        glPushMatrix();
        glTranslatef(p.pos.x, p.pos.y, 0);
        glRotatef(p.rotation, 0, 0, 1);
        
        p.color.withAlpha(p.getAlpha()).apply();
        
        switch (p.type) {
            case 0: circle(0, 0, p.size, 8); break;
            case 1: polygon(0, 0, p.size, 4); break;
            case 2: star(0, 0, p.size, p.size * 0.4f, 5); break;
        }
        
        glPopMatrix();
    }
};

// ============================================================
// APPLICATION STATE
// ============================================================
struct AppState {
    // Time
    float globalTime = 0;
    float deltaTime = Config::DELTA_TIME;
    int frameCount = 0;
    float fps = 0;
    float fpsUpdateTimer = 0;
    
    // Animation
    float angle = 0;
    bool isPaused = false;
    int currentScene = 0;
    
    // Input
    Vec2 mousePos;
    bool mouseDown = false;
    
    // Systems
    ParticleSystem particles;
    std::vector<Star> stars;
    std::vector<CelestialBody> planets;
    
    // Scene-specific
    float spiralRotation = 0;
    float wavePhase = 0;
    std::vector<Vec2> trailPoints;
    
    void init() {
        srand(time(NULL));
        initStars();
        initPlanets();
    }
    
    void initStars() {
        stars.clear();
        for (int i = 0; i < 300; i++) {
            Star s;
            s.pos = Vec2(
                ((float)rand() / RAND_MAX) * 2 - 1,
                ((float)rand() / RAND_MAX) * 2 - 1
            );
            s.brightness = ((float)rand() / RAND_MAX) * 0.5f + 0.5f;
            s.twinkleSpeed = ((float)rand() / RAND_MAX) * 3 + 0.5f;
            s.phase = ((float)rand() / RAND_MAX) * Config::TWO_PI;
            s.size = ((float)rand() / RAND_MAX) * 1.5f + 0.5f;
            stars.push_back(s);
        }
    }
    
    void initPlanets() {
        planets.clear();
        
        const char* names[] = {"Mercury", "Venus", "Earth", "Mars", "Jupiter"};
        float radii[] = {0.15f, 0.22f, 0.32f, 0.42f, 0.55f};
        float speeds[] = {2.0f, 1.5f, 1.0f, 0.7f, 0.4f};
        float sizes[] = {0.012f, 0.018f, 0.02f, 0.015f, 0.04f};
        float hues[] = {30, 45, 200, 15, 35};
        
        for (int i = 0; i < 5; i++) {
            CelestialBody planet;
            planet.name = names[i];
            planet.orbitRadius = radii[i];
            planet.orbitSpeed = speeds[i];
            planet.angle = ((float)rand() / RAND_MAX) * Config::TWO_PI;
            planet.size = sizes[i];
            planet.color = ColorUtils::hsvToRgb(hues[i], 0.7f, 0.9f);
            
            if (i == 2) { // Earth has a moon
                planet.hasMoon = true;
                planet.moonOrbitRadius = 0.04f;
                planet.moonSpeed = 3.0f;
            }
            
            planets.push_back(planet);
        }
    }
    
    void reset() {
        globalTime = 0;
        angle = 0;
        particles.clear();
        trailPoints.clear();
        initPlanets();
    }
};

AppState app;

// ============================================================
// SCENE RENDERERS
// ============================================================
void renderSolarSystem() {
    // Sun with glow effect
    float sunPulse = 1 + 0.1f * sin(app.globalTime * 2);
    
    // Outer glow
    for (int i = 5; i > 0; i--) {
        float glowRadius = 0.08f + i * 0.015f * sunPulse;
        Color glowColor(1, 0.6f, 0, 0.1f);
        glowColor.apply();
        Draw::circle(0, 0, glowRadius, 40);
    }
    
    // Sun core
    Color sunColor = ColorUtils::hsvToRgb(30 + 10 * sin(app.globalTime), 1, 1);
    sunColor.apply();
    Draw::circle(0, 0, 0.07f * sunPulse, 40);
    
    // Corona rays
    glLineWidth(2);
    for (int i = 0; i < 12; i++) {
        float rayAngle = app.globalTime * 0.5f + i * Config::TWO_PI / 12;
        float rayLength = 0.1f + 0.03f * sin(app.globalTime * 3 + i);
        Color(1, 0.8f, 0.3f, 0.5f).apply();
        glBegin(GL_LINES);
        float innerR = 0.08f;
        glVertex2f(innerR * cos(rayAngle), innerR * sin(rayAngle));
        glVertex2f((innerR + rayLength) * cos(rayAngle), (innerR + rayLength) * sin(rayAngle));
        glEnd();
    }
    
    // Orbit paths
    glLineWidth(1);
    for (const auto& planet : app.planets) {
        Color(0.3f, 0.3f, 0.5f, 0.3f).apply();
        Draw::circle(0, 0, planet.orbitRadius, 80, false);
    }
    
    // Planets with trails
    for (auto& planet : app.planets) {
        Vec2 pos = planet.getPosition();
        
        // Orbit trail
        glBegin(GL_LINE_STRIP);
        for (int i = 0; i < 30; i++) {
            float trailAngle = planet.angle - i * 0.03f;
            float alpha = 1.0f - i / 30.0f;
            planet.color.withAlpha(alpha * 0.5f).apply();
            glVertex2f(
                planet.orbitRadius * cos(trailAngle),
                planet.orbitRadius * sin(trailAngle)
            );
        }
        glEnd();
        
        // Planet body
        planet.color.apply();
        Draw::circle(pos.x, pos.y, planet.size, 20);
        
        // Planet highlight
        Color(1, 1, 1, 0.3f).apply();
        Draw::circle(pos.x - planet.size * 0.3f, pos.y + planet.size * 0.3f, 
                     planet.size * 0.3f, 10);
        
        // Moon
        if (planet.hasMoon) {
            Vec2 moonPos = planet.getMoonPosition();
            Color(0.7f, 0.7f, 0.7f, 1).apply();
            Draw::circle(moonPos.x, moonPos.y, 0.008f, 12);
            
            // Moon orbit
            Color(0.5f, 0.5f, 0.5f, 0.2f).apply();
            Draw::circle(pos.x, pos.y, planet.moonOrbitRadius, 30, false);
        }
        
        // Emit trail particles occasionally
        if (rand() % 10 == 0) {
            app.particles.emitTrail(pos, Vec2(-sin(planet.angle), cos(planet.angle)) * planet.orbitSpeed * 0.1f, 
                                     planet.color.withAlpha(0.5f));
        }
    }
    
    // Asteroid belt (between Mars and Jupiter)
    glPointSize(1);
    glBegin(GL_POINTS);
    for (int i = 0; i < 100; i++) {
        float beltAngle = i * 0.0628f + app.globalTime * 0.3f + sin(i * 0.5f) * 0.3f;
        float beltR = 0.48f + sin(i * 1.7f) * 0.02f;
        float brightness = 0.3f + 0.2f * sin(app.globalTime + i);
        Color(brightness, brightness, brightness * 0.8f, 0.6f).apply();
        glVertex2f(beltR * cos(beltAngle), beltR * sin(beltAngle));
    }
    glEnd();
}

void renderGeometricArt() {
    // Background grid
    Draw::grid(0.1f, 0.05f);
    
    // Central mandala
    glPushMatrix();
    glRotatef(app.angle * 0.3f, 0, 0, 1);
    
    for (int layer = 0; layer < 6; layer++) {
        int count = 6 + layer * 2;
        float radius = 0.1f + layer * 0.1f;
        float elementSize = 0.04f - layer * 0.005f;
        
        glPushMatrix();
        glRotatef(app.angle * (layer % 2 == 0 ? 0.5f : -0.5f), 0, 0, 1);
        
        for (int i = 0; i < count; i++) {
            float angle = Config::TWO_PI * i / count;
            float x = radius * cos(angle);
            float y = radius * sin(angle);
            
            glPushMatrix();
            glTranslatef(x, y, 0);
            glRotatef(app.angle * 2 + i * 30, 0, 0, 1);
            
            float pulse = 1 + 0.2f * sin(app.globalTime * 3 + i + layer);
            Color c = ColorUtils::hsvToRgb(
                fmod(angle * 57.3f + app.globalTime * 30 + layer * 30, 360), 
                0.8f, 0.9f, 0.7f
            );
            c.apply();
            
            if (layer % 3 == 0) {
                Draw::polygon(0, 0, elementSize * pulse, 6);
            } else if (layer % 3 == 1) {
                Draw::star(0, 0, elementSize * pulse, elementSize * pulse * 0.4f, 5);
            } else {
                Draw::circle(0, 0, elementSize * pulse, 12);
            }
            
            // Outline
            c.withAlpha(1.0f).apply();
            glLineWidth(1);
            Draw::circle(0, 0, elementSize * pulse, 12, false);
            
            glPopMatrix();
        }
        
        glPopMatrix();
    }
    
    glPopMatrix();
    
    // Animated spirals in corners
    float spiralPhase = app.globalTime * 0.5f;
    Vec2 corners[] = {{-0.7f, 0.7f}, {0.7f, 0.7f}, {-0.7f, -0.7f}, {0.7f, -0.7f}};
    
    for (int i = 0; i < 4; i++) {
        glPushMatrix();
        glTranslatef(corners[i].x, corners[i].y, 0);
        glRotatef(spiralPhase * 60 * (i % 2 == 0 ? 1 : -1), 0, 0, 1);
        glLineWidth(2);
        Draw::spiral(0, 0, 0.01f, 0.2f, 3, 100, app.globalTime);
        glPopMatrix();
    }
    
    // Rotating outer ring
    glPushMatrix();
    glRotatef(-app.angle * 0.2f, 0, 0, 1);
    
    for (int i = 0; i < 36; i++) {
        float angle = Config::TWO_PI * i / 36;
        float pulse = 1 + 0.1f * sin(app.globalTime * 2 + i * 0.3f);
        
        Color c = ColorUtils::hsvToRgb(i * 10 + app.globalTime * 20, 0.7f, 1.0f, 0.6f);
        c.apply();
        
        glPushMatrix();
        glTranslatef(0.85f * cos(angle), 0.85f * sin(angle), 0);
        glRotatef(app.angle + i * 10, 0, 0, 1);
        Draw::polygon(0, 0, 0.03f * pulse, 3);
        glPopMatrix();
    }
    
    glPopMatrix();
}

void renderWaveVisualizer() {
    // Multiple layered waveforms
    for (int i = 0; i < 7; i++) {
        float y = -0.6f + i * 0.2f;
        float amplitude = 0.08f * (1 - abs(i - 3) * 0.15f);
        float frequency = 4 + i * 0.5f;
        float phase = i * Config::PI / 4;
        
        glLineWidth(3 - abs(i - 3) * 0.3f);
        Draw::waveform(y, amplitude, frequency, phase, app.globalTime * 2);
    }
    
    // Frequency bars (FFT visualization style)
    int numBars = 32;
    float barWidth = 1.8f / numBars;
    
    for (int i = 0; i < numBars; i++) {
        float x = -0.9f + i * barWidth + barWidth * 0.5f;
        float height = 0.1f + 0.3f * Easing::easeOutQuad(
            fabs(sin(app.globalTime * 3 + i * 0.3f))
        );
        
        Color c = ColorUtils::hsvToRgb(i * 360.0f / numBars + app.globalTime * 30, 0.8f, 0.9f, 0.7f);
        c.apply();
        
        glBegin(GL_QUADS);
        glVertex2f(x - barWidth * 0.4f, -0.95f);
        glVertex2f(x + barWidth * 0.4f, -0.95f);
        c.withAlpha(0.3f).apply();
        glVertex2f(x + barWidth * 0.4f, -0.95f + height);
        glVertex2f(x - barWidth * 0.4f, -0.95f + height);
        glEnd();
        
        // Reflection
        glBegin(GL_QUADS);
        c.withAlpha(0.2f).apply();
        glVertex2f(x - barWidth * 0.4f, -0.95f);
        glVertex2f(x + barWidth * 0.4f, -0.95f);
        c.withAlpha(0).apply();
        glVertex2f(x + barWidth * 0.4f, -0.95f - height * 0.3f);
        glVertex2f(x - barWidth * 0.4f, -0.95f - height * 0.3f);
        glEnd();
    }
    
    // Animated bezier curves
    glLineWidth(2);
    for (int i = 0; i < 5; i++) {
        float offset = i * 0.4f;
        float t = app.globalTime + offset;
        
        Vec2 p0(-0.9f, 0.3f * sin(t));
        Vec2 p1(-0.3f + 0.2f * sin(t * 1.3f), 0.5f * cos(t * 0.7f + offset));
        Vec2 p2(0.3f + 0.2f * cos(t * 1.1f), 0.5f * sin(t * 0.9f + offset));
        Vec2 p3(0.9f, 0.3f * cos(t));
        
        Color c = ColorUtils::hsvToRgb(i * 72 + app.globalTime * 20, 0.9f, 1.0f, 0.6f);
        c.apply();
        Draw::bezierCurve(p0, p1, p2, p3, 80);
    }
    
    // Central pulsing element
    float pulseT = fmod(app.globalTime, 1.0f);
    float pulseScale = Easing::easeOutElastic(pulseT);
    
    glPushMatrix();
    glRotatef(app.angle, 0, 0, 1);
    
    Color starColor = ColorUtils::rainbow(app.globalTime * 0.2f);
    starColor.withAlpha(0.8f).apply();
    Draw::star(0, 0.4f, 0.08f * pulseScale, 0.03f * pulseScale, 5);
    
    // Glow
    for (int i = 3; i > 0; i--) {
        starColor.withAlpha(0.1f).apply();
        Draw::circle(0, 0.4f, 0.08f * pulseScale + i * 0.02f, 20);
    }
    
    glPopMatrix();
}

void renderParticlePlayground() {
    // Interactive particle system scene
    
    // Attractor points
    float attractorAngle = app.globalTime * 0.5f;
    Vec2 attractors[] = {
        Vec2(0.5f * cos(attractorAngle), 0.5f * sin(attractorAngle)),
        Vec2(0.5f * cos(attractorAngle + Config::TWO_PI / 3), 0.5f * sin(attractorAngle + Config::TWO_PI / 3)),
        Vec2(0.5f * cos(attractorAngle + 2 * Config::TWO_PI / 3), 0.5f * sin(attractorAngle + 2 * Config::TWO_PI / 3))
    };
    
    // Draw attractors
    for (int i = 0; i < 3; i++) {
        Color c = ColorUtils::hsvToRgb(i * 120, 0.8f, 1.0f, 0.8f);
        c.apply();
        Draw::circle(attractors[i].x, attractors[i].y, 0.03f, 20);
        
        // Pulsing ring
        float ringPulse = 0.05f + 0.02f * sin(app.globalTime * 3 + i);
        c.withAlpha(0.3f).apply();
        glLineWidth(2);
        Draw::circle(attractors[i].x, attractors[i].y, ringPulse, 30, false);
    }
    
    // Emit particles from attractors
    if (rand() % 5 == 0) {
        for (int i = 0; i < 3; i++) {
            Color c = ColorUtils::hsvToRgb(i * 120 + ((float)rand() / RAND_MAX) * 30, 0.9f, 1.0f);
            app.particles.emit(attractors[i], 2, c, 0.05f, 0.15f, 1.0f, 2.0f, 0.005f, 0.015f, rand() % 3);
        }
    }
    
    // Apply forces to particles (simplified attraction)
    for (auto& p : app.particles.particles) {
        for (const auto& attr : attractors) {
            Vec2 dir = attr - p.pos;
            float dist = dir.length();
            if (dist > 0.05f && dist < 0.5f) {
                Vec2 force = dir.normalize() * (0.1f / (dist * dist));
                p.vel = p.vel + force * app.deltaTime;
            }
        }
        // Damping
        p.vel = p.vel * 0.99f;
        p.acc = Vec2(0, 0); // Remove gravity
    }
    
    // Connection lines between nearby particles
    glLineWidth(1);
    for (size_t i = 0; i < app.particles.particles.size(); i++) {
        for (size_t j = i + 1; j < app.particles.particles.size(); j++) {
            Vec2 diff = app.particles.particles[j].pos - app.particles.particles[i].pos;
            float dist = diff.length();
            
            if (dist < 0.1f) {
                float alpha = (1 - dist / 0.1f) * 0.3f;
                Color(1, 1, 1, alpha).apply();
                glBegin(GL_LINES);
                glVertex2f(app.particles.particles[i].pos.x, app.particles.particles[i].pos.y);
                glVertex2f(app.particles.particles[j].pos.x, app.particles.particles[j].pos.y);
                glEnd();
            }
        }
    }
    
    // Mouse interaction hint
    if (app.mouseDown) {
        Color c = ColorUtils::rainbow(app.globalTime);
        app.particles.emitFirework(app.mousePos, 5, c);
    }
}

void renderParticles() {
    for (const auto& p : app.particles.particles) {
        Draw::particle(p);
    }
}

void renderStarfield() {
    glPointSize(2);
    for (const auto& s : app.stars) {
        float brightness = s.getBrightness(app.globalTime);
        Color(brightness, brightness, brightness * 1.1f, 1).apply();
        glPointSize(s.size);
        glBegin(GL_POINTS);
        glVertex2f(s.pos.x, s.pos.y);
        glEnd();
    }
}

void renderHUD() {
    glColor4f(1, 1, 1, 0.9f);
    
    std::string sceneNames[] = {"Solar System", "Geometric Mandala", "Wave Visualizer", "Particle Playground"};
    
    Draw::text(-0.98f, 0.94f, "Scene: " + sceneNames[app.currentScene], GLUT_BITMAP_HELVETICA_18);
    Draw::text(-0.98f, 0.88f, "Press 1-4: Switch scenes", GLUT_BITMAP_HELVETICA_12);
    Draw::text(-0.98f, 0.83f, "Press SPACE: Pause/Resume", GLUT_BITMAP_HELVETICA_12);
    Draw::text(-0.98f, 0.78f, "Press R: Reset animation", GLUT_BITMAP_HELVETICA_12);
    Draw::text(-0.98f, 0.73f, "Click/Drag: Spawn particles", GLUT_BITMAP_HELVETICA_12);
    
    // FPS counter
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1) << "FPS: " << app.fps;
    glColor4f(0.7f, 1, 0.7f, 0.8f);
    Draw::text(0.75f, 0.94f, oss.str());
    
    // Particle count
    oss.str("");
    oss << "Particles: " << app.particles.count();
    Draw::text(0.72f, 0.88f, oss.str());
    
    // Pause indicator
    if (app.isPaused) {
        glColor4f(1, 0.5f, 0.2f, 0.9f);
        Draw::text(-0.08f, 0, "PAUSED", GLUT_BITMAP_TIMES_ROMAN_24);
    }
}

// ============================================================
// GLUT CALLBACKS
// ============================================================
void display() {
    // Background
    Draw::gradientBackground(
        Color(0.02f, 0.02f, 0.08f),
        Color(0.05f, 0.02f, 0.1f)
    );
    
    glClear(GL_DEPTH_BUFFER_BIT);
    glLoadIdentity();
    
    // Star background
    renderStarfield();
    
    // Current scene
    switch (app.currentScene) {
        case 0: renderSolarSystem(); break;
        case 1: renderGeometricArt(); break;
        case 2: renderWaveVisualizer(); break;
        case 3: renderParticlePlayground(); break;
    }
    
    // Particles (all scenes)
    renderParticles();
    
    // HUD
    renderHUD();
    
    glutSwapBuffers();
}

void update(int value) {
    if (!app.isPaused) {
        app.globalTime += app.deltaTime;
        app.angle += 1.0f;
        
        // Update planets
        for (auto& planet : app.planets) {
            planet.update(app.deltaTime);
        }
        
        // Update particles
        app.particles.update(app.deltaTime);
    }
    
    // FPS calculation
    app.frameCount++;
    app.fpsUpdateTimer += app.deltaTime;
    if (app.fpsUpdateTimer >= 0.5f) {
        app.fps = app.frameCount / app.fpsUpdateTimer;
        app.frameCount = 0;
        app.fpsUpdateTimer = 0;
    }
    
    glutPostRedisplay();
    glutTimerFunc(1000 / Config::TARGET_FPS, update, 0);
}

void keyboard(unsigned char key, int x, int y) {
    switch (key) {
        case '1': case '2': case '3': case '4':
            app.currentScene = key - '1';
            break;
        case ' ':
            app.isPaused = !app.isPaused;
            break;
        case 'r': case 'R':
            app.reset();
            break;
        case 'c': case 'C':
            app.particles.clear();
            break;
        case 27: // ESC
            exit(0);
            break;
    }
}

void specialKeys(int key, int x, int y) {
    switch (key) {
        case GLUT_KEY_LEFT:
            app.currentScene = (app.currentScene - 1 + Config::NUM_SCENES) % Config::NUM_SCENES;
            break;
        case GLUT_KEY_RIGHT:
            app.currentScene = (app.currentScene + 1) % Config::NUM_SCENES;
            break;
    }
}

void mouse(int button, int state, int x, int y) {
    float worldX = (x / (float)Config::WINDOW_WIDTH) * 2 - 1;
    float worldY = -((y / (float)Config::WINDOW_HEIGHT) * 2 - 1);
    app.mousePos = Vec2(worldX, worldY);
    
    if (button == GLUT_LEFT_BUTTON) {
        app.mouseDown = (state == GLUT_DOWN);
        
        if (state == GLUT_DOWN) {
            Color c = ColorUtils::rainbow(app.globalTime * 0.3f);
            app.particles.emitFirework(app.mousePos, 50, c);
        }
    }
}

void mouseMotion(int x, int y) {
    float worldX = (x / (float)Config::WINDOW_WIDTH) * 2 - 1;
    float worldY = -((y / (float)Config::WINDOW_HEIGHT) * 2 - 1);
    app.mousePos = Vec2(worldX, worldY);
    
    if (app.mouseDown) {
        Color c = ColorUtils::rainbow(app.globalTime * 0.5f + worldX);
        app.particles.emit(app.mousePos, 3, c, 0.02f, 0.1f, 0.5f, 1.5f, 0.008f, 0.02f, rand() % 3);
    }
}

void reshape(int w, int h) {
    glViewport(0, 0, w, h);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    float aspect = (float)w / h;
    if (aspect > 1) {
        gluOrtho2D(-aspect, aspect, -1, 1);
    } else {
        gluOrtho2D(-1, 1, -1/aspect, 1/aspect);
    }
    glMatrixMode(GL_MODELVIEW);
}

void init() {
    glClearColor(0.02f, 0.02f, 0.08f, 1.0f);
    
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    
    glEnable(GL_LINE_SMOOTH);
    glEnable(GL_POINT_SMOOTH);
    glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);
    glHint(GL_POINT_SMOOTH_HINT, GL_NICEST);
    
    glMatrixMode(GL_PROJECTION);
    gluOrtho2D(-1, 1, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    
    app.init();
}

// ============================================================
// MAIN
// ============================================================
int main(int argc, char** argv) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB | GLUT_MULTISAMPLE);
    glutInitWindowSize(Config::WINDOW_WIDTH, Config::WINDOW_HEIGHT);
    glutInitWindowPosition(100, 50);
    glutCreateWindow("Advanced OpenGL Animation System - COSC 371");
    
    init();
    
    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutKeyboardFunc(keyboard);
    glutSpecialFunc(specialKeys);
    glutMouseFunc(mouse);
    glutMotionFunc(mouseMotion);
    glutTimerFunc(0, update, 0);
    
    glutMainLoop();
    return 0;
}
