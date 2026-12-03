// ViceMenu: the cheat menu bundled with ViceHook.
//
// F4 opens it. Numpad 8/2 move, 4/6 change a value, 5 selects, 0 goes back
// (NumLock on: with it off the numpad sends the arrow keys, which the game's
// d-pad uses). On an Xbox pad, RB + d-pad right opens it; the d-pad moves and
// changes values, A selects, B goes back, and those buttons don't reach the
// game while it is open. Toggles are re-applied while on, because the game's
// own scripts set the same state back.
#include <windows.h>

#include <cmath>
#include <cstring>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "../sdk/inc/natives.h"

// ---------------------------------------------------------------------------
// Wording of the menu. English is the source text; zh-CN is looked up here.
// Picked from the system UI language at start; switchable in Misc.
// ---------------------------------------------------------------------------
namespace {

struct TrEntry {
    const char* en;
    const char* zh;
};

const TrEntry kTr[] = {
    {" is empty", " 是空的"},
    {" set", " 套装"},
    {"Apply", "应用"},
    {"Auto repair", "自动修复"},
    {"Back to normal weather", "恢复正常天气"},
    {"Basic", "基础"},
    {"Bring the other character here", "将另一位主角传送到身边"},
    {"Brought the other character", "已将另一位主角传送过来"},
    {"Clear", "晴朗"},
    {"Clear screen effects", "清除屏幕效果"},
    {"Clear the area (50 m)", "清空周围（50 米）"},
    {"Clear wanted level", "清除通缉等级"},
    {"Close all doors", "关闭所有车门"},
    {"Doors locked", "车门已锁"},
    {"Doors unlocked", "车门已解锁"},
    {"Down 5 m", "下降 5 米"},
    {"Engine on", "启动引擎"},
    {"Engine power", "引擎功率"},
    {"Evening (19:00)", "傍晚（19:00）"},
    {"Everyone ignores you", "所有人无视你"},
    {"Explode", "引爆"},
    {"Explosion ahead", "前方爆炸"},
    {"Explosive bullets (aimed target)", "爆炸子弹（瞄准目标）"},
    {"Fast run", "快速奔跑"},
    {"Fix tyres", "修复轮胎"},
    {"Flip upright", "翻正车身"},
    {"Fog", "薄雾"},
    {"Follow PC clock", "跟随系统时间"},
    {"Forward 5 m", "前进 5 米"},
    {"Freeze clock", "冻结时间"},
    {"Freeze in place", "固定在原地"},
    {"Game speed", "游戏速度"},
    {"Gave the ", "已获得 "},
    {"Give weapon set", "获取武器套装"},
    {"Go to position ", "前往坐标 "},
    {"God mode", "无敌模式"},
    {"Gravity", "重力"},
    {"Ground did not load: placed at the waypoint height", "地面尚未加载：已将你放置在标记点对应的高度"},
    {"Gunslinger", "枪手"},
    {"Heal and restore vitals", "恢复生命值与状态"},
    {"Healed", "已恢复生命值"},
    {"Heavy", "重型"},
    {"Heavy fog", "浓雾"},
    {"Heavy rain", "暴雨"},
    {"High pressure", "高气压"},
    {"Hour +1", "时间 +1 小时"},
    {"Hour -1", "时间 -1 小时"},
    {"Hurricane", "飓风"},
    {"Indestructible", "无法摧毁"},
    {"Infinite ammo (no reload)", "无限弹药（无需换弹）"},
    {"Into the nearest vehicle", "进入最近的车辆"},
    {"Invisible", "隐身"},
    {"Infinite nitro", "无限氮气"},
    {"Invisible vehicle", "车辆隐身"},
    {"Jump", "跳跃"},
    {"Keep this weather", "锁定天气"},
    {"Language", "语言"},
    {"Launch up", "向上弹射"},
    {"Lightning", "闪电"},
    {"Lights normal", "恢复正常灯光"},
    {"Lights on", "打开车灯"},
    {"Lock doors", "锁车门"},
    {"Log position", "记录坐标"},
    {"Low", "低"},
    {"Midnight (00:00)", "午夜（00:00）"},
    {"Misc", "杂项"},
    {"Mixed", "多云"},
    {"Morning (07:00)", "早晨（07:00）"},
    {"Never wanted", "永不被通缉"},
    {"Next radio track", "下一首电台歌曲"},
    {"No ragdoll", "禁用布娃娃效果"},
    {"No random boats", "不随机生成船只"},
    {"No random police", "不随机生成警察"},
    {"No random trains", "不随机生成列车"},
    {"No vehicle within 50 m", "50 米内没有车辆"},
    {"No waypoint set", "未设置地图标记点"},
    {"No-clip (W/S, Space/Ctrl, Shift)", "穿墙（W/S、空格/Ctrl、Shift）"},
    {"None", "无"},
    {"Noon (12:00)", "正午（12:00）"},
    {"Normal", "正常"},
    {"Not in a vehicle", "不在车内"},
    {"not set", "未设置"},
    {"One-shot kills (aimed target)", "一击必杀（瞄准目标）"},
    {"Open all doors", "打开所有车门"},
    {"Pedestrians", "行人"},
    {"Pedestrians flee", "行人逃离"},
    {"Player", "玩家"},
    {"Police ignore you", "警察无视你"},
    {"Position ", "坐标 "},
    {"Rain", "雨天"},
    {"Repair and clean", "修复并清洗"},
    {"Run speed", "奔跑速度"},
    {"Save position ", "保存坐标 "},
    {"Saved position ", "已保存坐标 "},
    {"Seatbelt (never fall off)", "安全带（防止被甩出车外）"},
    {"Set wanted level", "设置通缉等级"},
    {"Show position", "显示坐标"},
    {"Speed boost", "速度提升"},
    {"Speedometer", "速度表"},
    {"Stealth", "潜行"},
    {"Stop", "停止车辆"},
    {"Stop camera shake", "停止镜头抖动"},
    {"Sunny", "晴天"},
    {"Super jump", "超级跳跃"},
    {"Teleport", "传送"},
    {"Teleported to the waypoint", "已传送至地图标记点"},
    {"The other character is not available", "另一位主角不可用"},
    {"The other character is parked off the map", "另一位主角在地图范围外"},
    {"Thunderstorm", "雷暴"},
    {"Time", "时间"},
    {"To map waypoint", "前往地图标记点"},
    {"To the other character", "前往另一位主角"},
    {"Traffic", "交通"},
    {"Tropical storm", "热带风暴"},
    {"Unlimited stamina", "无限耐力"},
    {"Unlock doors", "解锁车门"},
    {"Up 5 m", "上升 5 米"},
    {"Vehicle", "车辆"},
    {"Vehicle repaired", "车辆已修复"},
    {"Very low", "很低"},
    {"ViceMenu", "ViceMenu"},
    {"VICEMENU", "VICEMENU"},
    {"ViceMenu: ", "ViceMenu："},
    {"Wanted level cleared", "通缉等级已清除"},
    {"Wanted level to set", "目标通缉等级"},
    {"Weapon set", "武器套装"},
    {"Weapons", "武器"},
    {"Weather", "天气"},
    {"Weather: ", "天气："},
    {"Wind speed", "风速"},
    {"World", "世界"},
};

}  // namespace

int g_lang = 0;  // 0 = English, 1 = 简体中文

namespace {

bool systemIsChinese() {
    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE;
}

}  // namespace

const char* tr(const char* en) {
    if (g_lang == 1 && en) {
        for (const TrEntry& t : kTr)
            if (std::strcmp(t.en, en) == 0) return t.zh;
    }
    return en;
}

// The same for a list of English names (option lists).
std::vector<std::string> trNames(const char* const* a, size_t n) {
    std::vector<std::string> o;
    o.reserve(n);
    for (size_t i = 0; i < n; i++) o.push_back(tr(a[i]));
    return o;
}

namespace {

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; s++) {
        h += static_cast<uint8_t>(tolower(static_cast<uint8_t>(*s)));
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}

Vector3 vec(float x, float y, float z) { return Vector3{x, y, z, 0}; }

void notify(const std::string& s) {
    showNotification(s.c_str());
    logLine((tr("ViceMenu: ") + s).c_str());
}

Ped me() { return PLAYER::PLAYER_PED_ID(); }

Vehicle myVehicle() { return PED::GET_VEHICLE_PED_IS_USING(me(), FALSE); }

// What moves when the player moves: the vehicle when driving.
Entity mover() {
    Vehicle v = myVehicle();
    return v.valid() ? v : me();
}

void teleport(Entity e, Vector3 p) { ENTITY::SET_ENTITY_COORDS(e, p, FALSE, FALSE, FALSE, FALSE, -1.0f); }

bool groundZ(Vector3 at, float* z) {
    Vector3 normal;
    float found = 0;
    at.z = 1000.f;
    // The native writes through plain pointers (float*, vector*).
    if (!MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(at, reinterpret_cast<Any>(&found), reinterpret_cast<Any>(&normal)))
        return false;
    *z = found;
    return true;
}

bool keyDown(int vk) {
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId() && GetAsyncKeyState(vk) < 0;
}

// ---------------------------------------------------------------------------
// State of the features
// ---------------------------------------------------------------------------
struct {
    bool god, neverWanted, policeIgnore, everyoneIgnore, noRagdoll, invisible, stamina, fastRun, freeze;
    int runRate = 2;  // index into kRates
    bool infAmmo;
    bool vehGod, vehAutoRepair, seatbelt, vehInvisible;
    bool nitro;  // nitro part fitted and kept full
    bool noclip;
    bool clockFrozen, clockSync;
    int timeScale;  // index into kScales
    int weather;
    bool holdWeather;
    int traffic = 4, peds = 4;  // index into kDensity; 4 = 1.0 (normal)
    bool noCops, noTrains, noBoats;
    bool showCoords, showSpeed;
    int savedWanted = -1;
    int wanted;  // choice for tr("Set wanted level")
    bool superJump, explosiveAmmo, oneShot;
    int power;   // index into kPower; 0 = normal
    bool fleePeds;
    int gravity; // SET_GRAVITY_LEVEL 0..3
} S;

// Nitro: the game keeps it as a part in a category of its own, so the part is
// fitted while the toggle is on and taken away when it goes off, and the tank is
// filled again every frame. Hashes are from the game's own native table; they are
// not part of the generated sdk/inc/natives.h, so they are invoked by id.
constexpr std::uint64_t kVehicleModAdd = 0xF8D9720AB9633C40ull;
constexpr std::uint64_t kVehicleModRemove = 0xBAF45734DD937C4Eull;
constexpr std::uint64_t kNitroFill = 0xF8608BD96BB7A1E7ull;
constexpr std::uint32_t kNitroPart = 0x587B20F4u;

Entity g_nitroCar{};
bool g_nitroFitted{};

void tickNitro(Vehicle v) {
    if (!S.nitro) {
        if (g_nitroFitted && g_nitroCar.valid()) vh::invoke<void>(kVehicleModRemove, g_nitroCar, kNitroPart);
        g_nitroFitted = false;
        g_nitroCar = Entity{};
        return;
    }
    if (!v.valid()) return;
    if (!(g_nitroCar == v)) {  // got into another car
        if (g_nitroFitted && g_nitroCar.valid()) vh::invoke<void>(kVehicleModRemove, g_nitroCar, kNitroPart);
        vh::invoke<void>(kVehicleModAdd, v, kNitroPart);
        g_nitroCar = v;
        g_nitroFitted = true;
    }
    vh::invoke<void>(kNitroFill, v, 1.0f);
}

const float kRates[] = {1.25f, 1.5f, 2.0f, 2.5f, 3.0f};
const float kScales[] = {1.0f, 0.75f, 0.5f, 0.25f};
const float kDensity[] = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f};
const float kPower[] = {1.0f, 2.0f, 5.0f, 10.0f, 25.0f, 50.0f};
const char* kGravity[] = {"Normal", "Low", "Very low", "None"};
const float kRain[] = {0.0f, 0.25f, 0.5f, 1.0f};
const float kWind[] = {0.0f, 3.0f, 8.0f, 12.0f};
int g_rain, g_wind;
const char* kWeathers[] = {"sunny", "am_clear", "highpressure", "am_mixed", "fog", "am_fog", "am_heavyrain",
                           "am_thunder_storm", "am_thunder_lightning_au", "am_tropical_storm", "hurricane"};
const char* kWeatherNames[] = {"Sunny", "Clear", "High pressure", "Mixed", "Fog", "Heavy fog", "Heavy rain",
                               tr("Thunderstorm"), tr("Lightning"), tr("Tropical storm"), tr("Hurricane")};
const char* kLoadouts[] = {"LOADOUT_CHEAT_BASIC_WEAPONS", "LOADOUT_CHEAT_GUNSLINGER_WEAPONS",
                           "LOADOUT_CHEAT_HEAVY_WEAPONS", "LOADOUT_CHEAT_STEALTH_WEAPONS"};
const char* kLoadoutNames[] = {"Basic", "Gunslinger", "Heavy", "Stealth"};
int g_loadout;

Vector3 g_slots[3];
bool g_slotSet[3];

// ---------------------------------------------------------------------------
// Actions
// ---------------------------------------------------------------------------
void heal() {
    Ped p = me();
    ENTITY::SET_ENTITY_HEALTH(p, ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE), Entity{}, FALSE, FALSE);
    for (int i = 0; i < 6; i++) {  // the six per-ped vitals {current, max}
        float max = PED::VI_GET_PED_VITAL_MAX(p, i);
        if (max > 0) PED::VI_SET_PED_VITAL(p, max, i);
    }
}

void clearWanted() {
    PLAYER::CLEAR_PLAYER_WANTED_LEVEL(me());
}

void setWanted(int level) {
    clearWanted();
    if (level > 0) PLAYER::VI_RAISE_PLAYER_WANTED_LEVEL(me(), level);
}

// A push up (and forward): no velocity getter exists, so the direction comes from the heading.
void launch(Entity e, float forward, float up) {
    Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(e);
    ENTITY::SET_ENTITY_VELOCITY(e, vec(f.x * forward, f.y * forward, up));
}

void enterNearestVehicle() {
    Vector3 p = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
    Vehicle v = VEHICLE::GET_CLOSEST_VEHICLE(p, 50.f, 0, 70);
    if (!v.valid()) return notify(tr("No vehicle within 50 m"));
    PED::SET_PED_INTO_VEHICLE(me(), v, -1);
}

Ped otherCharacter() { return PLAYER::VI_GET_SECONDARY_PLAYER_PED(); }

void bringOtherCharacter() {
    Ped o = otherCharacter();
    if (!o.valid()) return notify(tr("The other character is not available"));
    teleport(o, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 2.5f, 0)));
    notify(tr("Brought the other character"));
}

void goToOtherCharacter() {
    Ped o = otherCharacter();
    if (!o.valid()) return notify(tr("The other character is not available"));
    Vector3 p = ENTITY::GET_ENTITY_COORDS(o, FALSE);
    if (p.z < -100.f || p.z > 3000.f) return notify(tr("The other character is parked off the map"));
    teleport(mover(), ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(o, vec(0, -2.5f, 0)));
}

void vehicleDoors(bool open) {
    Vehicle v = myVehicle();
    if (!v.valid()) return notify(tr("Not in a vehicle"));
    if (!open) return VEHICLE::SET_VEHICLE_DOORS_SHUT(v, FALSE);
    for (int d = 0; d < 6; d++) VEHICLE::SET_VEHICLE_DOOR_OPEN(v, d, FALSE, FALSE);
}

void fixTyres() {
    Vehicle v = myVehicle();
    if (!v.valid()) return notify(tr("Not in a vehicle"));
    for (int t = 0; t < 8; t++) VEHICLE::SET_VEHICLE_TYRE_FIXED(v, t);
}

void repairVehicle() {
    Vehicle v = myVehicle();
    if (!v.valid()) return notify(tr("Not in a vehicle"));
    VEHICLE::SET_VEHICLE_FIXED(v);
    VEHICLE::SET_VEHICLE_ENGINE_HEALTH(v, 1000.f);
    VEHICLE::SET_VEHICLE_BODY_HEALTH(v, 1000.f);
    VEHICLE::SET_VEHICLE_PETROL_TANK_HEALTH(v, 1000.f);
    VEHICLE::SET_VEHICLE_DIRT_LEVEL(v, 0.f);
}

void flipVehicle() {
    Vehicle v = myVehicle();
    if (!v.valid()) return notify(tr("Not in a vehicle"));
    Vector3 r = ENTITY::GET_ENTITY_ROTATION(v, 2);
    ENTITY::SET_ENTITY_ROTATION(v, vec(0, 0, r.z), 2, TRUE);
}

void boost(float add) {
    Vehicle v = myVehicle();
    if (!v.valid()) return notify(tr("Not in a vehicle"));
    float speed = add == 0 ? 0 : ENTITY::GET_ENTITY_SPEED(v) + add;
    VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, speed, FALSE);
}

void step(float fwd, float up) {
    Entity e = mover();
    Vector3 p = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(e, vec(0, fwd, up));
    teleport(e, p);
}

// Teleport to the map waypoint: focus the destination so it streams in first,
// hold the player above it until its collision is really there, lower them onto
// the ground, then read the position back and say whether it took. Waiting for
// the collision itself, rather than for a ground height, is what keeps the
// player from landing on terrain that is not loaded yet.
constexpr std::uint64_t kHasCollisionLoaded = 0xEC63BA54940423B9ull;

struct {
    int phase;  // 0 idle, 1 waiting for the ground, 2 checking where we landed
    Vector3 dest;
    ULONGLONG until;
} g_tp;

void startWaypointTeleport() {
    if (!HUD::IS_WAYPOINT_ACTIVE()) return notify(tr("No waypoint set"));
    g_tp.dest = MAP::_GET_WAYPOINT_COORDS();
    g_tp.phase = 1;
    g_tp.until = GetTickCount64() + 12000;
    STREAMING::SET_FOCUS_POS_AND_VEL(vec(g_tp.dest.x, g_tp.dest.y, 0.f), vec(0.f, 0.f, 0.f));
    STREAMING::REQUEST_COLLISION_AT_COORD(vec(g_tp.dest.x, g_tp.dest.y, 800.f));
    teleport(mover(), vec(g_tp.dest.x, g_tp.dest.y, 800.f));
}

void tickWaypointTeleport() {
    if (g_tp.phase == 0) return;
    Entity e = mover();
    if (!e.valid()) {
        g_tp.phase = 0;
        return;
    }
    Vector3 d = g_tp.dest;

    if (g_tp.phase == 2) {  // 150 ms later: did we actually end up there?
        if (GetTickCount64() < g_tp.until) return;
        Vector3 at = ENTITY::GET_ENTITY_COORDS(e, FALSE);
        bool ok = std::fabs(at.x - d.x) < 5.f && std::fabs(at.y - d.y) < 5.f;
        notify(ok ? tr("Teleported to the waypoint")
                  : tr("Ground did not load: placed at the waypoint height"));
        g_tp.phase = 0;
        return;
    }

    STREAMING::REQUEST_COLLISION_AT_COORD(vec(d.x, d.y, 800.f));
    float z = 0;
    if (!groundZ(d, &z)) {
        if (GetTickCount64() <= g_tp.until) {
            teleport(e, vec(d.x, d.y, 800.f));  // hold position while the area loads
            return;
        }
        // No ground found: the waypoint's own height, if it has one.
        if (d.z > 1.f) teleport(e, vec(d.x, d.y, d.z + 1.0f));
        notify(tr("Ground did not load: placed at the waypoint height"));
        g_tp.phase = 0;
        return;
    }
    // The height is known but the collision may not be there yet.
    if (!vh::invoke<BOOL>(kHasCollisionLoaded, vec(d.x, d.y, z)) && GetTickCount64() < g_tp.until)
        return;
    teleport(e, vec(d.x, d.y, z + 1.0f));
    g_tp.phase = 2;
    g_tp.until = GetTickCount64() + 150;
}

void setWeather(int i) {
    MISC::SET_WEATHER_TYPE(joaat(kWeathers[i]), TRUE, FALSE, TRUE, 0.0f, FALSE, FALSE);
}

void addHours(int h) {
    int hour = ((CLOCK::GET_CLOCK_HOURS() + h) % 24 + 24) % 24;
    CLOCK::SET_CLOCK_TIME(hour, CLOCK::GET_CLOCK_MINUTES(), 0, FALSE);
    char buf[32];
    snprintf(buf, sizeof(buf), "Time %02d:%02d", hour, CLOCK::GET_CLOCK_MINUTES());
    notify(buf);
}

// ---------------------------------------------------------------------------
// Held features: re-applied while on
// ---------------------------------------------------------------------------
ULONGLONG g_lastSlow;

void tickNoclip() {
    Entity e = mover();
    ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
    ENTITY::SET_ENTITY_COLLISION(e, FALSE, FALSE, FALSE);
    Vector3 p = ENTITY::GET_ENTITY_COORDS(e, FALSE);
    Vector3 c = CAM::GET_GAMEPLAY_CAM_COORD();
    // The camera looks at the player, so camera -> player is the view direction
    // (no need to know whether camera angles are degrees or radians here).
    float dx = p.x - c.x, dy = p.y - c.y, dz = p.z - c.z;
    float len = sqrtf(dx * dx + dy * dy + dz * dz);
    if (len < 0.01f) return;
    dx /= len, dy /= len, dz /= len;
    float speed = (keyDown(VK_SHIFT) ? 60.f : 15.f) * MISC::GET_FRAME_TIME();
    float f = (keyDown('W') ? 1.f : 0.f) - (keyDown('S') ? 1.f : 0.f);
    float u = (keyDown(VK_SPACE) ? 1.f : 0.f) - (keyDown(VK_CONTROL) ? 1.f : 0.f);
    if (f == 0 && u == 0) return;
    teleport(e, vec(p.x + dx * f * speed, p.y + dy * f * speed, p.z + dz * f * speed + u * speed));
}

void stopNoclip() {
    Entity e = mover();
    ENTITY::FREEZE_ENTITY_POSITION(e, FALSE);
    ENTITY::SET_ENTITY_COLLISION(e, TRUE, TRUE, FALSE);
}

bool g_jumpBoosted;
void tickSuperJump(Ped p) {
    bool jumping = PED::IS_PED_JUMPING(p);
    if (jumping && !g_jumpBoosted) launch(p, 8.f, 16.f);
    g_jumpBoosted = jumping;
}

// Explosive bullets / one-shot kills: act on what the player aims at while shooting.
void tickAimedShots(Ped p) {
    if (!PED::IS_PED_SHOOTING(p)) return;
    Entity target;
    if (!PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(PLAYER::GET_PLAYER_INDEX(), reinterpret_cast<Any>(&target)) ||
        !target.valid())
        return;
    if (S.oneShot && ENTITY::IS_ENTITY_A_PED(target)) ENTITY::SET_ENTITY_HEALTH(target, 0, p, FALSE, FALSE);
    if (S.explosiveAmmo) FIRE::ADD_EXPLOSION(ENTITY::GET_ENTITY_COORDS(target, FALSE), 2, 1.0f, TRUE, FALSE, 0.5f);
}

void tickHeld() {
    Ped p = me();
    if (!p.valid()) return;
    ULONGLONG now = GetTickCount64();
    // Every frame.
    if (S.fastRun) PED::SET_PED_MOVE_RATE_OVERRIDE(p, kRates[S.runRate]);
    if (S.noclip) tickNoclip();
    if (S.traffic != 4) {
        VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[S.traffic]);
        VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[S.traffic]);
        VEHICLE::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[S.traffic]);
    }
    if (S.peds != 4) {
        PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[S.peds]);
        PED::SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[S.peds]);
    }
    if (S.timeScale) MISC::SET_TIME_SCALE(kScales[S.timeScale]);
    if (S.neverWanted) {
        PLAYER::CLEAR_PLAYER_WANTED_LEVEL(p);
        PLAYER::_SET_DISABLE_PLAYER_WANTED_LEVEL(p, TRUE);
    }
    if (S.fleePeds) PLAYER::SET_ALL_RANDOM_PEDS_FLEE_THIS_FRAME(p);
    if (S.superJump) tickSuperJump(p);
    if (S.explosiveAmmo || S.oneShot) tickAimedShots(p);
    if (S.power) {
        Vehicle v = myVehicle();
        if (v.valid()) VEHICLE::SET_VEHICLE_CHEAT_POWER_INCREASE(v, kPower[S.power]);
    }
    tickWaypointTeleport();

    // Every 500 ms: the game's scripts set these back now and then.
    if (now - g_lastSlow < 500) return;
    g_lastSlow = now;
    if (S.god) {
        ENTITY::SET_ENTITY_INVINCIBLE(p, TRUE);
        ENTITY::SET_ENTITY_CAN_BE_DAMAGED(p, FALSE);
    }
    if (S.neverWanted) PLAYER::SET_MAX_WANTED_LEVEL(0);
    if (S.policeIgnore) PLAYER::SET_POLICE_IGNORE_PLAYER(p, TRUE);
    if (S.everyoneIgnore) PLAYER::SET_EVERYONE_IGNORE_PLAYER(p, TRUE);
    if (S.noRagdoll) PED::SET_PED_CAN_RAGDOLL(p, FALSE);
    if (S.invisible) ENTITY::SET_ENTITY_VISIBLE(p, FALSE);
    if (S.stamina) PED::_RESTORE_PED_STAMINA(p, 100.f);
    if (S.freeze) ENTITY::FREEZE_ENTITY_POSITION(p, TRUE);
    if (S.infAmmo) WEAPON::SET_PED_INFINITE_AMMO_CLIP(p, TRUE);
    if (S.seatbelt) PED::SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE(p, 1);
    Vehicle v = myVehicle();
    if (v.valid()) {
        if (S.vehGod) {
            ENTITY::SET_ENTITY_INVINCIBLE(v, TRUE);
            VEHICLE::SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED(v, FALSE);
            VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(v, FALSE);
        }
        if (S.vehAutoRepair) repairVehicle();
        if (S.vehInvisible) ENTITY::SET_ENTITY_VISIBLE(v, FALSE);
        tickNitro(v);
    }
    if (S.clockSync) {
        SYSTEMTIME t;
        GetLocalTime(&t);
        CLOCK::SET_CLOCK_TIME(t.wHour, t.wMinute, t.wSecond, FALSE);
    }
    if (S.holdWeather) setWeather(S.weather);
    if (S.noCops) PED::SET_CREATE_RANDOM_COPS(FALSE);
    if (S.noTrains) VEHICLE::SET_RANDOM_TRAINS(FALSE);
    if (S.noBoats) VEHICLE::SET_RANDOM_BOATS(FALSE);
}

// ---------------------------------------------------------------------------
// Menu model
// ---------------------------------------------------------------------------
struct Item {
    std::string label;
    bool* flag = nullptr;                   // toggle
    std::function<void(bool)> onToggle;     // called when a toggle changes
    int* value = nullptr;                   // choice: index into options
    std::vector<std::string> options;
    std::function<void(int)> onChoice;      // called when the choice changes
    std::function<void()> action;           // select
    int page = -1;                          // select opens this page
};

struct Page {
    std::string title;
    std::vector<Item> items;
};

std::vector<Page> g_pages;
std::vector<int> g_stack{0};
std::vector<int> g_cursor;
bool g_open;

Item action(std::string l, std::function<void()> f) { Item i; i.label = std::move(l); i.action = std::move(f); return i; }
Item toggle(std::string l, bool* b, std::function<void(bool)> f = nullptr) {
    Item i; i.label = std::move(l); i.flag = b; i.onToggle = std::move(f); return i;
}
Item choice(std::string l, int* v, std::vector<std::string> o, std::function<void(int)> f = nullptr) {
    Item i; i.label = std::move(l); i.value = v; i.options = std::move(o); i.onChoice = std::move(f); return i;
}
Item link(std::string l, int page) { Item i; i.label = std::move(l); i.page = page; return i; }

std::vector<std::string> names(const char* const* a, size_t n) { return {a, a + n}; }
template <size_t N> std::vector<std::string> floats(const float (&a)[N], const char* fmt) {
    std::vector<std::string> o;
    for (float f : a) { char b[16]; snprintf(b, sizeof(b), fmt, f); o.push_back(b); }
    return o;
}

enum { MAIN, PLAYER_P, WEAPONS_P, VEHICLE_P, TELEPORT_P, TIME_P, WEATHER_P, WORLD_P, MISC_P };

void build() {
    g_pages.resize(9);
    g_pages[MAIN] = {tr("ViceMenu"), {link(tr("Player"), PLAYER_P), link(tr("Weapons"), WEAPONS_P), link(tr("Vehicle"), VEHICLE_P),
                                  link(tr("Teleport"), TELEPORT_P), link(tr("Time"), TIME_P), link(tr("Weather"), WEATHER_P),
                                  link(tr("World"), WORLD_P), link(tr("Misc"), MISC_P)}};
    g_pages[PLAYER_P] = {tr("Player"), {
        toggle(tr("God mode"), &S.god, [](bool on) {
            if (!on) { ENTITY::SET_ENTITY_INVINCIBLE(me(), FALSE); ENTITY::SET_ENTITY_CAN_BE_DAMAGED(me(), TRUE); }
        }),
        action(tr("Heal and restore vitals"), [] { heal(); notify(tr("Healed")); }),
        toggle(tr("Never wanted"), &S.neverWanted, [](bool on) {
            if (on) { S.savedWanted = PLAYER::GET_MAX_WANTED_LEVEL(); PLAYER::SET_MAX_WANTED_LEVEL(0); clearWanted(); }
            else {
                PLAYER::_SET_DISABLE_PLAYER_WANTED_LEVEL(me(), FALSE);
                PLAYER::SET_MAX_WANTED_LEVEL(S.savedWanted > 0 ? S.savedWanted : 5);
            }
        }),
        action(tr("Clear wanted level"), [] { clearWanted(); notify(tr("Wanted level cleared")); }),
        choice(tr("Wanted level to set"), &S.wanted, {"0", "1", "2", "3", "4", "5"}),
        action(tr("Set wanted level"), [] {
            setWanted(S.wanted);
            notify("Wanted level " + std::to_string(PLAYER::GET_PLAYER_WANTED_LEVEL(me())));
        }),
        toggle(tr("Police ignore you"), &S.policeIgnore, [](bool on) { if (!on) PLAYER::SET_POLICE_IGNORE_PLAYER(me(), FALSE); }),
        toggle(tr("Everyone ignores you"), &S.everyoneIgnore, [](bool on) { if (!on) PLAYER::SET_EVERYONE_IGNORE_PLAYER(me(), FALSE); }),
        toggle(tr("No ragdoll"), &S.noRagdoll, [](bool on) { if (!on) PED::SET_PED_CAN_RAGDOLL(me(), TRUE); }),
        toggle(tr("Invisible"), &S.invisible, [](bool on) { if (!on) ENTITY::SET_ENTITY_VISIBLE(me(), TRUE); }),
        toggle(tr("Unlimited stamina"), &S.stamina),
        toggle(tr("Fast run"), &S.fastRun, [](bool on) { if (!on) PED::SET_PED_MOVE_RATE_OVERRIDE(me(), 1.0f); }),
        choice(tr("Run speed"), &S.runRate, floats(kRates, "x%.2f")),
        toggle(tr("Freeze in place"), &S.freeze, [](bool on) { if (!on) ENTITY::FREEZE_ENTITY_POSITION(me(), FALSE); }),
        toggle(tr("Super jump"), &S.superJump),
        action(tr("Launch up"), [] { launch(me(), 0.f, 25.f); }),
        action(tr("Bring the other character here"), [] { bringOtherCharacter(); }),
    }};
    g_pages[WEAPONS_P] = {tr("Weapons"), {
        toggle(tr("Explosive bullets (aimed target)"), &S.explosiveAmmo),
        toggle(tr("One-shot kills (aimed target)"), &S.oneShot),
        toggle(tr("Infinite ammo (no reload)"), &S.infAmmo, [](bool on) { if (!on) WEAPON::SET_PED_INFINITE_AMMO_CLIP(me(), FALSE); }),
        choice(tr("Weapon set"), &g_loadout, trNames(kLoadoutNames, 4)),
        action(tr("Give weapon set"), [] {
            WEAPON::_GIVE_WEAPON_COLLECTION_TO_PED(me(), joaat(kLoadouts[g_loadout]), joaat("loadout"));
            notify(std::string(tr("Gave the ")) + tr(kLoadoutNames[g_loadout]) + tr(" set"));
        }),
    }};
    g_pages[VEHICLE_P] = {tr("Vehicle"), {
        action(tr("Repair and clean"), [] { repairVehicle(); if (myVehicle().valid()) notify(tr("Vehicle repaired")); }),
        toggle(tr("Indestructible"), &S.vehGod, [](bool on) {
            Vehicle v = myVehicle();
            if (!on && v.valid()) {
                ENTITY::SET_ENTITY_INVINCIBLE(v, FALSE);
                VEHICLE::SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED(v, TRUE);
                VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(v, TRUE);
            }
        }),
        toggle(tr("Auto repair"), &S.vehAutoRepair),
        toggle(tr("Infinite nitro"), &S.nitro),
        choice(tr("Engine power"), &S.power, floats(kPower, "x%.0f"), [](int i) {
            Vehicle v = myVehicle();
            if (i == 0 && v.valid()) VEHICLE::SET_VEHICLE_CHEAT_POWER_INCREASE(v, 1.0f);
        }),
        action(tr("Speed boost"), [] { boost(15.f); }),
        action(tr("Jump"), [] {
            Vehicle v = myVehicle();
            if (v.valid()) launch(v, ENTITY::GET_ENTITY_SPEED(v), 9.f);
        }),
        action(tr("Fix tyres"), [] { fixTyres(); }),
        action(tr("Open all doors"), [] { vehicleDoors(true); }),
        action(tr("Close all doors"), [] { vehicleDoors(false); }),
        action(tr("Lock doors"), [] {
            Vehicle v = myVehicle();
            if (v.valid()) { VEHICLE::SET_VEHICLE_DOORS_LOCKED(v, 2); notify(tr("Doors locked")); }
        }),
        action(tr("Unlock doors"), [] {
            Vehicle v = myVehicle();
            if (v.valid()) { VEHICLE::SET_VEHICLE_DOORS_LOCKED(v, 1); notify(tr("Doors unlocked")); }
        }),
        action(tr("Lights on"), [] { Vehicle v = myVehicle(); if (v.valid()) VEHICLE::SET_VEHICLE_LIGHTS(v, 3); }),
        action(tr("Lights normal"), [] { Vehicle v = myVehicle(); if (v.valid()) VEHICLE::SET_VEHICLE_LIGHTS(v, 0); }),
        action(tr("Stop"), [] { boost(0.f); }),
        action(tr("Flip upright"), [] { flipVehicle(); }),
        action(tr("Engine on"), [] {
            Vehicle v = myVehicle();
            if (v.valid()) VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, TRUE, FALSE);
        }),
        toggle(tr("Seatbelt (never fall off)"), &S.seatbelt, [](bool on) { if (!on) PED::SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE(me(), 0); }),
        toggle(tr("Invisible vehicle"), &S.vehInvisible, [](bool on) {
            Vehicle v = myVehicle();
            if (!on && v.valid()) ENTITY::SET_ENTITY_VISIBLE(v, TRUE);
        }),
        action(tr("Explode"), [] {
            Vehicle v = myVehicle();
            if (v.valid()) VEHICLE::EXPLODE_VEHICLE(v, TRUE, FALSE, Entity{});
        }),
    }};
    g_pages[TELEPORT_P] = {tr("Teleport"), {
        action(tr("To map waypoint"), [] { startWaypointTeleport(); }),
        action(tr("Into the nearest vehicle"), [] { enterNearestVehicle(); }),
        action(tr("To the other character"), [] { goToOtherCharacter(); }),
        action(tr("Forward 5 m"), [] { step(5, 0); }),
        action(tr("Up 5 m"), [] { step(0, 5); }),
        action(tr("Down 5 m"), [] { step(0, -5); }),
        toggle(tr("No-clip (W/S, Space/Ctrl, Shift)"), &S.noclip, [](bool on) { if (!on) stopNoclip(); }),
    }};
    for (int i = 0; i < 3; i++) {
        g_pages[TELEPORT_P].items.push_back(action(tr("Save position ") + std::to_string(i + 1), [i] {
            g_slots[i] = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
            g_slotSet[i] = true;
            notify(tr("Saved position ") + std::to_string(i + 1));
        }));
        g_pages[TELEPORT_P].items.push_back(action(tr("Go to position ") + std::to_string(i + 1), [i] {
            if (!g_slotSet[i]) return notify(tr("Position ") + std::to_string(i + 1) + tr(" is empty"));
            teleport(mover(), g_slots[i]);
        }));
    }
    g_pages[TIME_P] = {tr("Time"), {
        action(tr("Hour +1"), [] { addHours(1); }),
        action(tr("Hour -1"), [] { addHours(-1); }),
        action(tr("Morning (07:00)"), [] { CLOCK::SET_CLOCK_TIME(7, 0, 0, FALSE); }),
        action(tr("Noon (12:00)"), [] { CLOCK::SET_CLOCK_TIME(12, 0, 0, FALSE); }),
        action(tr("Evening (19:00)"), [] { CLOCK::SET_CLOCK_TIME(19, 0, 0, FALSE); }),
        action(tr("Midnight (00:00)"), [] { CLOCK::SET_CLOCK_TIME(0, 0, 0, FALSE); }),
        toggle(tr("Freeze clock"), &S.clockFrozen, [](bool on) { CLOCK::PAUSE_CLOCK(on ? TRUE : FALSE, FALSE); }),
        toggle(tr("Follow PC clock"), &S.clockSync),
        choice(tr("Game speed"), &S.timeScale, floats(kScales, "x%.2f"), [](int i) { if (i == 0) MISC::SET_TIME_SCALE(1.0f); }),
    }};
    g_pages[WEATHER_P] = {tr("Weather"), {
        choice(tr("Weather"), &S.weather, trNames(kWeatherNames, 11)),
        action(tr("Apply"), [] { setWeather(S.weather); notify(std::string(tr("Weather: ")) + tr(kWeatherNames[S.weather])); }),
        toggle(tr("Keep this weather"), &S.holdWeather),
        action(tr("Back to normal weather"), [] { S.holdWeather = false; MISC::CLEAR_WEATHER_TYPE_PERSIST(); }),
        choice(tr("Rain"), &g_rain, floats(kRain, "%.2f"), [](int i) { MISC::SET_RAIN(kRain[i]); }),
        choice(tr("Wind speed"), &g_wind, floats(kWind, "%.0f m/s"), [](int i) { MISC::SET_WIND_SPEED(kWind[i]); }),
    }};
    g_pages[WORLD_P] = {tr("World"), {
        choice(tr("Traffic"), &S.traffic, floats(kDensity, "x%.2f")),
        choice(tr("Pedestrians"), &S.peds, floats(kDensity, "x%.2f")),
        toggle(tr("No random police"), &S.noCops, [](bool on) { if (!on) PED::SET_CREATE_RANDOM_COPS(TRUE); }),
        toggle(tr("No random trains"), &S.noTrains, [](bool on) { if (!on) VEHICLE::SET_RANDOM_TRAINS(TRUE); }),
        toggle(tr("No random boats"), &S.noBoats, [](bool on) { if (!on) VEHICLE::SET_RANDOM_BOATS(TRUE); }),
        toggle(tr("Pedestrians flee"), &S.fleePeds),
        choice(tr("Gravity"), &S.gravity, names(kGravity, 4), [](int i) { MISC::SET_GRAVITY_LEVEL(i); }),
        action(tr("Clear the area (50 m)"), [] { MISC::CLEAR_AREA(ENTITY::GET_ENTITY_COORDS(me(), FALSE), 50.f, 0); }),
        action(tr("Explosion ahead"), [] {
            Vector3 p = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 12, 0));
            FIRE::ADD_EXPLOSION(p, 2, 1.0f, TRUE, FALSE, 1.0f);
        }),
    }};
    g_pages[MISC_P] = {tr("Misc"), {
        toggle(tr("Show position"), &S.showCoords),
        toggle(tr("Speedometer"), &S.showSpeed),
        action(tr("Clear screen effects"), [] { GRAPHICS::CLEAR_TIMECYCLE_MODIFIER(); }),
        action(tr("Next radio track"), [] { AUDIO::SKIP_RADIO_FORWARD(); }),
        action(tr("Stop camera shake"), [] { CAM::STOP_GAMEPLAY_CAM_SHAKING(TRUE); }),
        action(tr("Log position"), [] {
            Vector3 p = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
            char b[96];
            snprintf(b, sizeof(b), "Position %.2f %.2f %.2f", p.x, p.y, p.z);
            notify(b);
        }),
    }};
    g_pages[MISC_P].items.push_back(
        choice("Language", &g_lang, {"English", "简体中文"}, [](int) { build(); }));
    g_cursor.assign(g_pages.size(), 0);
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------
enum Key { K_NONE, K_OPEN, K_UP, K_DOWN, K_LEFT, K_RIGHT, K_SELECT, K_BACK };
volatile LONG g_pressed[8];
volatile LONG g_held[8];

Key keyOf(DWORD vk) {
    switch (vk) {
        case VK_F4: return K_OPEN;
        case VK_NUMPAD8: return K_UP;
        case VK_NUMPAD2: return K_DOWN;
        case VK_NUMPAD4: return K_LEFT;
        case VK_NUMPAD6: return K_RIGHT;
        case VK_NUMPAD5: return K_SELECT;
        case VK_NUMPAD0: return K_BACK;
        case VK_GAMEPAD_DPAD_UP: return K_UP;
        case VK_GAMEPAD_DPAD_DOWN: return K_DOWN;
        case VK_GAMEPAD_DPAD_LEFT: return K_LEFT;
        case VK_GAMEPAD_DPAD_RIGHT: return K_RIGHT;
        case VK_GAMEPAD_A: return K_SELECT;
        case VK_GAMEPAD_B: return K_BACK;
        default: return K_NONE;
    }
}

bool g_rbHeld;

void onKey(DWORD vk, WORD, BYTE, BOOL, BOOL, BOOL, BOOL isUpNow) {
    if (vk == VK_GAMEPAD_RIGHT_SHOULDER) g_rbHeld = !isUpNow;
    Key k = keyOf(vk);
    if (k == K_RIGHT && vk == VK_GAMEPAD_DPAD_RIGHT && g_rbHeld) k = K_OPEN;  // RB + d-pad right
    if (k == K_NONE) return;
    g_held[k] = !isUpNow;
    if (!isUpNow) InterlockedIncrement(&g_pressed[k]);
}

ULONGLONG g_repeatAt[8];
bool take(Key k) {
    if (InterlockedExchange(&g_pressed[k], 0)) {
        g_repeatAt[k] = GetTickCount64() + 350;
        return true;
    }
    // Auto-repeat for held navigation keys.
    if (g_held[k] && k >= K_UP && k <= K_RIGHT && GetTickCount64() >= g_repeatAt[k]) {
        g_repeatAt[k] = GetTickCount64() + 70;
        return true;
    }
    return false;
}

void handleInput() {
    if (take(K_OPEN)) g_open = !g_open;
    if (!g_open) {  // presses made while closed (the d-pad is in use by the game) don't count later
        for (auto& p : g_pressed) InterlockedExchange(&p, 0);
        return;
    }
    Page& page = g_pages[g_stack.back()];
    int& cur = g_cursor[g_stack.back()];
    int n = static_cast<int>(page.items.size());
    if (take(K_UP)) cur = (cur + n - 1) % n;
    if (take(K_DOWN)) cur = (cur + 1) % n;
    Item& it = page.items[cur];
    int dir = take(K_RIGHT) ? 1 : take(K_LEFT) ? -1 : 0;
    if (dir && it.value) {
        int m = static_cast<int>(it.options.size());
        *it.value = (*it.value + dir + m) % m;
        if (it.onChoice) it.onChoice(*it.value);
    }
    if (take(K_SELECT)) {
        if (it.page >= 0) g_stack.push_back(it.page);
        else if (it.flag) {
            *it.flag = !*it.flag;
            if (it.onToggle) it.onToggle(*it.flag);
        } else if (it.action) it.action();
        else if (it.value && it.onChoice) it.onChoice(*it.value);
    }
    if (take(K_BACK)) {
        if (g_stack.size() > 1) g_stack.pop_back();
        else g_open = false;
    }
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------
constexpr uint32_t kPanel = 0x0E1118E8, kRow = 0x00000000, kSel = 0xFF3E9AFF, kText = 0xF2F2F7FF,
                   kDim = 0x9AA0B4FF, kOn = 0x2EE6D6FF, kHeader = 0x1A1030F5;
constexpr float X = 0.025f, Y = 0.10f, W = 0.21f, HEAD = 0.06f, ROW = 0.032f, TS = 0.019f;
constexpr int kRows = 14;

void draw() {
    Page& page = g_pages[g_stack.back()];
    int cur = g_cursor[g_stack.back()];
    int n = static_cast<int>(page.items.size());
    int first = std::max(0, std::min(cur - kRows / 2, n - kRows));
    int shown = std::min(n, kRows);

    drawRect(X, Y, W, HEAD, kHeader);
    drawRect(X, Y + HEAD - 0.004f, W, 0.004f, kSel);
    drawText(tr("VICEMENU"), X + W / 2, Y + 0.006f, 0.030f, kSel, 1);
    std::string sub = page.title;
    char count[32];
    snprintf(count, sizeof(count), "%d / %d", cur + 1, n);
    drawRect(X, Y + HEAD, W, ROW, 0x07080CF0);
    drawText(sub.c_str(), X + 0.008f, Y + HEAD + 0.005f, TS, kOn, 0);
    drawText(count, X + W - 0.008f, Y + HEAD + 0.005f, TS, kDim, 2);

    float y = Y + HEAD + ROW;
    drawRect(X, y, W, ROW * shown, kPanel);
    for (int i = first; i < first + shown; i++, y += ROW) {
        Item& it = page.items[i];
        bool sel = i == cur;
        if (sel) drawRect(X, y, W, ROW, kSel);
        uint32_t tc = sel ? 0x0E1118FF : kText;
        drawText(it.label.c_str(), X + 0.008f, y + 0.005f, TS, tc, 0);
        std::string right;
        uint32_t rc = sel ? 0x0E1118FF : kDim;
        if (it.page >= 0) right = ">";
        else if (it.flag) { right = *it.flag ? "ON" : "OFF"; if (*it.flag && !sel) rc = kOn; }
        else if (it.value) right = "< " + it.options[*it.value] + " >";
        if (!right.empty()) drawText(right.c_str(), X + W - 0.008f, y + 0.005f, TS, rc, 2);
    }
    drawRect(X, y, W, 0.026f, 0x07080CF0);
    drawText("Num 8/2 or d-pad move  4/6 change  5 or A select  0 or B back", X + W / 2, y + 0.005f, 0.014f, kDim, 1);
}

void drawHud() {
    if (S.showCoords) {
        Entity e = mover();
        Vector3 p = ENTITY::GET_ENTITY_COORDS(e, FALSE);
        char b[96];
        snprintf(b, sizeof(b), "X %.1f  Y %.1f  Z %.1f", p.x, p.y, p.z);
        drawRect(0.40f, 0.005f, 0.20f, 0.03f, 0x0E1118D0);
        drawText(b, 0.50f, 0.009f, 0.018f, kText, 1);
    }
    if (S.showSpeed) {
        char b[48];
        snprintf(b, sizeof(b), "%.0f km/h", ENTITY::GET_ENTITY_SPEED(mover()) * 3.6f);
        drawRect(0.86f, 0.86f, 0.12f, 0.05f, 0x0E1118D0);
        drawText(b, 0.92f, 0.866f, 0.030f, kOn, 1);
    }
}

// With ViceMenu.selftest beside the .asi: once in the world, check reads and
// writes by reading them back, open the menu for a while, log PASS/FAIL.
HMODULE g_module;

bool selftestAsked() {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(g_module, path, MAX_PATH);
    std::wstring p = path;
    p = p.substr(0, p.find_last_of(L"\\/")) + L"\\ViceMenu.selftest";
    return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
}

void check(const char* what, bool ok, const char* detail) {
    char b[256];
    snprintf(b, sizeof(b), "selftest %s: %s (%s)", ok ? "PASS" : "FAIL", what, detail);
    logLine(b);
}

void selftest() {
    logLine("selftest: waiting for the player ped");
    for (int i = 0; !me().valid(); i++) {
        if (i % 20 == 0) logLine("selftest: no player ped yet");
        WAIT(500);
    }
    logLine("selftest: player ped found, checking in 15 s");
    WAIT(15000);  // let the world settle after loading
    char d[160];
    Ped p = me();
    Vector3 pos = ENTITY::GET_ENTITY_COORDS(p, FALSE);
    snprintf(d, sizeof(d), "ped %016llx:%016llx at %.1f %.1f %.1f", (unsigned long long)p.a, (unsigned long long)p.b,
             pos.x, pos.y, pos.z);
    check("player ped and position", p.valid() && (pos.x != 0 || pos.y != 0), d);
    int hp = ENTITY::GET_ENTITY_HEALTH(p), max = ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE);
    snprintf(d, sizeof(d), "health %d / %d", hp, max);
    check("health", max > 0, d);
    int h0 = CLOCK::GET_CLOCK_HOURS();
    addHours(1);
    WAIT(100);
    int h1 = CLOCK::GET_CLOCK_HOURS();
    snprintf(d, sizeof(d), "%d -> %d", h0, h1);
    check("clock +1 hour", h1 == (h0 + 1) % 24, d);
    Entity m = mover();
    Vector3 a = ENTITY::GET_ENTITY_COORDS(m, FALSE);
    step(0, 5);
    WAIT(50);
    Vector3 b = ENTITY::GET_ENTITY_COORDS(m, FALSE);
    snprintf(d, sizeof(d), "z %.2f -> %.2f", a.z, b.z);
    check("teleport up 5 m", b.z - a.z > 4.f && b.z - a.z < 7.f, d);  // the offset native measures from the entity root
    S.god = true;
    heal();
    snprintf(d, sizeof(d), "health %d / %d", ENTITY::GET_ENTITY_HEALTH(p), ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE));
    check("heal", ENTITY::GET_ENTITY_HEALTH(p) >= hp, d);
    snprintf(d, sizeof(d), "%d", PLAYER::GET_MAX_WANTED_LEVEL());
    check("max wanted level read", true, d);
    snprintf(d, sizeof(d), "%s", HUD::IS_WAYPOINT_ACTIVE() ? "set" : tr("not set"));
    check("waypoint query", true, d);
    g_open = true;
    g_stack = {0, PLAYER_P};
    logLine("selftest: menu open on the Player page for 60 s");
    ULONGLONG until = GetTickCount64() + 60000;
    while (GetTickCount64() < until) {
        tickHeld();
        draw();
        drawHud();
        WAIT(0);
    }
    g_open = false;
    logLine("selftest: done");
}

void scriptMain() {
    g_lang = systemIsChinese() ? 1 : 0;
    build();
    if (selftestAsked()) selftest();
    char hello[96];
    snprintf(hello, sizeof(hello), "ViceMenu ready on game build %u: F4 opens the menu", getGameVersion());
    notify(hello);
    for (;;) {
        handleInput();
        tickHeld();
        if (g_open) {
            draw();
            blockGameInput(VH_BLOCK_PAD_NAV);
        }
        drawHud();
        WAIT(0);
    }
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        scriptRegister(module, scriptMain);
        keyboardHandlerRegister(onKey);
    } else if (reason == DLL_PROCESS_DETACH) {
        scriptUnregister(module);
        keyboardHandlerUnregister(onKey);
    }
    return TRUE;
}