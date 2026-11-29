// Chicago Street Racer - prototype 0.2
// New: start menu, personal Mod Tools (Performance Trainer + car customizer) with live preview.
//
// Driving : W/S or RT/LT = gas / brake-reverse, A/D or left stick = steer,
//           Space or A/Cross = handbrake (drift), Tab or Back/Share = Mod Tools, Esc or Start = menu
// Menus   : Up/Down select, Left/Right change (hold Shift or X = faster), Enter/A confirm,
//           Esc/B back, Q/E or LB/RB switch tabs
//
// Needs SDL2 2.0.18 or newer (uses SDL_RenderGeometry).
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

// Build with -DMOD_TOOLS=OFF (CMake) to turn the Mod Tools off for a release build.
#ifndef MOD_TOOLS
#define MOD_TOOLS 1
#endif
static const bool kModAvailable = (MOD_TOOLS != 0);

static const int   kWidth        = 1280;
static const int   kHeight       = 720;
static const float kMaxSpeed     = 1000.0f;
static const float kMaxReverse   = 300.0f;
static const float kAccel        = 900.0f;
static const float kBrake        = 1400.0f;
static const float kReverseAccel = 500.0f;
static const float kDrag         = 0.35f;
static const float kGrip         = 7.0f;
static const float kGripDrift    = 1.2f;
static const float kSteerRate    = 2.8f;
static const char* kCarFile      = "car_default.cfg";
static const char* kSettingsFile = "settings.cfg";

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// ---------------------------------------------------------------- car data
struct CarSpec {
    // Performance Trainer (1.0 = stock)
    float power = 1, topSpeed = 1, grip = 1, drift = 1, brakes = 1, steering = 1;
    // Wheels (inches / percent)
    float rimSize = 20, rimWidth = 9, tireProfile = 35;
    // Lights
    float headR = 255, headG = 245, headB = 220, headBright = 1.0f;
    float tailR = 255, tailG = 20,  tailB = 20,  tailBright = 1.0f;
    float glowR = 255, glowG = 20,  glowB = 20,  glowBright = 0.6f;
    // Glass (exterior) and interior
    float glassR = 20, glassG = 30, glassB = 40, glassDark = 0.6f;
    float intR = 120, intG = 20, intB = 20;
    // Paint
    float bodyR = 15, bodyG = 15, bodyB = 18;
};

struct Car   { float x = 0, y = 0, vx = 0, vy = 0, angle = -1.5707963f; };
struct Input { float steer = 0, throttle = 0, brake = 0; bool handbrake = false; };

// One row in the Mod Tools menu. The menu is generated from this table.
struct Param { const char* key; const char* label; float* v; float lo, hi, step; };
typedef std::vector<std::vector<Param> > ParamTable;
static const int kGroupCount = 5;
static const char* kGroups[kGroupCount] = { "PERFORMANCE", "WHEELS", "LIGHTS", "GLASS", "PAINT" };

static ParamTable buildParams(CarSpec& s) {
    ParamTable t(kGroupCount);
    t[0] = {
        {"power", "POWER", &s.power, 0.5f, 3.0f, 0.05f},
        {"top_speed", "TOP SPEED", &s.topSpeed, 0.5f, 2.5f, 0.05f},
        {"grip", "GRIP", &s.grip, 0.3f, 2.5f, 0.05f},
        {"drift", "DRIFT", &s.drift, 0.3f, 3.0f, 0.05f},
        {"brakes", "BRAKES", &s.brakes, 0.5f, 3.0f, 0.05f},
        {"steering", "STEERING", &s.steering, 0.5f, 2.5f, 0.05f},
    };
    t[1] = {
        {"rim_size", "RIM SIZE", &s.rimSize, 16, 30, 1},
        {"rim_width", "RIM WIDTH", &s.rimWidth, 6, 16, 0.5f},
        {"tire_profile", "TIRE PROFILE", &s.tireProfile, 15, 70, 1},
    };
    t[2] = {
        {"head_r", "HEADLIGHT R", &s.headR, 0, 255, 5}, {"head_g", "HEADLIGHT G", &s.headG, 0, 255, 5},
        {"head_b", "HEADLIGHT B", &s.headB, 0, 255, 5}, {"head_bright", "HEAD BRIGHT", &s.headBright, 0, 2, 0.1f},
        {"tail_r", "TAILLIGHT R", &s.tailR, 0, 255, 5}, {"tail_g", "TAILLIGHT G", &s.tailG, 0, 255, 5},
        {"tail_b", "TAILLIGHT B", &s.tailB, 0, 255, 5}, {"tail_bright", "TAIL BRIGHT", &s.tailBright, 0, 2, 0.1f},
        {"glow_r", "UNDERGLOW R", &s.glowR, 0, 255, 5}, {"glow_g", "UNDERGLOW G", &s.glowG, 0, 255, 5},
        {"glow_b", "UNDERGLOW B", &s.glowB, 0, 255, 5}, {"glow_bright", "GLOW BRIGHT", &s.glowBright, 0, 2, 0.1f},
    };
    t[3] = {
        {"glass_r", "GLASS R", &s.glassR, 0, 255, 5}, {"glass_g", "GLASS G", &s.glassG, 0, 255, 5},
        {"glass_b", "GLASS B", &s.glassB, 0, 255, 5}, {"glass_dark", "GLASS TINT", &s.glassDark, 0, 1, 0.05f},
        {"int_r", "INTERIOR R", &s.intR, 0, 255, 5}, {"int_g", "INTERIOR G", &s.intG, 0, 255, 5},
        {"int_b", "INTERIOR B", &s.intB, 0, 255, 5},
    };
    t[4] = {
        {"body_r", "BODY R", &s.bodyR, 0, 255, 5}, {"body_g", "BODY G", &s.bodyG, 0, 255, 5},
        {"body_b", "BODY B", &s.bodyB, 0, 255, 5},
    };
    return t;
}

static bool saveSpec(const ParamTable& P, const char* path) {
    FILE* f = std::fopen(path, "w");
    if (!f) return false;
    for (const auto& g : P) for (const Param& p : g) std::fprintf(f, "%s=%g\n", p.key, *p.v);
    std::fclose(f);
    return true;
}

static bool loadSpec(const ParamTable& P, const char* path) {
    FILE* f = std::fopen(path, "r");
    if (!f) return false;
    char line[128];
    while (std::fgets(line, sizeof line, f)) {
        char* eq = std::strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        const float val = (float)std::atof(eq + 1);
        for (const auto& g : P) for (const Param& p : g)
            if (!std::strcmp(p.key, line)) *p.v = clampf(val, p.lo, p.hi);
    }
    std::fclose(f);
    return true;
}

static bool loadModFlag() {
    FILE* f = std::fopen(kSettingsFile, "r");
    if (!f) return true;  // default: on
    char line[64];
    bool on = false;
    while (std::fgets(line, sizeof line, f)) if (!std::strncmp(line, "mod_tools=1", 11)) on = true;
    std::fclose(f);
    return on;
}

static void saveModFlag(bool on) {
    FILE* f = std::fopen(kSettingsFile, "w");
    if (!f) return;
    std::fprintf(f, "mod_tools=%d\n", on ? 1 : 0);
    std::fclose(f);
}

static void adjust(Param& p, int dir, bool fast) {
    float v = *p.v + dir * p.step * (fast ? 5.0f : 1.0f);
    v = std::floor(v / p.step + 0.5f) * p.step;
    *p.v = clampf(v, p.lo, p.hi);
}

static std::string fmt(const Param& p) {
    char b[32];
    if (p.step >= 1.0f) std::snprintf(b, sizeof b, "%d", (int)std::lround(*p.v));
    else                std::snprintf(b, sizeof b, "%.2f", *p.v);
    return b;
}

// ---------------------------------------------------------------- input
enum Nav { N_NONE, N_UP, N_DOWN, N_LEFT, N_RIGHT, N_OK, N_BACK, N_PREV, N_NEXT, N_TUNER };

static Nav navFromEvent(const SDL_Event& e) {
    if (e.type == SDL_KEYDOWN && !e.key.repeat) {
        switch (e.key.keysym.sym) {
            case SDLK_UP:     return N_UP;
            case SDLK_DOWN:   return N_DOWN;
            case SDLK_LEFT:   return N_LEFT;
            case SDLK_RIGHT:  return N_RIGHT;
            case SDLK_RETURN: return N_OK;
            case SDLK_ESCAPE: return N_BACK;
            case SDLK_q:      return N_PREV;
            case SDLK_e:      return N_NEXT;
            case SDLK_TAB:    return N_TUNER;
            default: break;
        }
    }
    if (e.type == SDL_CONTROLLERBUTTONDOWN) {
        switch (e.cbutton.button) {
            case SDL_CONTROLLER_BUTTON_DPAD_UP:       return N_UP;
            case SDL_CONTROLLER_BUTTON_DPAD_DOWN:     return N_DOWN;
            case SDL_CONTROLLER_BUTTON_DPAD_LEFT:     return N_LEFT;
            case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:    return N_RIGHT;
            case SDL_CONTROLLER_BUTTON_A:             return N_OK;
            case SDL_CONTROLLER_BUTTON_B:             return N_BACK;
            case SDL_CONTROLLER_BUTTON_START:         return N_BACK;
            case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:  return N_PREV;
            case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return N_NEXT;
            case SDL_CONTROLLER_BUTTON_BACK:          return N_TUNER;
            default: break;
        }
    }
    return N_NONE;
}

// Left/Right held down in the Mod Tools (keyboard or D-pad), with auto-repeat handled by the caller.
static int heldDir(const std::vector<SDL_GameController*>& pads, bool& fast) {
    const Uint8* k = SDL_GetKeyboardState(nullptr);
    int d = 0;
    if (k[SDL_SCANCODE_LEFT])  d -= 1;
    if (k[SDL_SCANCODE_RIGHT]) d += 1;
    fast = k[SDL_SCANCODE_LSHIFT] || k[SDL_SCANCODE_RSHIFT];
    for (SDL_GameController* p : pads) {
        if (SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_DPAD_LEFT))  d -= 1;
        if (SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) d += 1;
        if (SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_X)) fast = true;
    }
    return d < 0 ? -1 : (d > 0 ? 1 : 0);
}

static float axis(SDL_GameController* pad, SDL_GameControllerAxis a) {
    float v = SDL_GameControllerGetAxis(pad, a) / 32767.0f;
    return std::fabs(v) < 0.12f ? 0.0f : clampf(v, -1.0f, 1.0f);
}

static Input readInput(const std::vector<SDL_GameController*>& pads) {
    Input in;
    const Uint8* k = SDL_GetKeyboardState(nullptr);
    if (k[SDL_SCANCODE_A] || k[SDL_SCANCODE_LEFT])  in.steer -= 1.0f;
    if (k[SDL_SCANCODE_D] || k[SDL_SCANCODE_RIGHT]) in.steer += 1.0f;
    if (k[SDL_SCANCODE_W] || k[SDL_SCANCODE_UP])    in.throttle = 1.0f;
    if (k[SDL_SCANCODE_S] || k[SDL_SCANCODE_DOWN])  in.brake = 1.0f;
    if (k[SDL_SCANCODE_SPACE]) in.handbrake = true;
    for (SDL_GameController* pad : pads) {
        in.steer += axis(pad, SDL_CONTROLLER_AXIS_LEFTX);
        in.throttle = std::max(in.throttle, axis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT));
        in.brake    = std::max(in.brake,    axis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT));
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_A)) in.handbrake = true;
    }
    in.steer = clampf(in.steer, -1.0f, 1.0f);
    return in;
}

// ---------------------------------------------------------------- physics
static void updateCar(Car& c, const Input& in, const CarSpec& sp, float dt) {
    const float fx = std::cos(c.angle), fy = std::sin(c.angle);
    const float rx = -fy, ry = fx;
    float vf = c.vx * fx + c.vy * fy;   // along the nose
    float vl = c.vx * rx + c.vy * ry;   // sideways slide
    const float maxSpeed = kMaxSpeed * sp.topSpeed;

    if (in.throttle > 0.0f)
        vf += kAccel * sp.power * in.throttle * (1.0f - clampf(vf / maxSpeed, 0.0f, 1.0f)) * dt;
    if (in.brake > 0.0f)
        vf -= (vf > 20.0f ? kBrake * sp.brakes : kReverseAccel) * in.brake * dt;
    vf = std::max(vf, -kMaxReverse);
    vf -= vf * kDrag * dt;
    if (in.handbrake) vf -= vf * 0.8f * dt;
    const float grip = in.handbrake ? kGripDrift / sp.drift : kGrip * sp.grip;
    vl *= std::exp(-grip * dt);

    c.vx = fx * vf + rx * vl;
    c.vy = fy * vf + ry * vl;
    c.x += c.vx * dt;
    c.y += c.vy * dt;

    const float authority = clampf(vf / 200.0f, -1.0f, 1.0f) / (1.0f + std::fabs(vf) / 1500.0f);
    c.angle += in.steer * kSteerRate * sp.steering * authority * dt;
}

// ---------------------------------------------------------------- tiny 3x5 pixel font
struct Glyph { char c; const char* bits; };
static const Glyph kFont[] = {
    {'A',"010101111101101"}, {'B',"110101110101110"}, {'C',"011100100100011"}, {'D',"110101101101110"},
    {'E',"111100110100111"}, {'F',"111100110100100"}, {'G',"011100101101011"}, {'H',"101101111101101"},
    {'I',"111010010010111"}, {'J',"001001001101010"}, {'K',"101101110101101"}, {'L',"100100100100111"},
    {'M',"101111111101101"}, {'N',"110101101101101"}, {'O',"010101101101010"}, {'P',"110101110100100"},
    {'Q',"010101101110011"}, {'R',"110101110101101"}, {'S',"011100010001110"}, {'T',"111010010010010"},
    {'U',"101101101101111"}, {'V',"101101101101010"}, {'W',"101101111111101"}, {'X',"101101010101101"},
    {'Y',"101101010010010"}, {'Z',"111001010100111"},
    {'0',"111101101101111"}, {'1',"010110010010111"}, {'2',"110001010100111"}, {'3',"110001010001110"},
    {'4',"101101111001001"}, {'5',"111100110001110"}, {'6',"011100111101111"}, {'7',"111001010010010"},
    {'8',"111101111101111"}, {'9',"111101111001110"},
    {':',"000010000010000"}, {'.',"000000000000010"}, {'-',"000000111000000"}, {'+',"000010111010000"},
    {'/',"001001010100100"}, {'>',"100010001010100"}, {'<',"001010100010001"}, {'%',"101001010100101"},
};

static int textW(const std::string& t, int s) { return t.empty() ? 0 : (int)t.size() * 4 * s - s; }

static void drawText(SDL_Renderer* r, int x, int y, int s, const std::string& t, Uint8 R, Uint8 G, Uint8 B) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, R, G, B, 255);
    for (char ch : t) {
        if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
        for (const Glyph& g : kFont) {
            if (g.c != ch) continue;
            for (int i = 0; i < 15; ++i) {
                if (g.bits[i] != '1') continue;
                SDL_Rect q = { x + (i % 3) * s, y + (i / 3) * s, s, s };
                SDL_RenderFillRect(r, &q);
            }
            break;
        }
        x += 4 * s;
    }
}

// ---------------------------------------------------------------- drawing helpers
static SDL_Color rgba(float r, float g, float b, float a) {
    SDL_Color c = { (Uint8)clampf(r, 0, 255), (Uint8)clampf(g, 0, 255), (Uint8)clampf(b, 0, 255), (Uint8)clampf(a, 0, 255) };
    return c;
}

// Filled rectangle in the car's local space (x forward, y right), scaled by k.
static void fillQuad(SDL_Renderer* r, float cx, float cy, float ang, float k,
                     float ox, float oy, float hl, float hw, SDL_Color col) {
    const float c = std::cos(ang), s = std::sin(ang);
    const float px = cx + (ox * c - oy * s) * k, py = cy + (ox * s + oy * c) * k;
    const float L = hl * k, W = hw * k;
    const float dx[4] = { -1, 1, 1, -1 }, dy[4] = { -1, -1, 1, 1 };
    SDL_Vertex v[4];
    for (int i = 0; i < 4; ++i) {
        const float lx = dx[i] * L, ly = dy[i] * W;
        v[i].position.x = px + lx * c - ly * s;
        v[i].position.y = py + lx * s + ly * c;
        v[i].color = col;
        v[i].tex_coord.x = 0;
        v[i].tex_coord.y = 0;
    }
    const int idx[6] = { 0, 1, 2, 0, 2, 3 };
    SDL_RenderGeometry(r, nullptr, v, 4, idx, 6);
}

// Light cone that fades out with distance (used with additive blending).
static void fillCone(SDL_Renderer* r, float x, float y, float ang, float len, float spread,
                     SDL_Color nearC, SDL_Color farC) {
    SDL_Vertex v[3];
    v[0].position.x = x;                                  v[0].position.y = y;                                  v[0].color = nearC;
    v[1].position.x = x + std::cos(ang - spread) * len;   v[1].position.y = y + std::sin(ang - spread) * len;   v[1].color = farC;
    v[2].position.x = x + std::cos(ang + spread) * len;   v[2].position.y = y + std::sin(ang + spread) * len;   v[2].color = farC;
    for (int i = 0; i < 3; ++i) { v[i].tex_coord.x = 0; v[i].tex_coord.y = 0; }
    SDL_RenderGeometry(r, nullptr, v, 3, nullptr, 0);
}

static void drawCar(SDL_Renderer* r, float cx, float cy, float ang, float k, const CarSpec& sp, bool braking) {
    const float c = std::cos(ang), s = std::sin(ang);
    auto wx = [&](float lx, float ly) { return cx + (lx * c - ly * s) * k; };
    auto wy = [&](float lx, float ly) { return cy + (lx * s + ly * c) * k; };
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);

    // Underglow
    for (int i = 0; i < 5; ++i) {
        const float pad = 3.0f + i * 3.0f;
        fillQuad(r, cx, cy, ang, k, 0, 0, 37 + pad, 16 + pad, rgba(sp.glowR, sp.glowG, sp.glowB, sp.glowBright * 18.0f));
    }

    // Wheels: tire size comes from rim size, rim width and tire profile.
    const float tireW   = sp.rimWidth + 2.0f;
    const float sidewall = tireW * sp.tireProfile / 100.0f;
    const float tl = (sp.rimSize + 2.0f * sidewall) * 0.45f;  // tire half length
    const float tw = tireW * 0.4f;                            // tire half width
    const float rl = sp.rimSize * 0.45f;                      // rim half length
    for (int fxs = -1; fxs <= 1; fxs += 2) {
        for (int sy = -1; sy <= 1; sy += 2) {
            const float wxp = fxs * 23.0f, wyp = sy * (15.0f + tw * 0.5f);
            fillQuad(r, cx, cy, ang, k, wxp, wyp, tl, tw, rgba(18, 18, 20, 255));
            fillQuad(r, cx, cy, ang, k, wxp, wyp + sy * tw * 0.15f, rl, tw * 0.55f, rgba(205, 210, 222, 255));
        }
    }

    // Body
    const float bR = sp.bodyR, bG = sp.bodyG, bB = sp.bodyB;
    fillQuad(r, cx, cy, ang, k, 0, 0, 36.5f, 16.5f, rgba(75, 78, 90, 255));
    fillQuad(r, cx, cy, ang, k, 0, 0, 35, 15, rgba(bR, bG, bB, 255));
    fillQuad(r, cx, cy, ang, k, 20, 0, 13, 5, rgba(bR + 30, bG + 30, bB + 30, 255));
    fillQuad(r, cx, cy, ang, k, -33, -13, 5, 1.5f, rgba(bR + 30, bG + 30, bB + 30, 255));
    fillQuad(r, cx, cy, ang, k, -33, 13, 5, 1.5f, rgba(bR + 30, bG + 30, bB + 30, 255));

    // Interior, then tinted glass on top (lighter tint = interior shows through)
    fillQuad(r, cx, cy, ang, k, -3, 0, 9, 9, rgba(sp.intR, sp.intG, sp.intB, 255));
    fillQuad(r, cx, cy, ang, k, -2, 0, 12, 11.5f, rgba(sp.glassR, sp.glassG, sp.glassB, sp.glassDark * 255.0f));

    // Light units
    const float hb = clampf(sp.headBright, 0.0f, 1.5f);
    const float tb = clampf(sp.tailBright * (braking ? 1.8f : 1.0f), 0.0f, 2.0f);
    const float tbc = clampf(tb, 0.0f, 1.5f);
    for (int sgn = -1; sgn <= 1; sgn += 2) {
        fillQuad(r, cx, cy, ang, k, 34, sgn * 10.0f, 2.5f, 4, rgba(sp.headR * hb, sp.headG * hb, sp.headB * hb, 255));
        fillQuad(r, cx, cy, ang, k, -34, sgn * 10.0f, 2, 4.5f, rgba(sp.tailR * tbc, sp.tailG * tbc, sp.tailB * tbc, 255));
    }

    // Glow (additive)
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_ADD);
    for (int sgn = -1; sgn <= 1; sgn += 2) {
        fillCone(r, wx(36, sgn * 10.0f), wy(36, sgn * 10.0f), ang, (60.0f + 90.0f * sp.headBright) * k, 0.30f,
                 rgba(sp.headR, sp.headG, sp.headB, 110.0f * sp.headBright), rgba(sp.headR, sp.headG, sp.headB, 0));
        fillCone(r, wx(-36, sgn * 10.0f), wy(-36, sgn * 10.0f), ang + 3.14159265f, (14.0f + 22.0f * tb) * k, 0.7f,
                 rgba(sp.tailR, sp.tailG, sp.tailB, 140.0f * tb), rgba(sp.tailR, sp.tailG, sp.tailB, 0));
    }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
}

static void drawGrid(SDL_Renderer* r, float camX, float camY) {
    const float spacing = 120.0f, hw = kWidth * 0.5f, hh = kHeight * 0.5f;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, 40, 44, 52, 255);
    for (float gx = std::floor((camX - hw) / spacing) * spacing; gx < camX + hw; gx += spacing) {
        const int sx = (int)(gx - camX + hw);
        SDL_RenderDrawLine(r, sx, 0, sx, kHeight);
    }
    for (float gy = std::floor((camY - hh) / spacing) * spacing; gy < camY + hh; gy += spacing) {
        const int sy = (int)(gy - camY + hh);
        SDL_RenderDrawLine(r, 0, sy, kWidth, sy);
    }
}

// ---------------------------------------------------------------- screens
static void drawDrive(SDL_Renderer* r, const Car& car, const CarSpec& sp, bool braking, bool modOn, int pads) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, 18, 20, 24, 255);
    SDL_RenderClear(r);
    drawGrid(r, car.x, car.y);
    drawCar(r, kWidth * 0.5f, kHeight * 0.5f, car.angle, 1.0f, sp, braking);

    const float speed = std::sqrt(car.vx * car.vx + car.vy * car.vy);
    drawText(r, 20, kHeight - 62, 3, std::to_string((int)(speed * 0.12f)) + " MPH", 240, 240, 245);
    SDL_Rect bar = { 20, kHeight - 30, (int)(300.0f * clampf(speed / (kMaxSpeed * sp.topSpeed), 0.0f, 1.0f)), 10 };
    SDL_SetRenderDrawColor(r, 80, 200, 120, 255);
    SDL_RenderFillRect(r, &bar);
    drawText(r, kWidth - 330, kHeight - 28, 2, modOn ? "TAB: MOD TOOLS   ESC: MENU" : "ESC: MENU", 130, 135, 150);
    drawText(r, kWidth - 110, 16, 2, "PADS: " + std::to_string(pads), 130, 135, 150);
}

static void drawStart(SDL_Renderer* r, int sel, bool modOn) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, 14, 15, 18, 255);
    SDL_RenderClear(r);
    drawGrid(r, 0, 0);
    const std::string title = "CHICAGO STREET RACER";
    drawText(r, (kWidth - textW(title, 7)) / 2, 150, 7, title, 235, 60, 60);

    std::vector<std::string> items;
    items.push_back("START DRIVING");
    if (kModAvailable) items.push_back(std::string("MOD TOOLS: ") + (modOn ? "ON" : "OFF"));
    items.push_back("QUIT");
    for (size_t i = 0; i < items.size(); ++i) {
        const bool on = (int)i == sel;
        const std::string t = (on ? "> " : "  ") + items[i];
        drawText(r, (kWidth - textW(t, 4)) / 2, 330 + (int)i * 64, 4, t, on ? 255 : 150, on ? 200 : 152, on ? 40 : 160);
    }
    const std::string hint = "UP DOWN SELECT   ENTER OR A CONFIRM   LEFT RIGHT TOGGLE";
    drawText(r, (kWidth - textW(hint, 2)) / 2, kHeight - 50, 2, hint, 110, 114, 130);
}

static void drawTuner(SDL_Renderer* r, const CarSpec& sp, const ParamTable& P, int group, int sel,
                      bool braking, const std::string& status) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, 14, 15, 18, 255);
    SDL_RenderClear(r);
    drawGrid(r, 0, 0);
    drawCar(r, kWidth * 0.73f, kHeight * 0.5f, -1.5707963f, 3.2f, sp, braking);

    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 205);
    SDL_Rect panel = { 20, 20, 560, 680 };
    SDL_RenderFillRect(r, &panel);

    drawText(r, 40, 36, 4, "MOD TOOLS", 255, 200, 40);
    int tx = 40;
    for (int g = 0; g < kGroupCount; ++g) {
        const bool on = g == group;
        drawText(r, tx, 82, 2, kGroups[g], on ? 255 : 140, on ? 200 : 142, on ? 40 : 155);
        tx += textW(kGroups[g], 2) + 16;
    }

    const int rowH = 34, y0 = 116;
    const int n = (int)P[group].size();
    const int rows = n + 3;
    const char* actions[3] = { "SAVE CAR", "LOAD CAR", "RESET ALL" };
    for (int i = 0; i < rows; ++i) {
        const int y = y0 + i * rowH;
        const bool on = i == sel;
        if (on) {
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, 255, 200, 40, 50);
            SDL_Rect hl = { 30, y - 6, 540, rowH - 4 };
            SDL_RenderFillRect(r, &hl);
        }
        if (i < n) {
            const Param& p = P[group][i];
            drawText(r, 44, y, 3, p.label, on ? 255 : 200, on ? 200 : 204, on ? 40 : 215);
            drawText(r, 300, y, 3, fmt(p), 240, 240, 245);
            SDL_Rect back = { 410, y + 3, 150, 10 };
            SDL_SetRenderDrawColor(r, 60, 62, 72, 255);
            SDL_RenderFillRect(r, &back);
            SDL_Rect fill = { 410, y + 3, (int)(150.0f * (*p.v - p.lo) / (p.hi - p.lo)), 10 };
            if (on) SDL_SetRenderDrawColor(r, 255, 200, 40, 255); else SDL_SetRenderDrawColor(r, 110, 150, 215, 255);
            SDL_RenderFillRect(r, &fill);
        } else {
            drawText(r, 44, y, 3, actions[i - n], on ? 255 : 120, on ? 255 : 220, on ? 160 : 140);
        }
    }
    drawText(r, 40, 640, 2, status, 120, 220, 140);
    drawText(r, 40, 664, 2, "UP DOWN SELECT   LEFT RIGHT CHANGE   SHIFT FAST", 110, 114, 130);
    drawText(r, 40, 680, 2, "Q E TABS   HOLD SPACE BRAKE LIGHTS   TAB EXIT", 110, 114, 130);
}

// ---------------------------------------------------------------- main
enum class Screen { Start, Drive, Tuner };

int main(int, char**) {
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER) != 0) {
        std::fprintf(stderr, "SDL init failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window* win = SDL_CreateWindow("Chicago Street Racer", SDL_WINDOWPOS_CENTERED,
                                       SDL_WINDOWPOS_CENTERED, kWidth, kHeight, 0);
    SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!win || !ren) {
        std::fprintf(stderr, "Window/renderer failed: %s\n", SDL_GetError());
        return 1;
    }

    std::vector<SDL_GameController*> pads;
    for (int i = 0; i < SDL_NumJoysticks(); ++i)
        if (SDL_IsGameController(i))
            if (SDL_GameController* p = SDL_GameControllerOpen(i)) pads.push_back(p);

    CarSpec spec;
    ParamTable P = buildParams(spec);
    loadSpec(P, kCarFile);
    bool modOn = kModAvailable && loadModFlag();

    Car car;
    Screen screen = Screen::Start;
    int startSel = 0, group = 0, sel = 0, prevDir = 0;
    Uint32 nextRepeat = 0;
    std::string status;
    bool running = true;
    Uint32 last = SDL_GetTicks();

    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;
            if (e.type == SDL_CONTROLLERDEVICEADDED)
                if (SDL_GameController* p = SDL_GameControllerOpen(e.cdevice.which)) pads.push_back(p);
            if (e.type == SDL_CONTROLLERDEVICEREMOVED) {
                SDL_GameController* p = SDL_GameControllerFromInstanceID(e.cdevice.which);
                pads.erase(std::remove(pads.begin(), pads.end(), p), pads.end());
                if (p) SDL_GameControllerClose(p);
            }

            const Nav n = navFromEvent(e);
            if (n == N_NONE) continue;

            if (screen == Screen::Start) {
                const int items = kModAvailable ? 3 : 2;
                const int quitIdx = items - 1;
                switch (n) {
                    case N_UP:   startSel = (startSel + items - 1) % items; break;
                    case N_DOWN: startSel = (startSel + 1) % items; break;
                    case N_LEFT:
                    case N_RIGHT:
                        if (kModAvailable && startSel == 1) { modOn = !modOn; saveModFlag(modOn); }
                        break;
                    case N_OK:
                        if (startSel == 0) screen = Screen::Drive;
                        else if (startSel == quitIdx) running = false;
                        else if (kModAvailable && startSel == 1) { modOn = !modOn; saveModFlag(modOn); }
                        break;
                    case N_BACK: running = false; break;
                    default: break;
                }
            } else if (screen == Screen::Drive) {
                if (n == N_BACK) screen = Screen::Start;
                if (n == N_TUNER && kModAvailable && modOn) { screen = Screen::Tuner; prevDir = 0; status.clear(); }
            } else {  // Tuner
                const int count = (int)P[group].size();
                int rows = count + 3;
                switch (n) {
                    case N_UP:   sel = (sel + rows - 1) % rows; break;
                    case N_DOWN: sel = (sel + 1) % rows; break;
                    case N_PREV: group = (group + kGroupCount - 1) % kGroupCount; sel = 0; break;
                    case N_NEXT: group = (group + 1) % kGroupCount; sel = 0; break;
                    case N_OK:
                        if (sel >= count) {
                            const int a = sel - count;
                            if (a == 0) status = saveSpec(P, kCarFile) ? "SAVED" : "SAVE FAILED";
                            if (a == 1) status = loadSpec(P, kCarFile) ? "LOADED" : "NO SAVE FILE YET";
                            if (a == 2) { spec = CarSpec(); status = "RESET"; }
                        }
                        break;
                    case N_BACK:
                    case N_TUNER: screen = Screen::Drive; break;
                    default: break;
                }
            }
        }

        const Uint32 now = SDL_GetTicks();
        const float dt = clampf((now - last) / 1000.0f, 0.0f, 0.05f);
        last = now;

        if (screen == Screen::Start) {
            drawStart(ren, startSel, modOn);
        } else if (screen == Screen::Drive) {
            const Input in = readInput(pads);
            updateCar(car, in, spec, dt);
            drawDrive(ren, car, spec, in.brake > 0.1f, kModAvailable && modOn, (int)pads.size());
        } else {
            bool fast = false;
            const int d = heldDir(pads, fast);
            if (d != 0) {
                const bool fire = (d != prevDir) || now >= nextRepeat;
                if (fire) {
                    if (sel < (int)P[group].size()) adjust(P[group][sel], d, fast);
                    nextRepeat = now + (d != prevDir ? 350u : 55u);
                }
            }
            prevDir = d;
            const bool braking = SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_SPACE] != 0;
            drawTuner(ren, spec, P, group, sel, braking, status);
        }
        SDL_RenderPresent(ren);
    }

    for (SDL_GameController* p : pads) SDL_GameControllerClose(p);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
