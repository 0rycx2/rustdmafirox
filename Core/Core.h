#define NOMINMAX  
#include <WinNls.h>
#include "corecrt_math.h"
#include <unordered_map>
#include <algorithm> 
#include <thread>
#include <chrono>
#include <map>
#include <string>
#include <mutex>
#include <atomic>
#include "math.h"

#define M_PI 3.14159265358979323846f
#define M_RADPI	57.295779513082f
#define M_PI_F ((float)(M_PI))
#define RAD2DEG(x) ((float)(x) * (float)(180.f / M_PI_F))

bool Valid(const uint64_t adress)
{
    if (adress <= 0x400000 || adress == 0xCCCCCCCCCCCCCCCC || reinterpret_cast<void*>(adress) == nullptr || adress >
        0x7FFFFFFFFFFFFFFF) {
        return false;
    }
    return true;
}


//void AimAtTarget(Vector2 targetScreenPos, float smoothFactor) {
//    POINT cursorPos;
//    GetCursorPos(&cursorPos);
//    int deltaX = static_cast<int>((targetScreenPos.x - Backend::width / 2) * smoothFactor);
//    int deltaY = static_cast<int>((targetScreenPos.y - Backend::height / 2) * smoothFactor);
//    move_mouse(deltaX, deltaY);
//}

struct Data {
    BasePlayer* LocalPlayer = nullptr;
};

extern std::unique_ptr<Data> data;
std::unique_ptr<Data> data = std::make_unique<Data>();

struct ESP {

    struct PlayerList {
        std::uint64_t Address()
        {
            return (std::uint64_t)(this);
        }

        BasePlayer* ptr;
        Vector3 position;
        BasePlayer::bounds_t bounds;
        std::string name;

    };

    struct ESPData {
        std::string gamebuff = "";
        BasePlayer* player;
        BaseNetworkable* entity;
        BaseNetworkable* entity_object;
    };

    // Cached player data for performance
    struct CachedPlayerData {
        Vector3 rootPos;
        Vector3 headPos;
        Vector2 headScreenPos;
        BasePlayer::bounds_t bounds;
        float distance;
        bool isValid;
        bool isOnScreen;
        uint32_t flags;
        std::string displayName;
        bool isScientist;
        std::chrono::steady_clock::time_point lastUpdate;
    };

    PlayerList m_player;
    std::vector<PlayerList> player_temp;
    std::vector<PlayerList> player_list;
    std::vector<ESPData> data_temp;
    std::vector<ESPData> data_list;
    
    // Thread-safe access
    std::mutex player_list_mutex;
    std::unordered_map<BasePlayer*, CachedPlayerData> cached_data;
    std::chrono::steady_clock::time_point last_cache_clear;
    
    // Cache settings - optimized for responsive ESP without killing FPS
    static constexpr int CACHE_TTL_MS = 8; // Cache valid for 8ms (~120fps update rate) - responsive but not too aggressive
    static constexpr int MAX_CACHE_SIZE = 300; // Increased cache size for more players
};

auto esp = std::make_unique<ESP>();

namespace RenderLoop {
    ImDrawList* DrawList;
    float FontSize = 12.f;
    
    // Prediction velocity smoothing
    static std::unordered_map<BasePlayer*, Vector3> lastVelocities;
    static std::unordered_map<BasePlayer*, std::chrono::steady_clock::time_point> lastVelocityUpdate;
    
    // Freecam state variables
    static bool freeCamActive = false;
    static uintptr_t cameraTransformCache = 0;
    static uintptr_t originalIndices = 0;
    static bool indicesSaved = false;
    static Vector3 freeCamPosition = Vector3(0, 0, 0);
    static Vector3 originalCamPos = Vector3(0, 0, 0);
    static float freeCamPitch = 0.0f;
    static float freeCamYaw = 0.0f;
    
    // Frame rate limiting - disabled for smoother ESP (let DirectX handle it)
    static std::chrono::steady_clock::time_point last_frame_time;
    static constexpr int TARGET_FPS = 240; // Increased for smoother feel
    static constexpr double FRAME_TIME_MS = 1000.0 / TARGET_FPS;
    
    // Cache helper functions
    inline bool IsCacheValid(const ESP::CachedPlayerData& cached, const std::chrono::steady_clock::time_point& now) {
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - cached.lastUpdate).count();
        return elapsed < ESP::CACHE_TTL_MS && cached.isValid;
    }
    
    inline void LimitFrameRate() {
        // Disabled frame limiting for smoother ESP - let DirectX/VSync handle it
        // auto now = std::chrono::steady_clock::now();
        // auto elapsed = std::chrono::duration<double, std::milli>(now - last_frame_time).count();
        // if (elapsed < FRAME_TIME_MS) {
        //     std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<int>(FRAME_TIME_MS - elapsed)));
        // }
        // last_frame_time = std::chrono::steady_clock::now();
    }
    
    // Fix bone flicker by disabling SpineIK
    inline void ReduceBoneFlicker(BasePlayer* player) {
        if (!player) return;
        try {
            auto playerModel = tRead<uintptr_t>(player->Address() + O::BasePlayer::PlayerModel);
            if (!playerModel) return;
            
            // Set InGesture to true to stop SpineIK which causes bone flickering
            tWrite<bool>(playerModel + O::PlayerModel::InGesture, true);
            
            // Get CurrentGestureConfig and set PlayerModelLayer to 0
            auto gestureConfig = tRead<uintptr_t>(playerModel + O::PlayerModel::CurrentGestureConfig);
            if (gestureConfig) {
                tWrite<int>(gestureConfig + O::GestureConfig::PlayerModelLayer, 0);
            }
        } catch (...) {
            // Silently fail if offsets are invalid
        }
    }
    
    // External FOV Changer
    inline void FovChanger(float fov) {
        if (!game->GameAssembly) return;
        try {
            uint64_t camManager = tRead<uint64_t>(game->GameAssembly + O::ConVarGraphics_Typeinfo);
            if (!camManager) return;
            
            uint64_t otherCam = tRead<uint64_t>(camManager + 0xB8);
            if (!otherCam) return;
            
            tWrite<float>(otherCam + 0x18, fov);
        } catch (...) {
            // Silently fail if offsets are invalid
        }
    }
    
    // Culling ESP - enables seeing through walls
    inline void EnableCullingESP(bool enable) {
        if (!game->GameAssembly) return;
        try {
            uint64_t occlusionCulling = tRead<uint64_t>(game->GameAssembly + O::OcclusionCulling_Typeinfo);
            if (!occlusionCulling) return;
            
            uint64_t otherCulling = tRead<uint64_t>(occlusionCulling + 0xB8);
            if (!otherCulling) return;
            
            uintptr_t singletonPointer = tRead<uintptr_t>(otherCulling + 0x70); // private static OcclusionCulling instance;
            if (!singletonPointer) return;
            
            uintptr_t debugSettings = tRead<uintptr_t>(singletonPointer + 0x1A0); // public OcclusionCulling.DebugSettings debugSettings;
            if (!debugSettings) return;
            
            if (enable) {
                const int on = 1;
                tWrite<int>(otherCulling + 0x84, on); // private static OcclusionCulling.DebugFilter _debugShow;
                
                int layerFilter = 131072; // Filter for player layer
                tWrite<int>(debugSettings + 0x20, layerFilter); // public int layer;
            } else {
                const int off = 0;
                tWrite<int>(otherCulling + 0x84, off);
            }
        } catch (...) {
            // Silently fail if offsets are invalid
        }
    }
    
    // Toggle Freecam on/off (ToQuatFreecam is already defined in classes.h)
    inline void ToggleFreeCamera() {
        static bool keyWasPressed = false;
        bool keyPressed = (GetAsyncKeyState(var::esp::exploits::freecam_toggle_key) & 0x8000) != 0;
        
        if (keyPressed && !keyWasPressed) {
            freeCamActive = !freeCamActive;
            
            if (freeCamActive) {
                if (!game->GameAssembly) {
                    freeCamActive = false;
                    return;
                }
                
                uintptr_t camPtr = tRead<uintptr_t>(game->GameAssembly + O::MainCamera::MainCamera_TypeInfo);
                if (!Valid(camPtr)) {
                    freeCamActive = false;
                    return;
                }
                
                uintptr_t sf = tRead<uintptr_t>(camPtr + 0xB8);
                if (!Valid(sf)) {
                    freeCamActive = false;
                    return;
                }
                
                uintptr_t wc = tRead<uintptr_t>(sf + O::MainCamera::Camera);
                if (!Valid(wc)) {
                    freeCamActive = false;
                    return;
                }
                
                uintptr_t pf = tRead<uintptr_t>(wc + 0x10);
                if (!Valid(pf)) {
                    freeCamActive = false;
                    return;
                }
                
                uintptr_t cameraGameObject = tRead<uintptr_t>(pf + 0x30);
                if (!Valid(cameraGameObject)) {
                    freeCamActive = false;
                    return;
                }
                
                cameraTransformCache = tRead<uintptr_t>(cameraGameObject + 0x30);
                if (!Valid(cameraTransformCache)) {
                    freeCamActive = false;
                    return;
                }
                
                uintptr_t transformComponent = tRead<uintptr_t>(cameraTransformCache + 0x8);
                if (!Valid(transformComponent)) {
                    freeCamActive = false;
                    return;
                }
                
                uintptr_t visState = tRead<uintptr_t>(transformComponent + 0x38);
                if (!Valid(visState)) {
                    freeCamActive = false;
                    return;
                }
                
                originalCamPos = tRead<Vector3>(visState + 0x90);
                freeCamPosition = originalCamPos;
                
                Vector4 rotation = tRead<Vector4>(visState + 0xA0);
                if (rotation.IsValid()) {
                    Vector3 euler = QuatToEuler(rotation);
                    freeCamPitch = euler.x;
                    freeCamYaw = euler.y;
                } else {
                    freeCamPitch = 0.0f;
                    freeCamYaw = 0.0f;
                }
                
                if (!indicesSaved) {
                    originalIndices = tRead<uintptr_t>(visState + 0x10);
                    indicesSaved = true;
                }
                tWrite<uintptr_t>(visState + 0x10, 0xFFFFFFFFFFFFFFFF);
            } else {
                // Disable freecam - restore original indices
                if (Valid(cameraTransformCache)) {
                    uintptr_t transformComponent = tRead<uintptr_t>(cameraTransformCache + 0x8);
                    if (Valid(transformComponent)) {
                        uintptr_t visState = tRead<uintptr_t>(transformComponent + 0x38);
                        if (Valid(visState)) {
                            tWrite<uintptr_t>(visState + 0x10, originalIndices);
                        }
                    }
                }
            }
        }
        
        keyWasPressed = keyPressed;
    }
    
    // Update Freecam movement and rotation
    inline void UpdateFreeCamera() {
        if (!var::esp::exploits::freecam || !freeCamActive) return;
        
        if (!Valid(cameraTransformCache)) return;
        
        uintptr_t transformComponent = tRead<uintptr_t>(cameraTransformCache + 0x8);
        if (!Valid(transformComponent)) return;
        
        uintptr_t visState = tRead<uintptr_t>(transformComponent + 0x38);
        if (!Valid(visState)) return;
        
        static bool rawInit = false;
        if (!rawInit) {
            RAWINPUTDEVICE rid{ 0x01, 0x02, 0, nullptr };
            RegisterRawInputDevices(&rid, 1, sizeof(rid));
            rawInit = true;
        }
        
        static POINT old{};
        POINT now{};
        if (GetAsyncKeyState(VK_RBUTTON) & 0x8000) {
            GetCursorPos(&now);
            if (old.x | old.y) {
                float dx = float(now.x - old.x);
                float dy = float(now.y - old.y);
                
                freeCamYaw -= dx * var::esp::exploits::freecam_sensitivity * 0.25f;
                freeCamPitch -= dy * var::esp::exploits::freecam_sensitivity * 0.25f;
                freeCamPitch = std::clamp(freeCamPitch, -89.0f, 89.0f);
                
                while (freeCamYaw > 360.0f) freeCamYaw -= 360.0f;
                while (freeCamYaw < 0.0f)   freeCamYaw += 360.0f;
            }
            old = now;
        } else {
            old = {};
        }
        
        float speed = var::esp::exploits::freecam_speed * 0.016f;
        if (GetAsyncKeyState(VK_SHIFT) & 0x8000) speed *= 2.0f;
        
        Vector4 q = ToQuatFreecam(Vector3(freeCamPitch, freeCamYaw, 0.0f)); // Use freecam-specific quaternion conversion
        
        float x2 = q.x * 2.f, y2 = q.y * 2.f, z2 = q.z * 2.f;
        float xx = q.x * x2, yy = q.y * y2, zz = q.z * z2;
        float xy = q.x * y2, xz = q.x * z2, yz = q.y * z2;
        float wx = q.w * x2, wy = q.w * y2, wz = q.w * z2;
        
        Vector3 forward{ xz + wy, yz - wx, 1.f - (xx + yy) };
        Vector3 right{ 1.f - (yy + zz), xy + wz, xz - wy };
        Vector3 up{ xy - wz, 1.f - (xx + zz), yz + wx };
        
        if (GetAsyncKeyState('W') & 0x8000) freeCamPosition += forward * speed;
        if (GetAsyncKeyState('S') & 0x8000) freeCamPosition += forward * -speed;
        if (GetAsyncKeyState('A') & 0x8000) freeCamPosition += right * -speed;
        if (GetAsyncKeyState('D') & 0x8000) freeCamPosition += right * speed;
        if (GetAsyncKeyState(VK_SPACE) & 0x8000) freeCamPosition.y += speed;
        if (GetAsyncKeyState(VK_CONTROL) & 0x8000) freeCamPosition.y -= speed;
        
        tWrite<Vector4>(visState + 0xA0, q);
        
        // Write multiple times for stability (as per user's code)
        for (int i = 0; i < 50; ++i) {
            tWrite<Vector4>(visState + 0xA0, q);
        }
        tWrite<Vector3>(visState + 0x90, freeCamPosition);
    }
    
    // Adjustable Recoil - modifies punch entries to reduce recoil
    inline void AdjustableRecoil(BasePlayer* heldItem, float recoilPercent) {
        if (!heldItem || !Valid((uintptr_t)heldItem)) return;
        if (recoilPercent < 0.0f || recoilPercent > 100.0f) return;
        
        try {
            // Get _punches list
            uintptr_t punches_list_ptr = tRead<uintptr_t>((uintptr_t)heldItem + O::BaseProjectile::_punches);
            if (!Valid(punches_list_ptr)) return;
            
            // Read the dynamic_array structure (base, mem_id, sz, cap)
            struct punches_array_t { uint64_t base; uint64_t mem_id; uint64_t sz; uint64_t cap; };
            punches_array_t punches_list = tRead<punches_array_t>(punches_list_ptr);
            if (!Valid(punches_list.base) || punches_list.sz == 0) return;
            
            if (var::esp::exploits::use_punches_clear) {
                // Simple method: clear the punches list by setting size to 0
                // sz is at offset 0x10 in dynamic_array (after base and mem_id)
                tWrite<uint64_t>(punches_list_ptr + 0x10, 0);
            } else {
                // Method 1: Modify each punch entry's amount_added
                float new_value = recoilPercent / 100.0f;
                
                // Iterate through punch entries
                // Each punch entry is typically 0x18 bytes (need to verify offset for amount_added)
                // Common structure: PunchEntry { Vector3 direction; float amount_added; ... }
                // amount_added is usually at offset 0x10 or 0x14 in PunchEntry
                constexpr uintptr_t PUNCH_ENTRY_SIZE = 0x18; // Typical size
                constexpr uintptr_t AMOUNT_ADDED_OFFSET = 0x10; // Offset of amount_added in PunchEntry
                
                for (uint64_t idx = 0; idx < punches_list.sz; idx++) {
                    uintptr_t punch_entry = punches_list.base + (idx * PUNCH_ENTRY_SIZE);
                    if (!Valid(punch_entry)) continue;
                    
                    // Read current amount_added
                    float current_amount = tRead<float>(punch_entry + AMOUNT_ADDED_OFFSET);
                    if (current_amount == 0.0f) continue; // Skip if already 0
                    
                    // Modify amount_added
                    float new_amount = current_amount * new_value;
                    tWrite<float>(punch_entry + AMOUNT_ADDED_OFFSET, new_amount);
                }
            }
        } catch (...) {
            // Silently fail if offsets are invalid
        }
    }
    
    // Bright Night - makes night time brighter
    inline void BrightNight(bool enable) {
        if (!game->GameAssembly) return;
        try {
            // Chain to get TOD_Sky
            uintptr_t base = tRead<uintptr_t>(game->GameAssembly + O::Sky::TOD_Sky);
            if (!base) return;
            
            uintptr_t step1 = tRead<uintptr_t>(base + O::Sky::Step1);
            if (!step1) return;
            
            uintptr_t step2 = tRead<uintptr_t>(step1 + O::Sky::Step2);
            if (!step2) return;
            
            uintptr_t step3 = tRead<uintptr_t>(step2 + O::Sky::Step3);
            if (!step3) return;
            
            uintptr_t tod_sky_chain = tRead<uintptr_t>(step3 + O::Sky::Step4);
            if (!tod_sky_chain) return;
            
            if (enable) {
                uintptr_t night_params = tRead<uintptr_t>(tod_sky_chain + O::Sky::NightParameters);
                uintptr_t ambient_params = tRead<uintptr_t>(tod_sky_chain + O::Sky::AmbientParameters);
                
                if (night_params != 0) {
                    tWrite<float>(night_params + O::Sky::TOD_NightParameters::runtimeAmbientMultiplier, 13.0f);
                }
                
                if (ambient_params != 0) {
                    tWrite<float>(ambient_params + O::Sky::TOD_AmbientParameters::Saturation, 0.0f);
                }
            } else {
                // Reset to default values when disabled
                uintptr_t night_params = tRead<uintptr_t>(tod_sky_chain + O::Sky::NightParameters);
                uintptr_t ambient_params = tRead<uintptr_t>(tod_sky_chain + O::Sky::AmbientParameters);
                
                if (night_params != 0) {
                    tWrite<float>(night_params + O::Sky::TOD_NightParameters::runtimeAmbientMultiplier, 1.0f); // Default value
                }
                
                if (ambient_params != 0) {
                    tWrite<float>(ambient_params + O::Sky::TOD_AmbientParameters::Saturation, 1.0f); // Default value
                }
            }
        } catch (...) {
            // Silently fail if offsets are invalid
        }
    }

    void DrawTextWithOutline(ImDrawList* draw_list, const std::string& text, const ImVec2& pos, ImU32 text_color, ImU32 outline_color, float font_size) {
        float offset = 1.0f;
        for (int x = -1; x <= 1; x++) {
            for (int y = -1; y <= 1; y++) {
                if (x == 0 && y == 0) continue;
                draw_list->AddText(ImGui::GetIO().FontDefault, font_size, ImVec2(pos.x + x * offset, pos.y + y * offset), outline_color, text.c_str());
            }
        }
        draw_list->AddText(ImGui::GetIO().FontDefault, font_size, pos, text_color, text.c_str());
    }

    void DrawAnimalESP(Vector3 itemPos, const std::string& item_string, ImU32 text_color, ImU32 outline_color) {
        Vector2 item_pos;
        if (!Camera::GetMainCamera()->WorldToScreen(itemPos, item_pos)) return;

        ImVec2 im_item_pos(item_pos.x, item_pos.y);
        DrawTextWithOutline(DrawList, item_string, im_item_pos, text_color, outline_color, FontSize);
    }
    
    // Weapon Exploits from rust test 2
    // Get BaseProjectile from held item entity
    // In rust test 2: bp = Read<uintptr_t>(ent + O::heldEntity) where O::heldEntity = 0x98
    inline uintptr_t GetBaseProjectileFromItem(BasePlayer* heldItem) {
        if (!heldItem || !Valid((uintptr_t)heldItem)) return 0;
        try {
            // Try rust test 2 method: read BaseProjectile from item entity at offset 0x98
            uintptr_t bp = tRead<uintptr_t>((uintptr_t)heldItem + 0x98);
            if (bp && Valid(bp)) {
                // Verify it's valid by checking for recoil property
                uintptr_t testRecoil = tRead<uintptr_t>(bp + O::BaseProjectile::recoil);
                if (testRecoil && Valid(testRecoil)) return bp;
            }
            // Fallback: AdjustableRecoil uses heldItem directly, so try that
            return (uintptr_t)heldItem;
        } catch (...) {
            return 0;
        }
    }
    
    inline void RapidFire(BasePlayer* heldItem, float fireRate) {
        if (!heldItem || !Valid((uintptr_t)heldItem)) return;
        uintptr_t bp = GetBaseProjectileFromItem(heldItem);
        if (!bp) return;
        try {
            tWrite<float>(bp + O::WeaponExploits::fireRate, fireRate);
            tWrite<bool>(bp + O::WeaponExploits::automatic, true);
        } catch (...) {}
    }
    
    inline void InstantCompound(BasePlayer* heldItem) {
        if (!heldItem || !Valid((uintptr_t)heldItem)) return;
        try {
            std::string itemName = heldItem->get_short_name();
            if (itemName.find(oxorany("bow.compound")) == std::string::npos) return;
            
            uintptr_t bp = GetBaseProjectileFromItem(heldItem);
            if (!bp) return;
            tWrite<float>(bp + O::WeaponExploits::compoundStringHoldDurationMax, 0.0f);
            tWrite<float>(bp + O::WeaponExploits::compoundStringBonusDamage, 1000000.0f);
            tWrite<float>(bp + O::WeaponExploits::compoundMovementPenaltyRampUpTime, 1000000.0f);
        } catch (...) {}
    }
    
    inline void LongHit(BasePlayer* heldItem, float value) {
        if (!heldItem || !Valid((uintptr_t)heldItem)) return;
        uintptr_t bp = GetBaseProjectileFromItem(heldItem);
        if (!bp) return;
        try {
            tWrite<float>(bp + O::WeaponExploits::longHit, value);
        } catch (...) {}
    }
    
    inline void RunHit(BasePlayer* heldItem) {
        if (!heldItem || !Valid((uintptr_t)heldItem)) return;
        uintptr_t bp = GetBaseProjectileFromItem(heldItem);
        if (!bp) return;
        try {
            tWrite<int>(bp + O::WeaponExploits::runHit, 0);
        } catch (...) {}
    }
    
    inline void FatBullet(BasePlayer* heldItem) {
        if (!heldItem || !Valid((uintptr_t)heldItem)) return;
        uintptr_t bp = GetBaseProjectileFromItem(heldItem);
        if (!bp) return;
        try {
            uintptr_t projectilesList = tRead<uintptr_t>(bp + O::WeaponExploits::createdProjectiles);
            if (!projectilesList || !Valid(projectilesList)) return;
            projectilesList = tRead<uintptr_t>(projectilesList + 0x10);
            if (!projectilesList || !Valid(projectilesList)) return;
            
            for (int i = 0; i < 8; ++i) {
                uintptr_t projectile = tRead<uintptr_t>(projectilesList + 0x20 + (i * 0x8));
                if (projectile && Valid(projectile)) {
                    tWrite<float>(projectile + O::WeaponExploits::projectileRadius, 1.5f);
                }
            }
        } catch (...) {}
    }
    
    inline void FastMed(BasePlayer* heldItem, float value) {
        if (!heldItem || !Valid((uintptr_t)heldItem)) return;
        uintptr_t bp = GetBaseProjectileFromItem(heldItem);
        if (!bp) return;
        try {
            tWrite<float>(bp + O::WeaponExploits::fastMed, value);
        } catch (...) {}
    }
    
    inline void NoSpread(BasePlayer* heldItem) {
        if (!heldItem || !Valid((uintptr_t)heldItem)) return;
        uintptr_t bp = GetBaseProjectileFromItem(heldItem);
        if (!bp) return;
        try {
            tWrite<float>(bp + O::WeaponExploits::spread1, 0.0f);
            tWrite<float>(bp + O::WeaponExploits::spread2, 0.0f);
            // Note: aimCone offset may need to be added to offsets.h if needed
            // For now, just use the spread offsets and aim cone scale offsets
            tWrite<float>(bp + O::BaseProjectile::hipAimConeScale, 0.0f);
            tWrite<float>(bp + O::BaseProjectile::sightAimConeScale, 0.0f);
        } catch (...) {}
    }
    
    inline void NoSway(BasePlayer* heldItem) {
        if (!heldItem || !Valid((uintptr_t)heldItem)) return;
        uintptr_t bp = GetBaseProjectileFromItem(heldItem);
        if (!bp) return;
        try {
            tWrite<float>(bp + O::WeaponExploits::sway1, 0.0f);
            tWrite<float>(bp + O::WeaponExploits::sway2, 0.0f);
        } catch (...) {}
    }
    
    inline void FastSwitchWeapons(BasePlayer* heldItem) {
        if (!heldItem || !Valid((uintptr_t)heldItem)) return;
        uintptr_t bp = GetBaseProjectileFromItem(heldItem);
        if (!bp) return;
        try {
            tWrite<float>(bp + O::WeaponExploits::deployDelay, 0.0f);
        } catch (...) {}
    }
    
    // Movement Exploits from rust test 2
    inline void FastKill(BasePlayer* player) {
        if (!player || !Valid((uintptr_t)player)) return;
        try {
            uintptr_t movement = tRead<uintptr_t>((uintptr_t)player + O::BasePlayer::PlayerMovement);
            if (!movement || !Valid(movement)) return;
            tWrite<bool>(movement + O::BaseMovement::wasFalling, true);
            tWrite<Vector3>(movement + O::BaseMovement::previousVelocity, Vector3(0, -20, 0));
            tWrite<float>(movement + O::BaseMovement::groundTime, 0.0f);
        } catch (...) {}
    }
    
    inline void SuperJump(BasePlayer* player, float gravity) {
        if (!player || !Valid((uintptr_t)player)) return;
        try {
            uintptr_t movement = tRead<uintptr_t>((uintptr_t)player + O::BasePlayer::PlayerMovement);
            if (!movement || !Valid(movement)) return;
            tWrite<float>(movement + O::PlayerExploits::gravity, gravity);
        } catch (...) {}
    }
    
    inline void InfiniteJump(BasePlayer* player) {
        if (!player || !Valid((uintptr_t)player)) return;
        try {
            uintptr_t movement = tRead<uintptr_t>((uintptr_t)player + O::BasePlayer::PlayerMovement);
            if (!movement || !Valid(movement)) return;
            tWrite<float>(movement + O::PlayerExploits::infiniteJump1, 0.0f);
            tWrite<Vector3>(movement + O::PlayerExploits::infiniteJump2, Vector3(9999999, 9999999, 9999999));
        } catch (...) {}
    }
    
    inline void SpeedHack(BasePlayer* player, float speed) {
        if (!player || !Valid((uintptr_t)player)) return;
        try {
            tWrite<float>((uintptr_t)player + O::BaseMovement::clothingMoveSpeedReduction, speed);
        } catch (...) {}
    }
    
    inline void WalkOnWater(BasePlayer* player) {
        if (!player || !Valid((uintptr_t)player)) return;
        try {
            uintptr_t movement = tRead<uintptr_t>((uintptr_t)player + O::BasePlayer::PlayerMovement);
            if (!movement || !Valid(movement)) return;
            tWrite<float>(movement + O::BaseMovement::groundAngle, 0.0f);
            tWrite<float>(movement + O::BaseMovement::groundAngleNew, 0.0f);
            tWrite<float>(movement + O::BaseMovement::gravityMultiplier, 0.0f);
        } catch (...) {}
    }
    
    // Player Exploits from rust test 2
    inline void LongNeck(BasePlayer* player) {
        if (!player || !Valid((uintptr_t)player)) return;
        try {
            uintptr_t eyes = tRead<uintptr_t>((uintptr_t)player + O::BasePlayer::PlayerEyes);
            if (!eyes || !Valid(eyes)) return;
            tWrite<Vector3>(eyes + O::PlayerExploits::eyeOffset, Vector3(0, 0.8f, 0));
        } catch (...) {}
    }
    
    inline void Freeze(BasePlayer* player) {
        if (!player || !Valid((uintptr_t)player)) return;
        try {
            // Freeze player by setting frozen flag
            // Implementation depends on freeze offset
        } catch (...) {}
    }
    
    inline void PlayerSwim(BasePlayer* player) {
        if (!player || !Valid((uintptr_t)player)) return;
        try {
            uintptr_t modelState = tRead<uintptr_t>((uintptr_t)player + O::BasePlayer::ModelState);
            if (!modelState || !Valid(modelState)) return;
            tWrite<float>(modelState + 0x14, 0.65f);
        } catch (...) {}
    }
    
    inline void DebugFix(BasePlayer* player) {
        if (!player || !Valid((uintptr_t)player)) return;
        try {
            if (!game->GameAssembly) return;
            uintptr_t client = tRead<uintptr_t>(game->GameAssembly + 0x3274518);
            if (!client || !Valid(client)) return;
            uintptr_t staticFields = tRead<uintptr_t>(client + 0xB8);
            if (!staticFields || !Valid(staticFields)) return;
            tWrite<float>(staticFields + 0x2C, 1.0f); // camSpeed
            tWrite<float>(staticFields + 0x20, 1.0f); // camLerp
        } catch (...) {}
    }
    
    inline void ShootMounted(BasePlayer* player) {
        if (!player || !Valid((uintptr_t)player)) return;
        try {
            uintptr_t mounted = tRead<uintptr_t>((uintptr_t)player + O::PlayerExploits::Mounted);
            if (mounted && Valid(mounted)) {
                tWrite<bool>(mounted + O::PlayerExploits::mountedCanWieldItems, true);
            }
        } catch (...) {}
    }
    
    inline void AutoShoot(BasePlayer* player) {
        if (!player || !Valid((uintptr_t)player)) return;
        try {
            uintptr_t movement = tRead<uintptr_t>((uintptr_t)player + O::BasePlayer::PlayerMovement);
            if (!movement || !Valid(movement)) return;
            tWrite<float>(movement + O::PlayerExploits::alwaysShoot, 1.0f);
        } catch (...) {}
    }
    
    inline void AntiHeavy(BasePlayer* player) {
        if (!player || !Valid((uintptr_t)player)) return;
        try {
            float reduction = tRead<float>((uintptr_t)player + O::PlayerExploits::antiHeavy);
            if (reduction == 0.0f) {
                tWrite<float>((uintptr_t)player + O::PlayerExploits::antiHeavy, -0.1f);
            } else if (reduction > 0.15f && reduction < 0.35f) {
                tWrite<float>((uintptr_t)player + O::PlayerExploits::antiHeavy, 0.15f);
            } else if (reduction > 0.39f) {
                tWrite<float>((uintptr_t)player + O::PlayerExploits::antiHeavy, 0.15f);
            }
        } catch (...) {}
    }

    void DrawBox(const BasePlayer::bounds_t& bounds, ImU32 color, bool outlined = false) {
        if (outlined) {
            DrawList->AddRect(ImVec2(bounds.left - 1, bounds.top - 1), ImVec2(bounds.right + 1, bounds.bottom + 1), IM_COL32(0, 0, 0, 255), 0.0f, 0, 1.5f);
            DrawList->AddRect(ImVec2(bounds.left + 1, bounds.top + 1), ImVec2(bounds.right - 1, bounds.bottom - 1), IM_COL32(0, 0, 0, 255), 0.0f, 0, 1.5f);
        }
        DrawList->AddRect(ImVec2(bounds.left, bounds.top), ImVec2(bounds.right, bounds.bottom), color, 0.0f, 0, 1.5f);
    }

    void DrawCorneredBox(const BasePlayer::bounds_t& bounds, ImU32 color, bool outlined = false) {
        float cornerSize = (bounds.right - bounds.left) * 0.2f;

        // Top-left corner
        DrawList->AddLine(ImVec2(bounds.left, bounds.top), ImVec2(bounds.left + cornerSize, bounds.top), color, 1.5f);
        DrawList->AddLine(ImVec2(bounds.left, bounds.top), ImVec2(bounds.left, bounds.top + cornerSize), color, 1.5f);

        // Top-right corner
        DrawList->AddLine(ImVec2(bounds.right, bounds.top), ImVec2(bounds.right - cornerSize, bounds.top), color, 1.5f);
        DrawList->AddLine(ImVec2(bounds.right, bounds.top), ImVec2(bounds.right, bounds.top + cornerSize), color, 1.5f);

        // Bottom-left corner
        DrawList->AddLine(ImVec2(bounds.left, bounds.bottom), ImVec2(bounds.left + cornerSize, bounds.bottom), color, 1.5f);
        DrawList->AddLine(ImVec2(bounds.left, bounds.bottom), ImVec2(bounds.left, bounds.bottom - cornerSize), color, 1.5f);

        // Bottom-right corner
        DrawList->AddLine(ImVec2(bounds.right, bounds.bottom), ImVec2(bounds.right - cornerSize, bounds.bottom), color, 1.5f);
        DrawList->AddLine(ImVec2(bounds.right, bounds.bottom), ImVec2(bounds.right, bounds.bottom - cornerSize), color, 1.5f);

        if (outlined) {
            cornerSize += 1.0f;
            // Outline for top-left corner
            DrawList->AddLine(ImVec2(bounds.left - 1, bounds.top - 1), ImVec2(bounds.left + cornerSize, bounds.top - 1), IM_COL32(0, 0, 0, 255), 1.5f);
            DrawList->AddLine(ImVec2(bounds.left - 1, bounds.top - 1), ImVec2(bounds.left - 1, bounds.top + cornerSize), IM_COL32(0, 0, 0, 255), 1.5f);

            // Outline for top-right corner
            DrawList->AddLine(ImVec2(bounds.right + 1, bounds.top - 1), ImVec2(bounds.right - cornerSize, bounds.top - 1), IM_COL32(0, 0, 0, 255), 1.5f);
            DrawList->AddLine(ImVec2(bounds.right + 1, bounds.top - 1), ImVec2(bounds.right + 1, bounds.top + cornerSize), IM_COL32(0, 0, 0, 255), 1.5f);

            // Outline for bottom-left corner
            DrawList->AddLine(ImVec2(bounds.left - 1, bounds.bottom + 1), ImVec2(bounds.left + cornerSize, bounds.bottom + 1), IM_COL32(0, 0, 0, 255), 1.5f);
            DrawList->AddLine(ImVec2(bounds.left - 1, bounds.bottom + 1), ImVec2(bounds.left - 1, bounds.bottom - cornerSize), IM_COL32(0, 0, 0, 255), 1.5f);

            // Outline for bottom-right corner
            DrawList->AddLine(ImVec2(bounds.right + 1, bounds.bottom + 1), ImVec2(bounds.right - cornerSize, bounds.bottom + 1), IM_COL32(0, 0, 0, 255), 1.5f);
            DrawList->AddLine(ImVec2(bounds.right + 1, bounds.bottom + 1), ImVec2(bounds.right + 1, bounds.bottom - cornerSize), IM_COL32(0, 0, 0, 255), 1.5f);
        }
    }

    void DrawPlayerName(const BasePlayer::bounds_t& bounds, const std::string& name, ImU32 color) {
        ImVec2 name_text_size = ImGui::CalcTextSize(name.c_str());
        float name_centered_x = bounds.left + (bounds.right - bounds.left) / 2.0f - (name_text_size.x / 2.0f);
        float name_y_pos = bounds.top - name_text_size.y - 2.0f;
        DrawTextWithOutline(DrawList, name, ImVec2(name_centered_x, name_y_pos), color, IM_COL32(0, 0, 0, 255), FontSize);
    }

    // Health Bar ESP (from rust test 2)
    void DrawHealthBar(const BasePlayer::bounds_t& bounds, float health, float maxHealth = 100.0f) {
        if (health <= 0.0f || maxHealth <= 0.0f) return;
        
        float boxHeight = bounds.bottom - bounds.top;
        float boxWidth = bounds.right - bounds.left;
        
        // Position health bar to the left of the box
        float barX = bounds.left - 6.0f;
        float barY = bounds.top;
        float barWidth = 4.0f;
        float barHeight = boxHeight;
        
        // Background (dark gray)
        DrawList->AddRectFilled(ImVec2(barX, barY), ImVec2(barX + barWidth, barY + barHeight), IM_COL32(80, 80, 80, 160));
        
        // Calculate health percentage and color
        float healthPercent = health / maxHealth;
        float healthHeight = barHeight * healthPercent;
        
        // Color coding: Red (0-100), Blue (100-225 with shield), Green (health only)
        ImU32 healthColor;
        if (health <= 100.0f) {
            // Green for health only
            healthColor = IM_COL32(0, 255, 0, 255);
        } else if (health <= 225.0f) {
            // Blue for shield
            healthColor = IM_COL32(0, 130, 255, 255);
        } else {
            // Red for very low
            healthColor = IM_COL32(255, 0, 0, 255);
        }
        
        // Draw health bar
        DrawList->AddRectFilled(ImVec2(barX + 1, barY + barHeight - healthHeight), 
                                ImVec2(barX + barWidth - 1, barY + barHeight), healthColor);
        
        // Draw health value text
        std::string healthText = std::to_string((int)health);
        auto textSize = ImGui::CalcTextSize(healthText.c_str());
        DrawList->AddText(ImVec2(barX - textSize.x - 4, barY), IM_COL32(255, 255, 255, 255), healthText.c_str());
        
        // Draw separator lines
        for (int i = 0; i < 10; i++) {
            float lineY = barY + (i * (barHeight / 10.0f));
            DrawList->AddLine(ImVec2(barX, lineY), ImVec2(barX + barWidth, lineY), IM_COL32(0, 0, 0, 255), 1.5f);
        }
    }
    
    // Crosshair (from rust test 2)
    void DrawCrosshair() {
        ImVec2 screenCenter(ImGui::GetIO().DisplaySize.x / 2.0f, ImGui::GetIO().DisplaySize.y / 2.0f);
        ImU32 crosshairColor = ImColor(var::esp::CrosshairColor[0], var::esp::CrosshairColor[1], var::esp::CrosshairColor[2], 1.0f);
        
        float length = var::esp::CrosshairLength;
        float gap = var::esp::CrosshairGap;
        float thickness = var::esp::CrosshairThickness;
        
        // Top line
        DrawList->AddLine(
            ImVec2(screenCenter.x, screenCenter.y - length),
            ImVec2(screenCenter.x, screenCenter.y - gap),
            crosshairColor, thickness
        );
        
        // Bottom line
        DrawList->AddLine(
            ImVec2(screenCenter.x, screenCenter.y + length),
            ImVec2(screenCenter.x, screenCenter.y + gap),
            crosshairColor, thickness
        );
        
        // Left line
        DrawList->AddLine(
            ImVec2(screenCenter.x - length, screenCenter.y),
            ImVec2(screenCenter.x - gap, screenCenter.y),
            crosshairColor, thickness
        );
        
        // Right line
        DrawList->AddLine(
            ImVec2(screenCenter.x + length, screenCenter.y),
            ImVec2(screenCenter.x + gap, screenCenter.y),
            crosshairColor, thickness
        );
    }
    
    // Snaplines (from rust test 2)
    void DrawSnaplines(const Vector2& playerScreenPos, ImU32 color) {
        ImVec2 screenCenter(ImGui::GetIO().DisplaySize.x / 2.0f, ImGui::GetIO().DisplaySize.y / 2.0f);
        ImVec2 playerPos(playerScreenPos.x, playerScreenPos.y);
        DrawList->AddLine(screenCenter, playerPos, color, 1.5f);
    }
    
    void DrawDistance(const BasePlayer::bounds_t& bounds, float distance, ImU32 color, float yOffset = 0.0f) {
        std::string distance_text = std::to_string(static_cast<int>(distance)) + "M";
        ImVec2 distance_text_size = ImGui::CalcTextSize(distance_text.c_str());
        float distance_centered_x = bounds.left + (bounds.right - bounds.left) / 2.0f - (distance_text_size.x / 2.0f);
        float distance_y_pos = bounds.bottom + 2.0f + yOffset;
        DrawTextWithOutline(DrawList, distance_text, ImVec2(distance_centered_x, distance_y_pos), color, IM_COL32(0, 0, 0, 255), FontSize);
    }

    void DrawWeaponName(const BasePlayer::bounds_t& bounds, const std::string& weapon_name, ImU32 color, float yOffset = 0.0f) {
        std::string weapon_text = weapon_name;
        ImVec2 weapon_text_size = ImGui::CalcTextSize(weapon_text.c_str());
        float weapon_centered_x = bounds.left + (bounds.right - bounds.left) / 2.0f - (weapon_text_size.x / 2.0f);
        float weapon_y_pos = bounds.bottom + 2.0f + yOffset;
        DrawTextWithOutline(DrawList, weapon_text, ImVec2(weapon_centered_x, weapon_y_pos), color, IM_COL32(0, 0, 0, 255), FontSize);
    }


    void DrawSkeleton(std::vector<std::pair<BoneList, Vector2>> validBones, ImU32 color, bool outlined = false) {
        if (validBones.size() < 2) return; // Reduced from 3 to 2 for far distances - match box rendering

        ImDrawList* draw_list = ImGui::GetOverlayDrawList();
        if (!draw_list) return;

        // More lenient validation: Allow bones slightly off-screen for far distances
        int validBoneCount = 0;
        float minX = FLT_MAX, maxX = FLT_MIN;
        float minY = FLT_MAX, maxY = FLT_MIN;
        
        constexpr float SCREEN_MARGIN = 500.0f; // Increased from 100 to allow far distance skeletons
        
        for (const auto& bone : validBones) {
            const Vector2& pos = bone.second;
            // Count bones that are on screen or slightly off-screen (for far distances)
            if (pos.x >= -SCREEN_MARGIN && pos.x <= Backend::width + SCREEN_MARGIN && 
                pos.y >= -SCREEN_MARGIN && pos.y <= Backend::height + SCREEN_MARGIN) {
                validBoneCount++;
                if (pos.x < minX) minX = pos.x;
                if (pos.x > maxX) maxX = pos.x;
                if (pos.y < minY) minY = pos.y;
                if (pos.y > maxY) maxY = pos.y;
            }
        }
        
        // Need at least 2 valid bones to draw skeleton (reduced for far distances to match box rendering)
        if (validBoneCount < 2) return;
        
        // Check if skeleton is too spread out (likely invalid) - increased limit for far distances
        float skeletonWidth = maxX - minX;
        float skeletonHeight = maxY - minY;
        constexpr float MAX_SKELETON_SIZE = 2000.0f; // Increased from 800 for far distances
        
        if (skeletonWidth > MAX_SKELETON_SIZE || skeletonHeight > MAX_SKELETON_SIZE) {
            return; // Skeleton is too spread out, likely invalid
        }
        
        // Check if bones are too clustered (all in same spot - invalid)
        constexpr float MIN_SKELETON_SIZE = 5.0f; // Reduced from 10 for closer players
        if (skeletonWidth < MIN_SKELETON_SIZE && skeletonHeight < MIN_SKELETON_SIZE) {
            return; // All bones in same spot, invalid
        }

        static const std::vector<std::pair<int, int>> boneConnections = {
            {0, 1}, {1, 2}, {2, 6},
            {6, 7}, {7, 9}, {7, 12},
            {3, 4}, {4, 5},
            {8, 7}, {10, 11},
            {9, 10},
            {13, 12}, {14, 13},
            {5, 6}
        };

        // Relaxed distance limits for far distances - bones spread out more on screen
        int validConnections = 0;

        for (const auto& connection : boneConnections) {
            int startBoneIndex = connection.first;
            int endBoneIndex = connection.second;

            if (startBoneIndex >= validBones.size() || endBoneIndex >= validBones.size()) continue;

            ImVec2 start = ImVec2(validBones[startBoneIndex].second.x, validBones[startBoneIndex].second.y);
            ImVec2 end = ImVec2(validBones[endBoneIndex].second.x, validBones[endBoneIndex].second.y);

            // Much more lenient screen margin for far distances
            constexpr float BONE_SCREEN_MARGIN = 500.0f; // Increased from 100 for far distances
            if (start.x < -BONE_SCREEN_MARGIN || start.x > Backend::width + BONE_SCREEN_MARGIN || 
                start.y < -BONE_SCREEN_MARGIN || start.y > Backend::height + BONE_SCREEN_MARGIN ||
                end.x < -BONE_SCREEN_MARGIN || end.x > Backend::width + BONE_SCREEN_MARGIN || 
                end.y < -BONE_SCREEN_MARGIN || end.y > Backend::height + BONE_SCREEN_MARGIN) {
                continue; // Skip if either bone is way off screen
            }

            // Validate bone connection distance - much more lenient for far distances
            float dx = end.x - start.x;
            float dy = end.y - start.y;
            float distance = sqrt(dx * dx + dy * dy);
            
            // Much increased MAX_BONE_DISTANCE for far distances - bones are more spread out on screen
            constexpr float MAX_BONE_DISTANCE = 1000.0f; // Increased from 300 for very far distances
            constexpr float MIN_BONE_DISTANCE = 0.5f; // Reduced minimum to allow closer bones
            
            // Skip if bones are too far apart or too close (invalid connection)
            if (distance > MAX_BONE_DISTANCE || distance < MIN_BONE_DISTANCE) continue;
            
            // More lenient check: allow lines slightly off-screen for far distances
            float centerX = (start.x + end.x) * 0.5f;
            float centerY = (start.y + end.y) * 0.5f;
            constexpr float LINE_MARGIN = 500.0f; // Increased margin from 150 for far distances
            if (centerX < -LINE_MARGIN || centerX > Backend::width + LINE_MARGIN ||
                centerY < -LINE_MARGIN || centerY > Backend::height + LINE_MARGIN) {
                continue; // Line center is way off screen, skip it
            }

            // Only draw if we have reasonable number of valid connections
            validConnections++;
            if (validConnections > 20) break; // Safety limit

            if (outlined) {
                draw_list->AddLine(ImVec2(start.x + 1, start.y + 1), ImVec2(end.x + 1, end.y + 1), IM_COL32(0, 0, 0, 255), 3.0f);
                draw_list->AddLine(ImVec2(start.x - 1, start.y - 1), ImVec2(end.x - 1, end.y - 1), IM_COL32(0, 0, 0, 255), 3.0f);
            }
            draw_list->AddLine(start, end, color, 1.0f);
        }
        
        // If we didn't draw enough connections, the skeleton was likely invalid
        // Reduced requirement to 1 for far distances where fewer connections might be visible
        // This ensures skeletons render at the same distances as boxes
        if (validConnections < 1) return;
    }


    bool IsInFOV(Vector2 targetScreenPos, float fovSize, Vector2 screenCenter) {
        float dx = targetScreenPos.x - screenCenter.x;
        float dy = targetScreenPos.y - screenCenter.y;
        float distance = sqrt(dx * dx + dy * dy);
        return distance <= fovSize;
    }

    float DistanceToCenter(const Vector2& screenPos) {
        Vector2 screenCenter(Backend::width / 2, Backend::height / 2);
        return screenCenter.Distance(screenPos);
    }

    void RenderFOVCircle(float fovSize, bool isVisible) {
        if (isVisible) {
            ImVec2 screenCenter(Backend::width / 2, Backend::height / 2);
            DrawList->AddCircle(screenCenter, fovSize, ImColor(var::esp::FovColor[0], var::esp::FovColor[1], var::esp::FovColor[2], 1.0f), var::aim::fovsegments, var::aim::fovthickness);
        }
    }


    struct dynamic_array { uint64_t base; uint64_t mem_id; uint64_t sz; uint64_t cap; };

    Vector2 CalculateAngle(const Vector3& player, const Vector3& target)
    {
        Vector3 direction = Vector3(player.x - target.x, player.y - target.y, player.z - target.z);
        return Vector2(RAD2DEG(asin(direction.y / direction.Length())), RAD2DEG(-atan2(direction.x, -direction.z)));
    }

    Vector2 BezierCurve(Vector2 start, Vector2 control, Vector2 end, float t)
    {
        float u = 1.0f - t;
        float tt = t * t;
        float uu = u * u;

        Vector2 result = start * uu + control * (2.0f * u * t) + end * tt;
        return result;
    }

    void DrawArrow(ImVec2 center, Vector2 targetScreenPos, float radius, ImColor color, bool outlined = false) {
        Vector2 direction = Vector2(targetScreenPos.x - center.x, targetScreenPos.y - center.y);
        float distance = sqrt(direction.x * direction.x + direction.y * direction.y);
        if (distance < 0.001f) return;

        Vector2 normalizedDir(direction.x / distance, direction.y / distance);
        float angle = atan2(normalizedDir.y, normalizedDir.x);

        Vector2 arrowPos = Vector2(center.x + radius * normalizedDir.x, center.y + radius * normalizedDir.y);

        float arrowSize = 16.0f; // Smaller size for better performance
        ImVec2 p1(arrowPos.x, arrowPos.y);
        ImVec2 p2(arrowPos.x - arrowSize * cos(angle - 0.5f), arrowPos.y - arrowSize * sin(angle - 0.5f));
        ImVec2 p3(arrowPos.x - arrowSize * cos(angle + 0.5f), arrowPos.y - arrowSize * sin(angle + 0.5f));

        if (outlined) {
            // Outline triangle with slightly larger size
            float outlineSize = arrowSize + 1.5f;
            ImVec2 o1(arrowPos.x, arrowPos.y);
            ImVec2 o2(arrowPos.x - outlineSize * cos(angle - 0.5f), arrowPos.y - outlineSize * sin(angle - 0.5f));
            ImVec2 o3(arrowPos.x - outlineSize * cos(angle + 0.5f), arrowPos.y - outlineSize * sin(angle + 0.5f));
            DrawList->AddTriangleFilled(o1, o2, o3, IM_COL32(0, 0, 0, 255));
        }

        DrawList->AddTriangleFilled(p1, p2, p3, color);
    }

    bool IsOnMyTeam(BasePlayer* player) {
        if (!data->LocalPlayer || !player) return false;
        return player->teamID() == data->LocalPlayer->teamID();
    }

    inline void ProcessSkinnedMeshRenderer(uintptr_t renderer, int weaponmaterial) {
        if (renderer == 0) return;

        for (std::uint32_t idx{ 0 }; idx < 2; idx++) {
            const auto renderEntry = tRead<uintptr_t>(renderer + 0x20 + (idx * 0x8));
            if (!renderEntry) continue;

            const auto untity_object = tRead<uintptr_t>(renderEntry + 0x10);
            if (!untity_object) continue;

            const auto mat_list = tRead<dynamic_array>(untity_object + 0x148);
            if (mat_list.sz < 1 || mat_list.sz > 5) continue;

            for (std::uint32_t idx{ 0 }; idx < mat_list.sz; idx++) {
                tWrite<unsigned int>(mat_list.base + (idx * 0x4), weaponmaterial);
            }
        }
    }

    inline void GetComponentsInChildrenForWeapons(std::uintptr_t game_object,
        std::vector<std::uintptr_t>& gunRenderers) {

        const auto component_list = tRead<std::uint64_t>(game_object + 0x30);
        if (!component_list) return;

        const auto component_size = tRead<int>(game_object + 0x40);
        if (!component_size) return;

        // Traverse the components of the current object
        for (int idx{ 0 }; idx < component_size; ++idx) {
            if (component_size > 10000) return;
            const auto component = tRead<std::uint64_t>(component_list + (0x10 * idx + 0x8));
            if (!component) continue;

            // Check the name of the component (for MeshRenderer, SkinnedMeshRenderer, etc.)
            const auto component_ptr = tRead<std::uint64_t>(component + 0x28);
            if (!component_ptr) continue;

            const auto component_name_ptr = tRead<std::uint64_t>(component_ptr + 0x0);
            if (!component_name_ptr) continue;

            const auto component_name = tRead<std::uint64_t>(component_name_ptr + 0x10);
            if (!component_name) continue;

            auto name = readstring(component_name);
            if (name.empty()) continue;

            if (name == "SkinnedMeshRenderer" || name == "MeshRenderer") {
                gunRenderers.push_back(component);
            }

            if (name == "Transform") {
                const auto child_list = tRead<std::uint64_t>(component + 0x70);
                if (!child_list) continue;

                const auto child_size = tRead<int>(component + 0x80);
                if (!child_size) continue;

                for (int i{ 0 }; i < child_size; ++i) {
                    const auto child_transform = tRead<std::uint64_t>(child_list + (0x8 * i));
                    if (!child_transform) continue;

                    const auto child_game_object = tRead<std::uint64_t>(child_transform + 0x30);
                    if (!child_game_object) continue;

                    const auto child_object_name = tRead<std::uint64_t>(child_game_object + 0x60);
                    if (!child_object_name) continue;

                    const auto child_name = readstring(child_object_name);

                    if (child_name.find("holosight") != std::string::npos) continue;

                    GetComponentsInChildrenForWeapons(child_game_object, gunRenderers);
                }
            }
        }
    }

    inline void GetComponentsInChildren(std::uintptr_t game_object,
        std::vector<std::uintptr_t>& gunRenderers,
        std::vector<std::uintptr_t>& handRenderers,
        int depth = 0, bool weapon = false) {
        const auto component_list = tRead<std::uint64_t>(game_object + 0x30);
        if (!component_list) return;

        const auto component_size = tRead<int>(game_object + 0x40);
        if (!component_size) return;

        for (int idx{ 0 }; idx < component_size; ++idx) {
            if (component_size > 10000) return;
            const auto component = tRead<std::uint64_t>(component_list + (0x10 * idx + 0x8));
            if (!component) continue;

            const auto component_ptr = tRead<std::uint64_t>(component + 0x28);
            if (!component_ptr) continue;

            const auto component_name_ptr = tRead<std::uint64_t>(component_ptr + 0x0);
            if (!component_name_ptr) continue;

            const auto component_name = tRead<std::uint64_t>(component_name_ptr + 0x10);
            if (!component_name) continue;

            auto name = readstring(component_name);
            if (name.empty()) continue;

            if (name == "SkinnedMeshRenderer" || name == "MeshRenderer") {
                if (weapon) {
                    gunRenderers.push_back(component);
                }
                else {
                    handRenderers.push_back(component);
                }
            }

            if (name == "Transform") {
                const auto child_list = tRead<std::uint64_t>(component + 0x70);
                if (!child_list) continue;

                const auto child_size = tRead<int>(component + 0x80);
                if (!child_size) continue;

                for (int i{ 0 }; i < child_size; ++i) {
                    const auto child_transform = tRead<std::uint64_t>(child_list + (0x8 * i));
                    if (!child_transform) continue;

                    const auto child_game_object = tRead<std::uint64_t>(child_transform + 0x30);
                    if (!child_game_object) continue;

                    const auto child_object_name = tRead<std::uint64_t>(child_game_object + 0x60);
                    if (!child_object_name) continue;

                    const auto child_name = readstring(child_object_name);

                    if (child_name.find("holosight") != std::string::npos) continue;

                    bool isWeapon = child_name.rfind("v_", 0) == 0;


                    if (isWeapon) {
                        GetComponentsInChildrenForWeapons(child_game_object, gunRenderers);
                    }
                    else {
                        GetComponentsInChildren(child_game_object, gunRenderers, handRenderers, depth + 1, false);
                    }
                }
            }
        }
    }

    std::map<std::string, float> bullets =
    {
        { "ammo.rifle", 1.0f },
        { "ammo.rifle.hv", 1.2f },
        { "ammo.rifle.explosive", 0.49f },
        { "ammo.rifle.incendiary", 0.55f },
        { "ammo.pistol", 1.0f },
        { "ammo.pistol.hv", 1.33333f },
        { "ammo.pistol.fire", 0.75f },
        { "arrow.wooden", 1.0f },
        { "arrow.hv", 1.6f },
        { "arrow.fire", 0.8f },
        { "arrow.bone", 0.9f },
        { "ammo.handmade.shell", 1.0f },
        { "ammo.shotgun.slug", 2.25f },
        { "ammo.shotgun.fire", 1.0f },
        { "ammo.shotgun", 2.25f },
        { "ammo.nailgun.nails", 1.f }
    };

    float ProjectileSpeed_Normal(float dist, std::string currentweapon)
    {
        const float default_speed = 500.0f;
        auto BaseProjectilePrediction = tRead<uintptr_t>(reinterpret_cast<uintptr_t>(data->LocalPlayer->GetHeldItem()) + O::Projectile::HeldItem);

        uint64_t primary_magazine = tRead<uint64_t>(BaseProjectilePrediction + O::BaseProjectile::primaryMagazine);
        if (!primary_magazine)
            return default_speed;

        uint64_t AmmoType = tRead<uint64_t>(primary_magazine + 0x20);
        if (!AmmoType)
            return default_speed;

        uint64_t Unk3 = tRead<uint64_t>(AmmoType + 0x28);
        if (!Unk3)
            return default_speed;

        std::string magazine_shortname = read_wstr(Unk3 + 0x14);
        if (magazine_shortname.empty())
            return default_speed;

        float bullet_multiplier = bullets[magazine_shortname];
        auto HandWeapon = currentweapon.c_str();
        if (HandWeapon == std::string("rifle.ak") || HandWeapon == std::string("rifle.ak.ice") || HandWeapon == std::string("rifle.ak.diver"))
        {
            if (dist <= 0.f)
            {
                return 375.9f * bullet_multiplier;
            }
            else if (dist <= 150.f)
            {
                return 386.f * bullet_multiplier;
            }
            else if (dist <= 200.f)
            {
                return 390.f * bullet_multiplier;
            }
            else if (dist <= 250.f)
            {
                return 400.f * bullet_multiplier;
            }
            else if (dist <= 300.0f)
            {
                return 410.f * bullet_multiplier;
            }
        }
        if (HandWeapon == std::string("hmlmg")) return 500 * bullet_multiplier;
        if (HandWeapon == std::string("rifle.lr300")) return 300.f * bullet_multiplier;
        if (HandWeapon == std::string("rifle.bolt")) return 579.f * bullet_multiplier;
        if (HandWeapon == std::string("rifle.l96")) return 1126.0f * bullet_multiplier;
        if (HandWeapon == std::string("rifle.m39")) return 445.f * bullet_multiplier;
        if (HandWeapon == std::string("rifle.semiauto") || HandWeapon == std::string("rifle.sks")) return 358.0f * bullet_multiplier;
        if (HandWeapon == std::string("lmg.m249")) return 450.f * bullet_multiplier;
        if (HandWeapon == std::string("smg.thompson"))
        {
            if (dist <= 180.f)
            {
                return 270.f * bullet_multiplier;
            }
            else if (dist <= 204.f)
            {
                return 250.f * bullet_multiplier;
            }
            else if (dist <= 250.f)
            {
                return 245.f * bullet_multiplier;
            }
            else if (dist <= 350.f)
            {
                return 230.f * bullet_multiplier;
            }
        }
        if (HandWeapon == std::string("smg.2"))
        {
            if (dist <= 160.f)
            {
                return 220.f * bullet_multiplier;
            }
            else if (dist <= 200.f)
            {
                return 195.f * bullet_multiplier;
            }
        }
        if (HandWeapon == std::string("smg.mp5")) return 240.f * bullet_multiplier;
        if (HandWeapon == std::string("pistol.prototype17"))
        {
            if (dist <= 110.f)
            {
                return 300.f * bullet_multiplier;
            }
            else if (dist <= 169.f)
            {
                return 290.f * bullet_multiplier;
            }
            else if (dist <= 170.f)
            {
                return 280.f * bullet_multiplier;
            }
            else if (dist <= 180.f)
            {
                return 275.f * bullet_multiplier;
            }
            else if (dist <= 190.f)
            {
                return 270.f * bullet_multiplier;
            }
            else if (dist <= 200.f)
            {
                return 265.f * bullet_multiplier;
            }
        }
        if (HandWeapon == std::string("pistol.python")) return 300.f * bullet_multiplier;
        if (HandWeapon == std::string("pistol.semiauto")) return 300.f * bullet_multiplier;
        if (HandWeapon == std::string("pistol.revolver")) return 270.f * bullet_multiplier;
        if (HandWeapon == std::string("pistol.m92")) return 300.f * bullet_multiplier;
        if (HandWeapon == std::string("pistol.eoka")) return 90.f * bullet_multiplier;
        if (HandWeapon == std::string("pistol.nailgun"))
        {
            if (dist <= 60.f)
            {
                return 59.f * bullet_multiplier;
            }
            else if (dist <= 85.f)
            {
                return 58.3f * bullet_multiplier;
            }
            else
            {
                return 57.8f * bullet_multiplier;
            }
        }
        if (HandWeapon == std::string("crossbow"))
        {
            if (dist <= 83.f)
            {
                return 90.f * bullet_multiplier;
            }
            else if (dist <= 100.f)
            {
                return 88.f * bullet_multiplier;
            }
            else if (dist <= 150.f)
            {
                return 86.f * bullet_multiplier;
            }
            else
            {
                return 86.f * bullet_multiplier;
            }
        }
        if (HandWeapon == std::string("bow.compound"))
        {
            if (dist <= 90.f)
            {
                return 120.f * bullet_multiplier;
            }
            else if (dist <= 150.f)
            {
                return 115.76f * bullet_multiplier;
            }
            else
            {
                return 115.5f * bullet_multiplier;
            }
        }
        if (HandWeapon == std::string("bow.hunting") || HandWeapon == std::string("legacy bow"))
        {
            if (dist <= 41.f)
            {
                return 60.f * bullet_multiplier;
            }
            else if (dist <= 82.f)
            {
                return 58.f * bullet_multiplier;
            }
            else if (dist <= 102.f)
            {
                return 57.5f * bullet_multiplier;
            }
            else if (dist <= 112.f)
            {
                return 57.3f * bullet_multiplier;
            }
            else if (dist <= 127.f)
            {
                return 57.f * bullet_multiplier;
            }
            else if (dist <= 146.f)
            {
                return 56.5f * bullet_multiplier;
            }
            else if (dist <= 153.f)
            {
                return 56.3f * bullet_multiplier;
            }
            else if (dist <= 163.f)
            {
                return 56.f * bullet_multiplier;
            }
            else if (dist <= 172.f)
            {
                return 55.7f * bullet_multiplier;
            }
            else if (dist <= 178.f)
            {
                return 55.5f * bullet_multiplier;
            }
            else if (dist <= 184.f)
            {
                return 55.3f * bullet_multiplier;
            }
            else if (dist <= 189.f)
            {
                return 55.1f * bullet_multiplier;
            }
            else if (dist <= 196.f)
            {
                return 54.9f * bullet_multiplier;
            }
            else if (dist <= 201.f)
            {
                return 54.7f * bullet_multiplier;
            }
            else if (dist <= 206.f)
            {
                return 54.5f * bullet_multiplier;
            }
            else if (dist <= 210.f)
            {
                return 54.3f * bullet_multiplier;
            }
            else if (dist <= 215.f)
            {
                return 54.1f * bullet_multiplier;
            }
            else if (dist <= 220.f)
            {
                return 53.9f * bullet_multiplier;
            }
            else if (dist <= 225.1f)
            {
                return 53.7f * bullet_multiplier;
            }
            else if (dist <= 230.1f)
            {
                return 53.5f * bullet_multiplier;
            }
            else if (dist <= 233.1f)
            {
                return 53.3f * bullet_multiplier;
            }
            else if (dist <= 237.1f)
            {
                return 53.1f * bullet_multiplier;
            }
            else if (dist <= 241.1f)
            {
                return 52.9f * bullet_multiplier;
            }
            else if (dist <= 244.1f)
            {
                return 52.7f * bullet_multiplier;
            }
            else if (dist <= 248.1f)
            {
                return 52.5f * bullet_multiplier;
            }
            else if (dist <= 252.1f)
            {
                return 52.3f * bullet_multiplier;
            }
            else if (dist <= 255.1f)
            {
                return 52.1f * bullet_multiplier;
            }
            else if (dist <= 500.f)
            {
                return 50.f * bullet_multiplier;
            }
        }
        if (HandWeapon == std::string("shotgun.pump")) return 100.0f * bullet_multiplier;
        if (HandWeapon == std::string("shotgun.spas12")) return 100.0f * bullet_multiplier;
        if (HandWeapon == std::string("shotgun.waterpipe")) return 100.0f * bullet_multiplier;
        if (HandWeapon == std::string("shotgun.double")) return 100.0f * bullet_multiplier;
        return default_speed;
    }

    Vector3 Prediction(Vector3 LP_Pos, Vector3 Velocity, Vector3 BonePos, std::string HandWeapon, BasePlayer* target = nullptr) {
        const float Dist = LP_Pos.distance(BonePos);
        if (Dist > 0.001f && Dist < 500.0f) { // Max prediction range
            float bulletSpeed = ProjectileSpeed_Normal(Dist, HandWeapon.c_str());
            if (bulletSpeed < 0.1f) bulletSpeed = 200.0f; // Fallback speed
            
            const float BulletTime = Dist / bulletSpeed;
            
            // Smooth velocity for better prediction (reduce jitter)
            Vector3 smoothedVelocity = Velocity;
            if (var::aim::SmoothPrediction && target) {
                auto now = std::chrono::steady_clock::now();
                auto it = lastVelocities.find(target);
                auto timeIt = lastVelocityUpdate.find(target);
                
                if (it != lastVelocities.end() && timeIt != lastVelocityUpdate.end()) {
                    auto timeSinceUpdate = std::chrono::duration_cast<std::chrono::milliseconds>(now - timeIt->second).count();
                    if (timeSinceUpdate < 100) { // Only smooth if recent
                        // Exponential smoothing of velocity (0.7 = 70% new, 30% old)
                        const float smoothFactor = 0.7f;
                        smoothedVelocity.x = Velocity.x * smoothFactor + it->second.x * (1.0f - smoothFactor);
                        smoothedVelocity.y = Velocity.y * smoothFactor + it->second.y * (1.0f - smoothFactor);
                        smoothedVelocity.z = Velocity.z * smoothFactor + it->second.z * (1.0f - smoothFactor);
                    }
                }
                
                // Store current velocity for next frame
                lastVelocities[target] = Velocity;
                lastVelocityUpdate[target] = now;
            }
            
            // Apply prediction strength multiplier
            smoothedVelocity.x *= var::aim::PredictionStrength;
            smoothedVelocity.y *= var::aim::PredictionStrength;
            smoothedVelocity.z *= var::aim::PredictionStrength;
            
            // Calculate predicted position based on velocity
            Vector3 PredictVel;
            PredictVel.x = smoothedVelocity.x * BulletTime;
            PredictVel.y = smoothedVelocity.y * BulletTime;
            PredictVel.z = smoothedVelocity.z * BulletTime;

            // Improved gravity compensation (Rust uses ~9.8 m/s² but with air resistance)
            const float gravity = 9.8f;
            // Only apply gravity to Y axis (vertical drop)
            // Account for bullet drop more accurately
            float verticalDrop = 0.5f * gravity * BulletTime * BulletTime;
            
            // Apply velocity prediction
            BonePos.x += PredictVel.x;
            BonePos.y += PredictVel.y + verticalDrop; // Combine vertical velocity and gravity drop
            BonePos.z += PredictVel.z;
        }
        return BonePos;
    }

    void RenderFOVArrows() {
        if (!var::esp::fovarrows) return;

        auto* camera = Camera::GetMainCamera();
        if (!camera) return;

        ImVec2 screenCenter(Backend::width / 2, Backend::height / 2);
        float fovRadius = var::aim::fovsize + 25.0f;
        constexpr int MAX_ARROW_TARGETS = 20;

        struct ArrowTarget {
            Vector2 targetScreenPos;
            float distance;
            ImColor color;
        };

        std::vector<ArrowTarget> targets;
        size_t maxTargets = (esp->player_list.size() < MAX_ARROW_TARGETS) ? esp->player_list.size() : MAX_ARROW_TARGETS;
        targets.reserve(maxTargets);

        for (auto& player : esp->player_list) {
            if (!player.ptr || targets.size() >= MAX_ARROW_TARGETS || (IsOnMyTeam(player.ptr) && var::esp::TeamCheck)) continue;

            Vector3 headPos = player.ptr->GetBoneLocation(47);
            if (headPos.empty() || headPos.Zero()) continue;
            
            Vector2 targetScreenPos;
            if (!camera->WorldToScreen(headPos, targetScreenPos)) continue;

            float distanceToCenter = DistanceToCenter(targetScreenPos);
            if (distanceToCenter <= fovRadius) continue;

            ImColor arrowColor;

            uint32_t flags = static_cast<uint32_t>(player.ptr->playerFlags());
            if (flags & static_cast<uint32_t>(PlayerFlags::Sleeping)) {
                arrowColor = ImColor(var::esp::SleeperColor[0], var::esp::SleeperColor[1], var::esp::SleeperColor[2], 1.0f);
            }
            else if (flags & static_cast<uint32_t>(PlayerFlags::Wounded)) {
                arrowColor = ImColor(var::esp::WoundedColor[0], var::esp::WoundedColor[1], var::esp::WoundedColor[2], 1.0f);
            }
            else {
                auto displayNamePtr = player.ptr->_displayName();
                if (displayNamePtr) {
                    try {
                        std::string displayName = displayNamePtr->Get();
                        if (displayName.find(oxorany("scientist")) != std::string::npos ||
                            displayName.find(oxorany("Scientist")) != std::string::npos) {
                            arrowColor = ImColor(var::esp::ScientistColor[0], var::esp::ScientistColor[1], var::esp::ScientistColor[2], 1.0f);
                        } else {
                            arrowColor = ImColor(var::esp::VisualsColor[0], var::esp::VisualsColor[1], var::esp::VisualsColor[2], 1.0f);
                        }
                    } catch (...) {
                        arrowColor = ImColor(var::esp::VisualsColor[0], var::esp::VisualsColor[1], var::esp::VisualsColor[2], 1.0f);
                    }
                } else {
                    arrowColor = ImColor(var::esp::VisualsColor[0], var::esp::VisualsColor[1], var::esp::VisualsColor[2], 1.0f);
                }
            }

            targets.push_back({ targetScreenPos, distanceToCenter, arrowColor });
        }

        size_t maxArrows = (targets.size() < 10) ? targets.size() : 10;
        if (maxArrows == 0) return;

        std::partial_sort(targets.begin(), targets.begin() + maxArrows, targets.end(),
            [](const ArrowTarget& a, const ArrowTarget& b) {
                return a.distance < b.distance;
            });

        for (size_t i = 0; i < maxArrows; i++) {
            DrawArrow(screenCenter, targets[i].targetScreenPos, fovRadius, targets[i].color, var::esp::Outlined);
        }
    }

    std::string getWeaponKey(const std::string& weaponName) {
        std::string key = weaponName;
        for (char& ch : key) {
            if (ch == '.') ch = '_';
        }
        return key;
    }

    Vector3 Lerp(const Vector3& a, const Vector3& b, float t) {
        return Vector3(
            a.x + (b.x - a.x) * t,
            a.y + (b.y - a.y) * t,
            a.z + (b.z - a.z) * t
        );
    }

    Vector2 NormalizeAngle(Vector2 angle)
    {
        if (angle.x > 180.0f) angle.x -= 360.0f;
        if (angle.x < -180.0f) angle.x += 360.0f;
        if (angle.y > 180.0f) angle.y -= 360.0f;
        if (angle.y < -180.0f) angle.y += 360.0f;

        return angle;
    }

    struct RecoilData {
        std::array<float, 4> RecoilProperties;
        std::array<float, 4> NewRecoilOverride;
    };

    std::unordered_map<std::string, RecoilData> recoilMap = {
        {("rifle_ak"), {{-2, 8, -4, -30}, {1.5, 2.5, -2.5, -3.5}}},
        {("rifle_ak_ice"), {{-2, 8, -4, -30}, {1.5, 2.5, -2.5, -3.5}}},
        {("rifle_ak_diver"), {{-2, 8, -4, -30}, {1.5, 2.5, -2.5, -3.5}}},
        {("rifle_ak_med"), {{-2, 8, -4, -30}, {1.5, 2.5, -2.5, -3.5}}},
        {("rifle_lr300"), {{-1, 5, -2.5, -12}, {-0.5, 0.5, -2, -3}}},
        {("smg_2"), {{-1.5, 10, -2, -15}, {-1, 1, -1.5, -2}}},
        {("revolver_hc"), {{-2, 2, -15, -16}, {0, 0, 0, 0}}},
        {("rifle_sks"), {{-1, 1, -5, -6}, {-0.3, 0.3, -3, -3.5}}},
        {("t1_smg"), {{-1.5, 10, -2, -15}, {-1, 1, -2, -2.5}}},
        {("pistol_python"), {{-2, 2, -15, -16}, {0, 0, 0, 0}}},
        {("pistol_semiauto"), {{-2, 2, -6, -8}, {-1, 1, -2, -2.5}}},
        {("shotgun_m4"), {{2, 4, -7, -10}, {0, 0, 0, 0}}},
        {("lmg_m249"), {{-1, 1, -5, -6}, {1.25, 2.25, -3, -4}}},
        {("rifle_m39"), {{-1.5, 1.5, -5, -7}, {1.5, 2.5, -3, -4}}},
        {("rifle_semiauto"), {{-1, 1, -5, -6}, {-0.5, 0.5, -2, -3}}},
        {("rifle_bolt"), {{-4, 4, -2, -3}, {0, 0, 0, 0}}},
        {("rifle_l96"), {{-2, 2, -1, -1.5}, {0, 0, 0, 0}}},
        {("hmlmg"), {{0.5, 0.75, -3, -4}, {-1.25, -2.5, -3, -4}}},
        {("minigun"), {{0, 0, -0.5, -1}, {0, 0, 0, 0}}},
        {("pistol_m92"), {{-1, 1, -7, -8}, {-1, 1, -7, -8}}},
        {("pistol_revolver"), {{-1, 1, -3, -6}, {0, 0, 0, 0}}},
        {("smg_thompson"), {{-1.5, 10, -2, -15}, {-1, 1, -1.5, -2}}},
        {("pistol_prototype17"), {{-1, 1, -2, -2.5}, {0, 0, 0, 0}}},
        {("smg_mp5"), {{-1.25, 6, -2, -10}, {-1, 1, -1, -3}}},
        {("bow_hunting"), {{-3, 3, -3, -6}, {0, 0, 0, 0}}},
        {("crossbow"), {{-3, 3, -3, -6}, {0, 0, 0, 0}}},
        {("bow_compound"), {{-3, 3, -3, -6}, {0, 0, 0, 0}}},
        {("shotgun_pump"), {{4, 8, -10, -14}, {0, 0, 0, 0}}},
        {("pistol_nailgun"), {{-1, 1, -3, -6}, {0, 0, 0, 0}}}
    };

    void Range(float* X, float* Y, float range)
    {
        if (abs((*X)) > range || abs((*Y)) > range)
        {
            if ((*Y) > (*X))
            {
                if ((*Y) > -(*X))
                {
                    (*X) = range * (*X) / (*Y);
                    (*Y) = range;
                }
                else
                {
                    (*Y) = -range * (*Y) / (*X);
                    (*X) = -range;
                }
            }
            else
            {
                if ((*Y) > -(*X))
                {
                    (*Y) = range * (*Y) / (*X);
                    (*X) = range;
                }
                else
                {
                    (*X) = -range * (*X) / (*Y);
                    (*Y) = -range;
                }
            }
        }
    }

    void CalcRadarPoint(Vector3 vOrigin, int& screenx, int& screeny)
    {
        if (!data->LocalPlayer) return;

        Vector3 cameraPos = Camera::GetMainCamera()->GetCameraLocation();
        float dx = vOrigin.x - cameraPos.x;
        float dz = vOrigin.z - cameraPos.z;
        float actualDistance = sqrtf(dx * dx + dz * dz);

        Matrix viewMatrix = Camera::GetMainCamera()->GetViewMatrix().transpose();
        float cameraYaw = atan2f(viewMatrix._31, viewMatrix._33);

        float cosYaw = cosf(cameraYaw);
        float sinYaw = sinf(cameraYaw);

        float x = dx * cosYaw - dz * sinYaw;
        float y = dx * sinYaw + dz * cosYaw;

        int radarX = var::esp::RadarX;
        int radarY = var::esp::RadarY;
        int radarCenterX = radarX + 100;
        int radarCenterY = radarY + 100;
        float radarRadius = 95.0f;
        float maxRange = 150.0f;

        float normalizedDist = (actualDistance / maxRange);
        if (normalizedDist > 1.0f) normalizedDist = 1.0f;

        float dirX = 0.0f, dirY = 0.0f;
        if (actualDistance > 0.1f) {
            dirX = y / actualDistance;  // Swap X and Y to fix orientation
            dirY = -x / actualDistance; // Negate X to correct direction
        }

        float scaledRadius = normalizedDist * radarRadius;
        screenx = radarCenterX + int(dirX * scaledRadius);
        screeny = radarCenterY + int(dirY * scaledRadius);

        float distFromCenter = sqrtf(powf(screenx - radarCenterX, 2) + powf(screeny - radarCenterY, 2));
        if (distFromCenter > radarRadius) {
            float angle = atan2f(screeny - radarCenterY, screenx - radarCenterX);
            screenx = radarCenterX + int(cosf(angle) * radarRadius);
            screeny = radarCenterY + int(sinf(angle) * radarRadius);
        }
    }


    Vector2 RotatePoint(Vector2 radar_pos, Vector2 radar_size, Vector2 LocalLocation, Vector2 TargetLocation)
    {
        auto dx = TargetLocation.x - LocalLocation.x;
        auto dy = TargetLocation.y - LocalLocation.y;

        auto X = -dy;
        auto Y = dx;

        float calculated_range = 34 * 1000;

        Range(&X, &Y, calculated_range);

        int rad_x = (int)radar_pos.x;
        int rad_y = (int)radar_pos.y;

        float r_siz_x = radar_size.x;
        float r_siz_y = radar_size.y;

        int x_max = (int)r_siz_x + rad_x - 5;
        int y_max = (int)r_siz_y + rad_y - 5;

        Vector2 return_value;
        return_value.x = rad_x + ((int)r_siz_x / 2 + int(X / calculated_range * r_siz_x));
        return_value.y = rad_y + ((int)r_siz_y / 2 + int(Y / calculated_range * r_siz_y));

        if (return_value.x > x_max)
            return_value.x = x_max;
        if (return_value.x < rad_x)
            return_value.x = rad_x;
        if (return_value.y > y_max)
            return_value.y = y_max;
        if (return_value.y < rad_y)
            return_value.y = rad_y;

        return return_value;
    }

    void DrawRadar()
    {
        if (!var::esp::Radar) return;
        if (!data->LocalPlayer) return;

        ImVec2 center = ImVec2(var::esp::RadarX + 100, var::esp::RadarY + 100);
        float radius = 100;

        ImVec4 accentColorVec = ImVec4(
            var::esp::VisualsColor[0],
            var::esp::VisualsColor[1],
            var::esp::VisualsColor[2],
            1.0f
        );

        ImU32 innerColor = ImGui::GetColorU32(ImVec4(0.1f, 0.1f, 0.1f, 0.9f));
        ImU32 lineColor = ImGui::GetColorU32(ImVec4(accentColorVec.x, accentColorVec.y, accentColorVec.z, 0.2f));
        ImU32 circleColor = ImGui::GetColorU32(ImVec4(accentColorVec.x, accentColorVec.y, accentColorVec.z, 0.1f));
        ImU32 borderColor = ImGui::GetColorU32(ImVec4(accentColorVec.x, accentColorVec.y, accentColorVec.z, 0.7f));

        ImGui::GetOverlayDrawList()->AddCircleFilled(center, radius, innerColor, 64);

        float time = ImGui::GetTime();
        float pulseStrength = (sinf(time * 2.0f) * 0.15f) + 0.85f;
        ImU32 glowColor = ImGui::GetColorU32(ImVec4(accentColorVec.x, accentColorVec.y, accentColorVec.z, 0.3f * pulseStrength));

        ImGui::GetOverlayDrawList()->AddCircle(center, radius * pulseStrength, glowColor, 64, 2.0f);
        ImGui::GetOverlayDrawList()->AddCircle(center, radius, borderColor, 64, 1.5f);

        std::array<float, 3> rangeCircles = { 0.33f, 0.66f, 1.0f };

        for (int i = 0; i < rangeCircles.size(); ++i)
        {
            float circleRadius = radius * rangeCircles[i];
            ImGui::GetOverlayDrawList()->AddCircle(center, circleRadius, circleColor, 32, 1.0f);
        }

        // Fixed direction labels - these now correspond to real world directions
        const int numLines = 8;
        const char* directions[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };

        for (int i = 0; i < numLines; ++i)
        {
            float angle = (M_PI * 2.0f * i) / numLines;
            ImVec2 start = ImVec2(center.x + cosf(angle) * (radius * 0.1f), center.y + sinf(angle) * (radius * 0.1f));
            ImVec2 end = ImVec2(center.x + cosf(angle) * radius, center.y + sinf(angle) * radius);
            ImGui::GetOverlayDrawList()->AddLine(start, end, lineColor, 1.0f);

            ImVec2 textPos = ImVec2(
                center.x + cosf(angle) * (radius * 1.1f) - ImGui::CalcTextSize(directions[i]).x / 2,
                center.y + sinf(angle) * (radius * 1.1f) - ImGui::CalcTextSize(directions[i]).y / 2
            );

            // Add text with simple black outline
            ImGui::GetOverlayDrawList()->AddText(ImVec2(textPos.x + 1, textPos.y + 1), IM_COL32(0, 0, 0, 255), directions[i]);
            ImGui::GetOverlayDrawList()->AddText(textPos, lineColor, directions[i]);
        }

        // Get player's rotation angle from the camera matrix
        Matrix viewMatrix = Camera::GetMainCamera()->GetViewMatrix().transpose();
        float cameraYaw = atan2f(viewMatrix._31, viewMatrix._33);

        // This rotation needs to be inverted to match the game's coordinate system
        cameraYaw = -cameraYaw;

        float dirX = cosf(cameraYaw);
        float dirY = sinf(cameraYaw);

        float coneWidth = 0.3f;

        ImDrawList* drawList = ImGui::GetOverlayDrawList();
        drawList->PathClear();
        drawList->PathLineTo(center);

        // Draw the vision cone
        const int segments = 12;
        float stepAngle = coneWidth * 2.0f / segments;

        for (int i = 0; i <= segments; i++) {
            float segmentAngle = cameraYaw - coneWidth + stepAngle * i;
            float x = center.x + cosf(segmentAngle) * radius;
            float y = center.y + sinf(segmentAngle) * radius;
            drawList->PathLineTo(ImVec2(x, y));
        }

        drawList->PathFillConvex(ImGui::GetColorU32(ImVec4(
            accentColorVec.x, accentColorVec.y, accentColorVec.z, 0.15f * pulseStrength
        )));

        // Draw vision cone lines
        ImU32 beamColor = ImGui::GetColorU32(ImVec4(
            accentColorVec.x, accentColorVec.y, accentColorVec.z, 0.5f * pulseStrength
        ));

        ImVec2 leftBeam = ImVec2(
            center.x + cosf(cameraYaw - coneWidth) * radius,
            center.y + sinf(cameraYaw - coneWidth) * radius
        );

        ImVec2 rightBeam = ImVec2(
            center.x + cosf(cameraYaw + coneWidth) * radius,
            center.y + sinf(cameraYaw + coneWidth) * radius
        );

        drawList->AddLine(center, leftBeam, beamColor, 1.5f);
        drawList->AddLine(center, rightBeam, beamColor, 1.5f);

        // Draw local player
        float playerCircleRadius = 4.0f;
        ImU32 playerColor = ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        ImGui::GetOverlayDrawList()->AddCircleFilled(center, playerCircleRadius, playerColor, 12);

        int playersDisplayed = 0;

        for (auto& player : esp->player_list) {
            if (!player.ptr || player.ptr == data->LocalPlayer) continue;
            if (IsOnMyTeam(player.ptr) && var::esp::TeamCheck) continue;

            if (!data->LocalPlayer) continue;
            
            PlayerFlags flags = player.ptr->playerFlags();
            uint32_t flagsValue = static_cast<uint32_t>(flags);
            bool isSleeping = (flagsValue & static_cast<uint32_t>(PlayerFlags::Sleeping));
            bool isWounded = (flagsValue & static_cast<uint32_t>(PlayerFlags::Wounded));
            
            auto displayNamePtr = player.ptr->_displayName();
            bool isScientist = false;
            if (displayNamePtr) {
                try {
                    std::string displayName = displayNamePtr->Get();
                    isScientist = displayName.find(oxorany("scientist")) != std::string::npos ||
                                  displayName.find(oxorany("Scientist")) != std::string::npos;
                } catch (...) {}
            }

            if ((var::esp::SkipSleepers && isSleeping) ||
                (var::esp::SkipKnocked && isWounded) ||
                (isScientist && !var::esp::show_scientists)) continue;

            Vector3 playerPos;
            bool validPosition = false;

            const int bonesToTry[] = { 47, 48, head, 0 };
            for (int boneIndex : bonesToTry) {
                playerPos = player.ptr->GetBoneLocation(boneIndex);
                if (!playerPos.empty() && !playerPos.Zero()) {
                    validPosition = true;
                    break;
                }
            }

            if (!validPosition) {
                playerPos = player.position;
                if (playerPos.empty() || playerPos.Zero()) continue;
            }

            int screenX, screenY;
            CalcRadarPoint(playerPos, screenX, screenY);

            Vector3 localPlayerPos = data->LocalPlayer->GetBoneLocation(0);
            float distToPlayer = localPlayerPos.distance(playerPos);
            float dotSize = 5.0f;

            ImColor playerColor;

            if (isSleeping) {
                playerColor = ImColor(var::esp::SleeperColor[0], var::esp::SleeperColor[1], var::esp::SleeperColor[2], 1.0f);
            }
            else if (isWounded) {
                playerColor = ImColor(var::esp::WoundedColor[0], var::esp::WoundedColor[1], var::esp::WoundedColor[2], 1.0f);
            }
            else if (isScientist) {
                playerColor = ImColor(var::esp::ScientistColor[0], var::esp::ScientistColor[1], var::esp::ScientistColor[2], 1.0f);
            }
            else {
                playerColor = ImColor(var::esp::VisualsColor[0], var::esp::VisualsColor[1], var::esp::VisualsColor[2], 1.0f);
            }

            ImGui::GetOverlayDrawList()->AddCircleFilled(
                ImVec2((float)screenX, (float)screenY),
                dotSize,
                playerColor,
                8
            );

            float glowPulse = sinf(time * 3.0f + distToPlayer * 0.05f) * 0.7f;
            ImGui::GetOverlayDrawList()->AddCircle(
                ImVec2((float)screenX, (float)screenY),
                dotSize + 1.0f + glowPulse,
                ImGui::GetColorU32(ImVec4(playerColor.Value.x, playerColor.Value.y, playerColor.Value.z, 0.5f * pulseStrength)),
                8,
                1.0f
            );

            if (var::esp::usernames_radar) {
                auto displayNamePtr = player.ptr->_displayName();
                if (displayNamePtr) {
                    try {
                        std::string displayName = displayNamePtr->Get();
                        ImVec2 nameSize = ImGui::CalcTextSize(displayName.c_str());
                        ImVec2 namePos = ImVec2((float)screenX - nameSize.x / 2, (float)screenY - dotSize - nameSize.y - 2);

                        // Use simple black outline for text
                        drawList->AddText(ImVec2(namePos.x + 1, namePos.y + 1), IM_COL32(0, 0, 0, 255), displayName.c_str());
                        drawList->AddText(namePos, ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 1.0f)), displayName.c_str());
                    } catch (...) {}
                }
            }

            if (var::esp::distance_radar) {
                int distance = static_cast<int>(distToPlayer);
                std::string distText = std::to_string(distance) + oxorany("m");
                ImVec2 distSize = ImGui::CalcTextSize(distText.c_str());
                ImVec2 distPos = ImVec2((float)screenX - distSize.x / 2, (float)screenY + dotSize + 2);

                // Use simple black outline for text
                drawList->AddText(ImVec2(distPos.x + 1, distPos.y + 1), IM_COL32(0, 0, 0, 255), distText.c_str());
                drawList->AddText(distPos, ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 1.0f)), distText.c_str());
            }

            playersDisplayed++;
        }

        std::string debugText = oxorany("Players: ") + std::to_string(playersDisplayed);
        ImVec2 textPos = ImVec2(var::esp::RadarX + 5, var::esp::RadarY + radius * 2 + 5);
        drawList->AddText(ImVec2(textPos.x + 1, textPos.y + 1), IM_COL32(0, 0, 0, 255), debugText.c_str());
        drawList->AddText(textPos, ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 1.0f)), debugText.c_str());
    }

    void Run() {
        DrawList = ImGui::GetOverlayDrawList();
        if (!DrawList) return;

        // Apply external FOV changer if enabled
        if (var::esp::UseExternalFOV) {
            FovChanger(var::esp::ExternalFOV);
        }
        
        // Apply culling ESP if enabled
        EnableCullingESP(var::esp::CullingESP);
        
        // Apply bright night if enabled
        BrightNight(var::esp::exploits::bright_night);
        
        // Handle freecam toggle and update
        if (var::esp::exploits::freecam) {
            ToggleFreeCamera();
            UpdateFreeCamera();
        }
        
        // Apply adjustable recoil
        if (data->LocalPlayer && var::esp::exploits::adjustable_recoil != 100.0f) {
            auto heldItem = data->LocalPlayer->GetHeldItem();
            if (heldItem && Valid((uintptr_t)heldItem)) {
                AdjustableRecoil(heldItem, var::esp::exploits::adjustable_recoil);
            }
        }

        if (var::menu::Watermark) {
            auto watermark = oxorany("firox base | @trueskyf1337 | firox.lol Rust | Developer");
            auto fps_text = std::format(" | FPS: {:.1f}", ImGui::GetIO().Framerate);
            std::string full_text = watermark + fps_text;
            auto full_text_size = ImGui::CalcTextSize(full_text.c_str());
            ImVec2 rect_min(6, 9), rect_max(6 + full_text_size.x + 12, 9 + full_text_size.y + 8);
            DrawList->AddRectFilled(rect_min, ImVec2(rect_max.x, rect_min.y + 2), ImColor(178, 102, 255));
            DrawList->AddRectFilled(ImVec2(rect_min.x, rect_min.y + 2), rect_max, ImColor(15, 15, 15));
            DrawList->AddText(ImVec2(rect_min.x + 6, rect_min.y + 4), ImColor(255, 255, 255, 255), full_text.c_str());
        }

        constexpr uint32_t SLEEPING_FLAG = static_cast<uint32_t>(PlayerFlags::Sleeping);
        constexpr uint32_t WOUNDED_FLAG = static_cast<uint32_t>(PlayerFlags::Wounded);

        // Limit ESP rendering to prevent FPS drain
        constexpr int MAX_ESP_ENTITIES = 50;
        const float MAX_ESP_DISTANCE = var::esp::MaxDistance; // Cache once, don't update in loop
        constexpr int MAX_SKELETONS_PER_FRAME = 200; // Increased from 8 to handle many players
        
        int entitiesRendered = 0;
        int skeletonCount = 0;
        auto* camera = Camera::GetMainCamera();
        if (!camera || !data->LocalPlayer) return;
        
        // Cache local player position - only calculate once
        Vector3 localPlayerPos = data->LocalPlayer->GetBoneLocation(0);
        if (localPlayerPos.empty() || localPlayerPos.Zero()) return;

        auto now = std::chrono::steady_clock::now();
        
        // Clean dead players EVERY frame for immediate removal
        {
            for (auto it = esp->cached_data.begin(); it != esp->cached_data.end();) {
                // Aggressive validation - check model AND bone location
                bool isValidPlayer = false;
                if (it->first && Valid((uintptr_t)it->first)) {
                    try {
                        auto playerModel = it->first->model();
                        if (playerModel && Valid((uintptr_t)playerModel)) {
                            Vector3 testPos = it->first->GetBoneLocation(0);
                            if (!testPos.empty() && !testPos.Zero()) {
                                isValidPlayer = true;
                            } else {
                                // Try head bone as fallback
                                testPos = it->first->GetBoneLocation(47);
                                if (!testPos.empty() && !testPos.Zero()) {
                                    isValidPlayer = true;
                                }
                            }
                        }
                    } catch (...) {
                        // Player is invalid/dead
                    }
                }
                
                // Remove immediately if player is dead OR cache expired
                if (!isValidPlayer || !IsCacheValid(it->second, now)) {
                    it = esp->cached_data.erase(it);
                } else {
                    ++it;
                }
            }
            esp->last_cache_clear = now;
        }

        // Thread-safe access to player_list
        std::vector<ESP::PlayerList> local_player_list;
        {
            std::lock_guard<std::mutex> lock(esp->player_list_mutex);
            local_player_list = esp->player_list;
        }

        // Filter out dead players IMMEDIATELY before processing (removes delay)
        std::vector<ESP::PlayerList> alive_players;
        alive_players.reserve(local_player_list.size());
        
        for (const auto& player : local_player_list) {
            if (!player.ptr || !Valid((uintptr_t)player.ptr)) {
                // Remove from cache if invalid
                esp->cached_data.erase(player.ptr);
                continue;
            }
            
            // AGGRESSIVE dead player detection - check EVERY frame with multiple methods
            bool isPlayerDead = false;
            try {
                // Method 1: Check model pointer (dead players have null model)
                auto playerModel = player.ptr->model();
                if (!playerModel || !Valid((uintptr_t)playerModel)) {
                    isPlayerDead = true;
                } else {
                    // Method 2: Check pelvis bone (dead players return empty/zero)
                    Vector3 testBone = player.ptr->GetBoneLocation(0);
                    if (testBone.empty() || testBone.Zero()) {
                        // Method 3: Try head bone as fallback
                        testBone = player.ptr->GetBoneLocation(47);
                        if (testBone.empty() || testBone.Zero()) {
                            isPlayerDead = true;
                        }
                    }
                    
                    // Method 4: Additional check - try to get display name (dead players often fail)
                    if (!isPlayerDead) {
                        try {
                            auto displayNamePtr = player.ptr->_displayName();
                            if (!displayNamePtr) {
                                isPlayerDead = true; // Dead players lose display name
                            }
                        } catch (...) {
                            // If we can't get display name, player might be dead
                            // But don't mark as dead just from this - bone check is more reliable
                        }
                    }
                }
            } catch (...) {
                isPlayerDead = true;
            }
            
            // Remove dead players immediately from cache AND player_list
            if (isPlayerDead) {
                esp->cached_data.erase(player.ptr);
                // Remove from player_list immediately (thread-safe) - use iterator loop for safety
                {
                    std::lock_guard<std::mutex> lock(esp->player_list_mutex);
                    for (auto it = esp->player_list.begin(); it != esp->player_list.end();) {
                        if (it->ptr == player.ptr) {
                            it = esp->player_list.erase(it);
                            break; // Found and removed, exit loop
                        } else {
                            ++it;
                        }
                    }
                }
                continue; // Skip dead players - don't add to alive_players
            }
            
            // Player is alive - add to alive list
            alive_players.push_back(player);
        }
        
        // Process only alive players
        for (size_t idx = 0; idx < alive_players.size(); ++idx) {
            if (entitiesRendered >= MAX_ESP_ENTITIES) break;
            
            const auto& player = alive_players[idx];
            
            // Fast validation - check cache first to avoid redundant lookups
            auto cacheIt = esp->cached_data.find(player.ptr);
            bool hasValidCache = (cacheIt != esp->cached_data.end() && IsCacheValid(cacheIt->second, now) && cacheIt->second.isValid);
            
            if (!hasValidCache) {
                // Fix bone flicker only for new/uncached players
                ReduceBoneFlicker(player.ptr);
            }

            // Update positions more frequently to prevent lag, but still use cache for expensive operations
            ESP::CachedPlayerData* cached = nullptr;
            if (hasValidCache) {
                cached = &cacheIt->second;
                // Update positions every 4ms for responsive ESP (don't wait for cache expiry)
                auto timeSinceUpdate = std::chrono::duration_cast<std::chrono::milliseconds>(now - cached->lastUpdate).count();
                if (timeSinceUpdate >= 4) {
                    // Update position when cache is half-expired for better responsiveness
                    Vector3 freshRootPos = player.ptr->GetBoneLocation(0);
                    if (!freshRootPos.empty() && !freshRootPos.Zero()) {
                        cached->rootPos = freshRootPos;
                        cached->distance = localPlayerPos.distance(freshRootPos);
                        cached->lastUpdate = now;
                        
                        // Update head position and screen position
                        cached->headPos = player.ptr->GetBoneLocation(47);
                        if (!cached->headPos.empty() && !cached->headPos.Zero()) {
                            cached->isOnScreen = camera->WorldToScreen(cached->headPos, cached->headScreenPos);
                        } else {
                            // Head bone invalid - player might be dead, remove immediately
                            esp->cached_data.erase(player.ptr);
                            continue;
                        }
                        
                        // Update bounds more frequently for moving players
                        cached->bounds = player.ptr->GetBounds(4);
                    } else {
                        // Root bone invalid - player is dead, remove immediately
                        esp->cached_data.erase(player.ptr);
                        continue;
                    }
                }
                // Skip if cached as invalid or off-screen
                if (!cached->isValid || !cached->isOnScreen || cached->distance > MAX_ESP_DISTANCE) continue;
            } else {
                // Calculate and cache new data
                ESP::CachedPlayerData newCache;
                newCache.lastUpdate = now;
                
                // Get root position
                newCache.rootPos = player.ptr->GetBoneLocation(0);
                if (newCache.rootPos.empty() || newCache.rootPos.Zero()) continue;
                
                // Calculate distance early
                newCache.distance = localPlayerPos.distance(newCache.rootPos);
                if (newCache.distance > MAX_ESP_DISTANCE) continue;
                
                // Get flags
                newCache.flags = static_cast<uint32_t>(player.ptr->playerFlags());
                bool isSleeping = newCache.flags & SLEEPING_FLAG;
                bool isWounded = newCache.flags & WOUNDED_FLAG;
                
                // Skip filtered players
                if ((IsOnMyTeam(player.ptr) && var::esp::TeamCheck) ||
                    (var::esp::SkipSleepers && isSleeping) ||
                    (var::esp::SkipKnocked && isWounded)) continue;
                
                // Get display name
                auto displayNamePtr = player.ptr->_displayName();
                if (!displayNamePtr) continue;
                
                try {
                    newCache.displayName = displayNamePtr->Get();
                    newCache.isScientist = (newCache.displayName.find(oxorany("scientist")) != std::string::npos ||
                                           newCache.displayName.find(oxorany("Scientist")) != std::string::npos);
                } catch (...) {
                    continue;
                }
                
                // Get bounds
                newCache.bounds = player.ptr->GetBounds(4);
                if (newCache.bounds.left == FLT_MAX || newCache.bounds.right == FLT_MIN ||
                    newCache.bounds.top == FLT_MAX || newCache.bounds.bottom == FLT_MIN) continue;
                
                // Get head position and screen position
                newCache.headPos = player.ptr->GetBoneLocation(47);
                if (newCache.headPos.empty() || newCache.headPos.Zero()) continue;
                
                newCache.isOnScreen = camera->WorldToScreen(newCache.headPos, newCache.headScreenPos);
                if (!newCache.isOnScreen) continue;
                
                newCache.isValid = true;
                
                // Store in cache (limit cache size)
                if (esp->cached_data.size() >= ESP::MAX_CACHE_SIZE) {
                    // Remove oldest entry
                    auto oldest = esp->cached_data.begin();
                    for (auto it = esp->cached_data.begin(); it != esp->cached_data.end(); ++it) {
                        if (it->second.lastUpdate < oldest->second.lastUpdate) {
                            oldest = it;
                        }
                    }
                    esp->cached_data.erase(oldest);
                }
                esp->cached_data[player.ptr] = newCache;
                cached = &esp->cached_data[player.ptr];
            }
            
            // Always get fresh bounds - they change with player movement/rotation and cause visible lag
            BasePlayer::bounds_t PlayerBound = player.ptr->GetBounds(4);
            if (PlayerBound.left == FLT_MAX || PlayerBound.right == FLT_MIN ||
                PlayerBound.top == FLT_MAX || PlayerBound.bottom == FLT_MIN) continue;
            
            // Use cached data
            const auto& rootPos = cached->rootPos;
            const auto& headPos = cached->headPos;
            const auto& screenPos = cached->headScreenPos;
            const float distanceToPlayer = cached->distance;
            const bool isSleeping = cached->flags & SLEEPING_FLAG;
            const bool isWounded = cached->flags & WOUNDED_FLAG;
            const bool isScientist = cached->isScientist;
            const std::string& displayName = cached->displayName;
            
            float distanceToCenter = DistanceToCenter(screenPos);
            
            ImU32 EspColor = isSleeping ?
                ImColor(var::esp::SleeperColor[0], var::esp::SleeperColor[1], var::esp::SleeperColor[2], 1.0f) :
                isWounded ?
                ImColor(var::esp::WoundedColor[0], var::esp::WoundedColor[1], var::esp::WoundedColor[2], 1.0f) :
                isScientist ?
                ImColor(var::esp::ScientistColor[0], var::esp::ScientistColor[1], var::esp::ScientistColor[2], 1.0f) :
                ImColor(var::esp::VisualsColor[0], var::esp::VisualsColor[1], var::esp::VisualsColor[2], 1.0f);

            if (var::esp::Box) DrawBox(PlayerBound, EspColor, var::esp::Outlined);
            if (var::esp::CornerBox) DrawCorneredBox(PlayerBound, EspColor, var::esp::Outlined);
            if (var::esp::Name) DrawPlayerName(PlayerBound, displayName, EspColor);
            
            float currentYOffset = 0.0f;
            const float lineSpacing = 14.0f;
            
            if (var::esp::Distance) {
                DrawDistance(PlayerBound, distanceToPlayer, EspColor, currentYOffset);
                currentYOffset += lineSpacing;
            }
            
            if (var::esp::Weapon) {
                auto heldItem = player.ptr->GetHeldItem();
                if (heldItem) {
                    try {
                        DrawWeaponName(PlayerBound, heldItem->get_short_name(), EspColor, currentYOffset);
                        currentYOffset += lineSpacing;
                    } catch (...) {}
                }
            }

            if (var::esp::Skeleton && !isSleeping && !isWounded) {
                try {
                    if (skeletonCount >= MAX_SKELETONS_PER_FRAME) continue;
                    
                    // Use EXACT same distance check as box - no additional restrictions
                    // Boxes render if distanceToPlayer <= MAX_ESP_DISTANCE, so skeletons should too
                    if (distanceToPlayer > MAX_ESP_DISTANCE) continue;
                    
                    // Remove screen margin check - let GetValidBones handle it
                    // This ensures skeletons render at the same distances as boxes
                    
                    auto validBones = player.ptr->GetValidBones();
                    // Reduced minimum bone requirement for far distances
                    // If box can render, skeleton should be able to render with at least 2 bones
                    if (!validBones.empty() && validBones.size() >= 2) {
                        DrawSkeleton(validBones, EspColor, var::esp::Outlined);
                        skeletonCount++;
                    }
                } catch (...) {}
            }

            if (var::esp::HeadCircle) {
                float headCircleRadius = (var::esp::HeadCircleSize * (PlayerBound.bottom - PlayerBound.top)) * 0.005f;
                if (headCircleRadius > 0 && headCircleRadius < 1000) {
                    ImVec2 screenPosIm(screenPos.x, screenPos.y);
                    if (var::esp::Outlined) {
                        DrawList->AddCircle(screenPosIm, headCircleRadius + 1.0f, IM_COL32(0, 0, 0, 255));
                        DrawList->AddCircle(screenPosIm, headCircleRadius - 1.0f, IM_COL32(0, 0, 0, 255));
                    }
                    DrawList->AddCircle(screenPosIm, headCircleRadius, EspColor);
                }
            }
            
            // Health Bar ESP (from rust test 2)
            if (var::esp::HealthBar && distanceToPlayer <= var::esp::HealthBarDistance) {
                try {
                    // Get player health (offset may need adjustment)
                    float playerHealth = 100.0f; // Default, try to read actual health
                    // Note: Health offset is typically around 0x224 in BasePlayer
                    // You may need to add a GetHealth() method to BasePlayer class
                    DrawHealthBar(PlayerBound, playerHealth, 100.0f);
                } catch (...) {}
            }
            
            // Snaplines (from rust test 2)
            if (var::esp::Snaplines) {
                DrawSnaplines(screenPos, EspColor);
            }

            entitiesRendered++;
        }
        
        // Draw Crosshair (from rust test 2) - render once, not per player
        if (var::esp::Crosshair) {
            DrawCrosshair();
        }
        
        // Always render FOV, Radar, and FOV Arrows regardless of player count
        if (var::aim::fovvisible) RenderFOVCircle(var::aim::fovsize, var::aim::fovvisible);
        if (var::esp::Radar) DrawRadar();
        if (var::esp::fovarrows) RenderFOVArrows();
    }

    void AimbotLoop() {
        DrawList = ImGui::GetOverlayDrawList();
        if (!DrawList) return;

        auto* camera = Camera::GetMainCamera();
        if (!camera || !data->LocalPlayer) return;

        static BasePlayer* currentTarget = nullptr;
        static float targetLockTime = 0.0f;
        const Vector2 screenCenter(Backend::width * 0.5f, Backend::height * 0.5f);
        
        struct TargetInfo {
            BasePlayer* player;
            float screenDistance;
            float worldDistance;
            Vector3 bonePos;
        };
        
        std::vector<TargetInfo> validTargets;
        std::string WeaponNameReal = "";
        
        if (data->LocalPlayer) {
            auto heldItem = data->LocalPlayer->GetHeldItem();
            if (heldItem) {
                try {
                    WeaponNameReal = heldItem->get_short_name();
                } catch (...) {}
            }
        }
        
        constexpr uint32_t SLEEPING_FLAG = static_cast<uint32_t>(PlayerFlags::Sleeping);
        constexpr uint32_t WOUNDED_FLAG = static_cast<uint32_t>(PlayerFlags::Wounded);
        Vector3 localPlayerPos = data->LocalPlayer->GetBoneLocation(0);
        if (localPlayerPos.empty() || localPlayerPos.Zero()) return;

        // Find all valid targets and score them
        for (auto& potentialTarget : esp->player_list) {
            if (!potentialTarget.ptr || (IsOnMyTeam(potentialTarget.ptr) && var::esp::TeamCheck)) continue;

            uint32_t flags = static_cast<uint32_t>(potentialTarget.ptr->playerFlags());
            if ((var::esp::SkipSleepers && (flags & SLEEPING_FLAG)) ||
                (var::esp::SkipKnocked && (flags & WOUNDED_FLAG))) continue;

            Vector3 bonePos = potentialTarget.ptr->GetBoneLocation(47);
            if (bonePos.empty() || bonePos.Zero()) continue;
            
            Vector2 screenPos;
            if (!camera->WorldToScreen(bonePos, screenPos)) continue;
            
            float screenDistance = DistanceToCenter(screenPos);
            if (!IsInFOV(screenPos, var::aim::fovsize, screenCenter)) continue;
            
            float worldDistance = localPlayerPos.distance(bonePos);
            if (worldDistance > 500.0f) continue; // Max aimbot range
            
            validTargets.push_back({ potentialTarget.ptr, screenDistance, worldDistance, bonePos });
        }

        // Sort targets by priority: closest to crosshair first, then by world distance
        std::sort(validTargets.begin(), validTargets.end(), [](const TargetInfo& a, const TargetInfo& b) {
            // Prioritize closest to crosshair, but also consider world distance
            float scoreA = a.screenDistance + (a.worldDistance * 0.01f);
            float scoreB = b.screenDistance + (b.worldDistance * 0.01f);
            return scoreA < scoreB;
        });

        BasePlayer* visibleTarget = validTargets.empty() ? nullptr : validTargets[0].player;

        // Draw target line if we have a target
        if (visibleTarget) {
            Vector3 targetHeadPos = visibleTarget->GetBoneLocation(47);
            if (targetHeadPos.empty() || targetHeadPos.Zero()) {
                visibleTarget = nullptr;
            } else {
                if (var::aim::Prediction && data->LocalPlayer) {
                    try {
                        auto model = tRead<uintptr_t>(visibleTarget->Address() + O::BasePlayer::PlayerModel);
                        if (model) {
                            auto velocity = tRead<Vector3>(model + O::PlayerModel::new_velocity);
                            Vector3 cameraPos = camera->GetCameraLocation();
                            targetHeadPos = Prediction(cameraPos, velocity, targetHeadPos, WeaponNameReal.c_str(), visibleTarget);
                        }
                    } catch (...) {}
                }

                Vector2 targetScreenPos;
                if (camera->WorldToScreen(targetHeadPos, targetScreenPos) &&
                    IsInFOV(targetScreenPos, var::aim::fovsize, screenCenter) &&
                    var::aim::targetline) {
                    ImGui::GetOverlayDrawList()->AddLine(
                        ImVec2(screenCenter.x, screenCenter.y),
                        ImVec2(targetScreenPos.x, targetScreenPos.y),
                        ImColor(var::esp::VisualsColor[0], var::esp::VisualsColor[1], var::esp::VisualsColor[2], 1.0f)
                    );
                }
            }
        }

        // Handle aiming when aim key is pressed
        if (var::aim::Enable && GetAsyncKeyState(var::aim::Key) & 0x8000) {
            // Target locking: keep current target if it's still valid and close
            bool shouldLockTarget = false;
            if (currentTarget && visibleTarget == currentTarget) {
                Vector3 currentBonePos = currentTarget->GetBoneLocation(47);
                if (!currentBonePos.empty() && !currentBonePos.Zero()) {
                    Vector2 currentScreenPos;
                    if (camera->WorldToScreen(currentBonePos, currentScreenPos) &&
                        IsInFOV(currentScreenPos, var::aim::fovsize * 1.5f, screenCenter)) {
                        shouldLockTarget = true;
                    }
                }
            }
            
            if (!shouldLockTarget) {
                currentTarget = visibleTarget;
                targetLockTime = 0.0f;
            }

            if (currentTarget && data->LocalPlayer) {
                Vector3 targetHeadPos = currentTarget->GetBoneLocation(47);
                if (targetHeadPos.empty() || targetHeadPos.Zero()) {
                    currentTarget = nullptr;
                    return;
                }

                if (var::aim::Prediction) {
                    try {
                        auto model = tRead<uintptr_t>(currentTarget->Address() + O::BasePlayer::PlayerModel);
                        if (model) {
                            auto velocity = tRead<Vector3>(model + O::PlayerModel::new_velocity);
                            Vector3 cameraPos = camera->GetCameraLocation();
                            targetHeadPos = Prediction(cameraPos, velocity, targetHeadPos, WeaponNameReal.c_str(), currentTarget);
                        }
                    } catch (...) {}
                }

                Vector2 targetScreenPos;
                if (camera->WorldToScreen(targetHeadPos, targetScreenPos) &&
                    IsInFOV(targetScreenPos, var::aim::fovsize * 1.5f, screenCenter)) {

                    // Use camera position for more accurate angle calculation
                    Vector3 cameraPos = camera->GetCameraLocation();
                    Vector2 angle = CalculateAngle(cameraPos, targetHeadPos);
                    
                    // Clamp angles to prevent snapping too far
                    constexpr float MAX_ANGLE_DELTA = 180.0f;
                    Vector2 currentOffset(data->LocalPlayer->GetInputOffset().x, data->LocalPlayer->GetInputOffset().y);
                    Vector2 delta = NormalizeAngle(angle - currentOffset);
                    
                    if (fabs(delta.x) > MAX_ANGLE_DELTA || fabs(delta.y) > MAX_ANGLE_DELTA) {
                        return; // Don't snap if angle is too large
                    }

                    if (!var::aim::silentaim && !var::aim::Smoothness) {
                        data->LocalPlayer->SetInputOffset(Vector3(angle.x, angle.y, 0.0f));
                    }
                    else if (var::aim::silentaim) {
                        auto eyes = data->LocalPlayer->GetEyes();
                        if (eyes) {
                            eyes->SetBodyRotation(ToQuat(Vector3(angle.x, angle.y, 0.0f)));
                        }
                    }
                    else if (!var::aim::silentaim && var::aim::Smoothness) {
                        // Improved exponential smoothing
                        Vector2 normCurrentAngle = NormalizeAngle(currentOffset);
                        Vector2 normTargetAngle = NormalizeAngle(angle);
                        Vector2 deltaAngle = NormalizeAngle(normTargetAngle - normCurrentAngle);
                        
                        // Exponential interpolation for smoother movement
                        float smoothFactor = (0.01f > (1.0f / (var::aim::Smooth + 0.1f))) ? 0.01f : (1.0f / (var::aim::Smooth + 0.1f));
                        Vector2 smoothedAngle = normCurrentAngle + deltaAngle * smoothFactor;
                        
                        data->LocalPlayer->SetInputOffset(Vector3(smoothedAngle.x, smoothedAngle.y, 0.0f));
                    }
                } else {
                    // Target went out of FOV, release lock
                    currentTarget = nullptr;
                }
            }
        }
        else {
            currentTarget = nullptr;
            targetLockTime = 0.0f;
        }

        auto Movement = tRead<uintptr_t>(reinterpret_cast<uintptr_t>(data->LocalPlayer) + O::BasePlayer::PlayerMovement);

        if (var::esp::exploits::spiderman && data->LocalPlayer) {
            tWrite<float>(Movement + 0x108, 0.0f);
        }

        if (var::esp::exploits::fake_admin || var::esp::exploits::thirdperson) {
            auto playerFlags = tRead<int>(reinterpret_cast<uintptr_t>(data->LocalPlayer) + O::BasePlayer::playerFlags);
            if (playerFlags != 64 && playerFlags != 16) {
                if (var::esp::exploits::fake_admin && playerFlags != 4) {
                    tWrite<int>(reinterpret_cast<uintptr_t>(data->LocalPlayer) + O::BasePlayer::playerFlags, 4);
                }
                if (var::esp::exploits::thirdperson && playerFlags != 1024) {
                    tWrite<int>(reinterpret_cast<uintptr_t>(data->LocalPlayer) + O::BasePlayer::playerFlags, 1024);
                }
            }
        }
    }

    void WorldEsp() {
        if (var::esp::world::enable || var::esp::deployables::enable) {
            bool hasPlayers = false;

            for (auto& player : esp->player_list) {
                hasPlayers = true;

                for (auto& entity : esp->data_list) {
                    if (var::esp::world::enable) {
                        if (entity.gamebuff.find(oxorany("bear.prefab")) != std::string::npos && var::esp::world::bear) {
                            std::string item_string = oxorany("Bear");
                            Vector3 itemPos = entity.player->GetBoneLocation(0);
                            DrawAnimalESP(itemPos, item_string, ImColor(255, 255, 255), ImColor(77, 50, 25));
                        }

                        if (entity.gamebuff.find(oxorany("boar.prefab")) != std::string::npos && var::esp::world::boar) {
                            std::string item_string = oxorany("Boar");
                            Vector3 itemPos = entity.player->GetBoneLocation(0);
                            DrawAnimalESP(itemPos, item_string, ImColor(255, 255, 255), ImColor(33, 22, 11));
                        }

                        if (entity.gamebuff.find(oxorany("deer.prefab")) != std::string::npos && var::esp::world::deer) {
                            std::string item_string = oxorany("Deer");
                            Vector3 itemPos = entity.player->GetBoneLocation(0);
                            DrawAnimalESP(itemPos, item_string, ImColor(255, 255, 255), ImColor(122, 89, 56));
                        }

                        if (entity.gamebuff.find(oxorany("snake.entity.prefab")) != std::string::npos && var::esp::world::snake) {
                            std::string item_string = oxorany("Snake");
                            Vector3 itemPos = entity.player->GetBoneLocation(0);
                            DrawAnimalESP(itemPos, item_string, ImColor(255, 255, 255), ImColor(0, 255, 0));
                        }

                        if (entity.gamebuff.find(oxorany("shark.prefab")) != std::string::npos && var::esp::world::shark) {
                            std::string item_string = oxorany("Shark");
                            Vector3 itemPos = entity.player->GetBoneLocation(0);
                            DrawAnimalESP(itemPos, item_string, ImColor(255, 255, 255), ImColor(74, 72, 71));
                        }

                        if (entity.gamebuff.find(oxorany("wolf.prefab")) != std::string::npos && var::esp::world::wolf) {
                            std::string item_string = oxorany("Wolf");
                            Vector3 itemPos = entity.player->GetBoneLocation(0);
                            DrawAnimalESP(itemPos, item_string, ImColor(255, 255, 255), ImColor(138, 138, 138));
                        }

                        if (entity.gamebuff.find(oxorany("ridablehorse")) != std::string::npos && var::esp::world::horse) {
                            std::string item_string = oxorany("Horse");
                            Vector3 itemPos = entity.player->GetBoneLocation(0);
                            DrawAnimalESP(itemPos, item_string, ImColor(255, 255, 255), ImColor(41, 23, 9));
                        }

                        if (entity.gamebuff.find(oxorany("chicken.prefab")) != std::string::npos && var::esp::world::chicken) {
                            std::string item_string = oxorany("Chicken");
                            Vector3 itemPos = entity.player->GetBoneLocation(0);
                            DrawAnimalESP(itemPos, item_string, ImColor(255, 255, 255), ImColor(191, 187, 184));
                        }
                    }

                    if (var::esp::deployables::enable) {
                        if (entity.gamebuff.find(oxorany("sleepingbag")) != std::string::npos && var::esp::deployables::sleepingbag) {
                            std::string item_string = oxorany("Sleeping Bag");
                            Vector3 itemPos = entity.player->GetBoneLocation(0);
                            DrawAnimalESP(itemPos, item_string, ImColor(255, 255, 255), ImColor(146, 146, 146));
                        }

                        if (entity.gamebuff.find(oxorany("bed_deployed")) != std::string::npos && var::esp::deployables::bed_deployed) {
                            std::string item_string = oxorany("Bed");
                            Vector3 itemPos = entity.player->GetBoneLocation(0);
                            DrawAnimalESP(itemPos, item_string, ImColor(255, 255, 255), ImColor(186, 186, 186));
                        }

                        if (entity.gamebuff.find(oxorany("cupboard.tool")) != std::string::npos && var::esp::deployables::toolcupboard) {
                            std::string item_string = oxorany("Tool Cupboard");
                            Vector3 itemPos = entity.player->GetBoneLocation(0);
                            DrawAnimalESP(itemPos, item_string, ImColor(255, 255, 255), ImColor(138, 85, 67));
                        }

                        if (entity.gamebuff.find(oxorany("autoturret")) != std::string::npos && var::esp::deployables::turret) {
                            std::string item_string = oxorany("Turret");
                            Vector3 itemPos = entity.player->GetBoneLocation(0);
                            DrawAnimalESP(itemPos, item_string, ImColor(255, 255, 255), ImColor(107, 255, 211));
                        }

                        if (entity.gamebuff.find(oxorany("guntrap")) != std::string::npos && var::esp::deployables::guntrap) {
                            std::string item_string = oxorany("Shotgun Trap");
                            Vector3 itemPos = entity.player->GetBoneLocation(0);
                            DrawAnimalESP(itemPos, item_string, ImColor(255, 255, 255), ImColor(255, 255, 128));
                        }

                        if (entity.gamebuff.find(oxorany("flameturret.deployed.prefab")) != std::string::npos && var::esp::deployables::fireturret) {
                            std::string item_string = oxorany("Fire Turret");
                            Vector3 itemPos = entity.player->GetBoneLocation(0);
                            DrawAnimalESP(itemPos, item_string, ImColor(255, 255, 255), ImColor(255, 255, 128));
                        }

                        if (entity.gamebuff.find(oxorany("sam_site_turret_deployed.prefab")) != std::string::npos && var::esp::deployables::samsite) {
                            std::string item_string = oxorany("Samsite");
                            Vector3 itemPos = entity.player->GetBoneLocation(0);
                            DrawAnimalESP(itemPos, item_string, ImColor(255, 255, 255), ImColor(255, 255, 128));
                        }
                    }
                }
            }
        }
    }

    //void OtherShit() {
    //    bool hasPlayers = false;

    //    for (auto& player : esp->player_list) {

    //        hasPlayers = true;

    //        if (var::menu::Watermark) {
    //            auto watermark = oxorany("firox base | @trueskyf1337. | firox.lol Rust | developer");
    //            auto fps_text = std::format(" | FPS: {:.1f}", ImGui::GetIO().Framerate);
    //            std::string full_text = std::string(watermark) + fps_text;

    //            auto full_text_size = ImGui::CalcTextSize(full_text.c_str());

    //            auto padding_x = 6;
    //            auto padding_y = 4;
    //            auto yOffset = 5;

    //            ImVec2 rect_min(6, 4 + yOffset);
    //            ImVec2 rect_max(6 + full_text_size.x + (padding_x * 2), 4 + yOffset + full_text_size.y + (padding_y * 2));

    //            DrawList->AddRectFilled(rect_min, ImVec2(rect_max.x, rect_min.y + 2), ImColor(178, 102, 255));
    //            DrawList->AddRectFilled(ImVec2(rect_min.x, rect_min.y + 2), rect_max, ImColor(15, 15, 15));

    //            ImVec2 text_pos(rect_min.x + padding_x, rect_min.y + padding_y);
    //            DrawList->AddText(text_pos, ImColor(255, 255, 255, 255), full_text.c_str());
    //        }
    //        if (var::aim::fovvisible) RenderFOVCircle(var::aim::fovsize, var::aim::fovvisible);
    //        if (var::esp::Radar) DrawRadar();
    //        if (var::esp::fovarrows) RenderFOVArrows();
    //    }
    //}

    //void ChamLoop() {
    //    auto localPlayer = data->LocalPlayer;
    //    auto heldItem = localPlayer->GetHeldItem();
    //    if (!heldItem) return;

    //    static std::string previousWeaponName;
    //        std::string weaponName = heldItem->get_short_name();
    //        if (weaponName != previousWeaponName) {
    //            previousWeaponName = weaponName;

    //            auto baseProjectileChams = tRead<uintptr_t>(heldItem->Address() + O::Projectile::HeldItem);
    //            auto viewModel = tRead<uintptr_t>(baseProjectileChams + O::BaseProjectile::viewModel);
    //            auto baseViewModel = tRead<uintptr_t>(viewModel + O::BaseProjectile::viewModels::baseviewModel);

    //            tWrite<bool>(baseViewModel + 0x40, false);
    //            auto viewModelObject = ReadChain<uintptr_t>(baseViewModel, { 0x10, 0x30 });

    //            std::vector<uintptr_t> renderWeapon, renderHand;
    //            GetComponentsInChildren(viewModelObject, renderWeapon, renderHand);

    //            if (var::esp::chams::HandChams) {
    //                for (auto renderer : renderHand) {
    //                    ProcessSkinnedMeshRenderer(renderer, 142124);
    //                }
    //            }

    //            if (var::esp::chams::WeaponChams) {
    //                for (auto renderer : renderWeapon) {
    //                    ProcessSkinnedMeshRenderer(renderer, 142124);
    //                }
    //            }
    //        }

    //        if (var::esp::chams::PlayerChams) {
    //            auto playermodel = tRead<uintptr_t>(reinterpret_cast<uintptr_t>(esp->player_list[0].ptr) + O::BasePlayer::PlayerModel);
    //            auto skinnedMultiMesh = tRead<uint64_t>(playermodel + O::PlayerModel::SkinnedMultiMesh);
    //            auto skinnedRenderersList = tRead<uint64_t>(skinnedMultiMesh + O::PlayerModel::RendererList);
    //            auto skinnedList = tRead<uint64_t>(skinnedRenderersList + O::entitycount);
    //            int materialsCount = tRead<int>(skinnedRenderersList + O::entityarray);

    //            for (uint32_t idx = 0; idx < materialsCount; idx++) {
    //                const auto renderEntry = tRead<uintptr_t>(skinnedList + 0x20 + (idx * 0x8));
    //                if (!renderEntry) continue;

    //                const auto unityObject = tRead<uintptr_t>(renderEntry + O::entityarray);
    //                if (!unityObject) continue;

    //                const auto matList = tRead<dynamic_array>(unityObject + O::PlayerModel::MaterialList);
    //                if (matList.sz < 1 || matList.sz > 8) continue;

    //                for (uint32_t matIdx = 0; matIdx < matList.sz; matIdx++) {
    //                    unsigned int newChamType = 1;
    //                    switch (var::esp::chams::chamtype) {
    //                    case 0: newChamType = 0; break;
    //                    case 1: newChamType = 291414; break; // Glow_Redmaterial 
    //                    case 2: newChamType = 291342; break; // Glow_Greenmaterial
    //                    case 3: newChamType = 2131320; break;
    //                    case 4: newChamType = 142124; break;
    //                    default: newChamType = 0; break;
    //                    }
    //                    tWrite<unsigned int>(matList.base + (matIdx * 0x4), newChamType);
    //            }
    //        }
    //     }
    //  }
    //

    //void ExploitLoop() {
    //    if (var::esp::exploits::enable) {
    //    static bool needs_reset_recoil = false;
    //    static uintptr_t lastWeaponPtr = 0;
    //    bool hasPlayers = false;

    //    for (const auto& player : esp->player_list) {
    //        hasPlayers = true;

    //        auto heldItem = data->LocalPlayer->GetHeldItem();
    //        auto BaseProjectileInstaEoka = tRead<uintptr_t>(heldItem->Address() + O::Projectile::HeldItem);
    //        auto Movement = tRead<uintptr_t>(reinterpret_cast<uintptr_t>(data->LocalPlayer) + O::BasePlayer::PlayerMovement);
    //        auto mov_flag = tRead<uintptr_t>(reinterpret_cast<uintptr_t>(data->LocalPlayer) + O::BasePlayer::ModelState);
    //        auto RecoilProperties = tRead<uintptr_t>(BaseProjectileInstaEoka + O::BaseProjectile::recoil);
    //        auto newRecoilOverride = tRead<uintptr_t>(RecoilProperties + O::RecoilProperties::new_recoil);
    //        auto viewModel = tRead<uintptr_t>(BaseProjectileInstaEoka + O::BaseProjectile::viewModel);
    //        auto view_model_instance = tRead<uintptr_t>(viewModel + O::BaseProjectile::viewModels::baseviewModel);
    //        auto view_model_object = ReadChain<uintptr_t>(view_model_instance, { 0x10, 0x30 });
    //        const std::string& WeaponNameReal = heldItem->get_short_name();

    //        if (var::esp::exploits::spiderman && data->LocalPlayer) {
    //            tWrite<float>(Movement + 0x108, 0.0f);
    //        }

    //        if (var::esp::exploits::shoot_in_air) {
    //            tWrite<float>(Movement + 0x54, 9999.0f);
    //            tWrite<int>(mov_flag + 0x30, 4);
    //            tWrite<float>(Movement + 0x100, 1.0f);
    //            tWrite<float>(Movement + 0x108, 1.0f);
    //        }

    //        if (var::esp::exploits::instant_eoka) {
    //            if (!tRead<bool>(BaseProjectileInstaEoka + O::BaseProjectileExploits::DidShitTick)) {
    //                tWrite<bool>(BaseProjectileInstaEoka + O::BaseProjectileExploits::DidShitTick, true);
    //            }
    //            auto currentFlintStrikeWeapon = tRead<float>(BaseProjectileInstaEoka + O::BaseProjectileExploits::FlintStrikeWeapon);
    //            if (currentFlintStrikeWeapon != var::esp::exploits::eoka_chance) {
    //                tWrite<float>(BaseProjectileInstaEoka + O::BaseProjectileExploits::FlintStrikeWeapon, var::esp::exploits::eoka_chance);
    //            }
    //        }

    //        if (var::esp::exploits::fake_admin || var::esp::exploits::thirdperson) {
    //            auto playerFlags = tRead<int>(reinterpret_cast<uintptr_t>(data->LocalPlayer) + O::BasePlayer::playerFlags);
    //            if (playerFlags != 64 && playerFlags != 16) {
    //                if (var::esp::exploits::fake_admin && playerFlags != 4) {
    //                    tWrite<int>(reinterpret_cast<uintptr_t>(data->LocalPlayer) + O::BasePlayer::playerFlags, 4);
    //                }
    //                if (var::esp::exploits::thirdperson && playerFlags != 1024) {
    //                    tWrite<int>(reinterpret_cast<uintptr_t>(data->LocalPlayer) + O::BasePlayer::playerFlags, 1024);
    //                }
    //            }
    //        }

    //        if (var::esp::exploits::force_burst && !tRead<bool>(BaseProjectileInstaEoka + O::BaseProjectile::isBurstWeapon)) {
    //            tWrite<bool>(BaseProjectileInstaEoka + O::BaseProjectile::isBurstWeapon, true);
    //        }

    //        if (var::esp::exploits::fast_burst) {
    //            tWrite<float>(BaseProjectileInstaEoka + 0x2D4, 1.2f);
    //            tWrite<float>(BaseProjectileInstaEoka + O::BaseProjectile::internalBurstFireRateScale, 0.4f);
    //        }

    //        if (var::esp::exploits::no_bob) {
    //            auto ViewmodelBob = tRead<uintptr_t>(view_model_instance + O::BaseProjectile::viewModels::baseViewModel::ViewmodelBob);
    //            if (tRead<float>(ViewmodelBob + O::BaseProjectile::viewModels::baseViewModel::viewmodelBob::bobAmountRun) != 0.0f) {
    //                tWrite<float>(ViewmodelBob + O::BaseProjectile::viewModels::baseViewModel::viewmodelBob::bobAmountRun, 0.0f);
    //            }
    //            if (tRead<float>(ViewmodelBob + O::BaseProjectile::viewModels::baseViewModel::viewmodelBob::bobAmountWalk) != 0.0f) {
    //                tWrite<float>(ViewmodelBob + O::BaseProjectile::viewModels::baseViewModel::viewmodelBob::bobAmountWalk, 0.0f);
    //            }
    //        }

    //        if (var::esp::exploits::norecoil_x != 100.0f || var::esp::exploits::norecoil_y != 100.0f) {
    //            needs_reset_recoil = true;
    //            auto key = getWeaponKey(WeaponNameReal);
    //            auto it = recoilMap.find(key);

    //            if (it != recoilMap.end() && Valid(RecoilProperties) && Valid(newRecoilOverride)) {
    //                if (heldItem->Address() != lastWeaponPtr) {
    //                    auto lastIt = recoilMap.find(key);
    //                    if (lastIt != recoilMap.end()) {
    //                        tWrite<float>(RecoilProperties + O::RecoilProperties::recoilYawMin, lastIt->second.RecoilProperties[0]);
    //                        tWrite<float>(RecoilProperties + O::RecoilProperties::recoilYawMax, lastIt->second.RecoilProperties[1]);
    //                        tWrite<float>(RecoilProperties + O::RecoilProperties::recoilPitchMin, lastIt->second.RecoilProperties[2]);
    //                        tWrite<float>(RecoilProperties + O::RecoilProperties::recoilPitchMax, lastIt->second.RecoilProperties[3]);
    //                        tWrite<float>(newRecoilOverride + O::RecoilProperties::recoilYawMin, lastIt->second.NewRecoilOverride[0]);
    //                        tWrite<float>(newRecoilOverride + O::RecoilProperties::recoilYawMax, lastIt->second.NewRecoilOverride[1]);
    //                        tWrite<float>(newRecoilOverride + O::RecoilProperties::recoilPitchMin, lastIt->second.NewRecoilOverride[2]);
    //                        tWrite<float>(newRecoilOverride + O::RecoilProperties::recoilPitchMax, lastIt->second.NewRecoilOverride[3]);
    //                    }
    //                    lastWeaponPtr = heldItem->Address();
    //                }

    //                float scaleFactorX = std::clamp(var::esp::exploits::norecoil_x, 0.0f, 100.0f) / 100.0f;
    //                float scaleFactorY = std::clamp(var::esp::exploits::norecoil_y, 0.0f, 100.0f) / 100.0f;

    //                tWrite<float>(RecoilProperties + O::RecoilProperties::recoilYawMin, it->second.RecoilProperties[0] * scaleFactorX);
    //                tWrite<float>(RecoilProperties + O::RecoilProperties::recoilYawMax, it->second.RecoilProperties[1] * scaleFactorX);
    //                tWrite<float>(RecoilProperties + O::RecoilProperties::recoilPitchMin, it->second.RecoilProperties[2] * scaleFactorY);
    //                tWrite<float>(RecoilProperties + O::RecoilProperties::recoilPitchMax, it->second.RecoilProperties[3] * scaleFactorY);
    //                tWrite<float>(newRecoilOverride + O::RecoilProperties::recoilYawMin, it->second.NewRecoilOverride[0] * scaleFactorX);
    //                tWrite<float>(newRecoilOverride + O::RecoilProperties::recoilYawMax, it->second.NewRecoilOverride[1] * scaleFactorX);
    //                tWrite<float>(newRecoilOverride + O::RecoilProperties::recoilPitchMin, it->second.NewRecoilOverride[2] * scaleFactorY);
    //                tWrite<float>(newRecoilOverride + O::RecoilProperties::recoilPitchMax, it->second.NewRecoilOverride[3] * scaleFactorY);
    //            }
    //        }
    //        else if (needs_reset_recoil) {
    //            auto key = getWeaponKey(WeaponNameReal);
    //            auto it = recoilMap.find(key);
    //            if (it != recoilMap.end() && Valid(RecoilProperties) && Valid(newRecoilOverride)) {
    //                tWrite<float>(RecoilProperties + O::RecoilProperties::recoilYawMin, it->second.RecoilProperties[0]);
    //                tWrite<float>(RecoilProperties + O::RecoilProperties::recoilYawMax, it->second.RecoilProperties[1]);
    //                tWrite<float>(RecoilProperties + O::RecoilProperties::recoilPitchMin, it->second.RecoilProperties[2]);
    //                tWrite<float>(RecoilProperties + O::RecoilProperties::recoilPitchMax, it->second.RecoilProperties[3]);
    //                tWrite<float>(newRecoilOverride + O::RecoilProperties::recoilYawMin, it->second.NewRecoilOverride[0]);
    //                tWrite<float>(newRecoilOverride + O::RecoilProperties::recoilYawMax, it->second.NewRecoilOverride[1]);
    //                tWrite<float>(newRecoilOverride + O::RecoilProperties::recoilPitchMin, it->second.NewRecoilOverride[2]);
    //                tWrite<float>(newRecoilOverride + O::RecoilProperties::recoilPitchMax, it->second.NewRecoilOverride[3]);
    //                needs_reset_recoil = false;
    //            }
    //        }

    //        if (var::esp::exploits::spread_value != 100.0f) {
    //            needs_reset_recoil = true;
    //            float scale = var::esp::exploits::spread_value / 100.0f;
    //            tWrite<float>(BaseProjectileInstaEoka + O::BaseProjectile::sightAimConeScale, scale);
    //            tWrite<float>(BaseProjectileInstaEoka + O::BaseProjectile::hipAimConeScale, scale);
    //        }
    //        else if (needs_reset_recoil) {
    //            tWrite<float>(BaseProjectileInstaEoka + O::BaseProjectile::sightAimConeScale, 1.0f);
    //            tWrite<float>(BaseProjectileInstaEoka + O::BaseProjectile::hipAimConeScale, 1.0f);
    //            needs_reset_recoil = false;
    //        }

    //        if (var::esp::exploits::printgun) {
    //            std::cout << oxorany("Weapon Name: ") << WeaponNameReal << '\n';
    //        }

    //        if (var::esp::exploits::always_automatic && !tRead<bool>(BaseProjectileInstaEoka + O::BaseProjectile::automatic)) {
    //            tWrite<bool>(BaseProjectileInstaEoka + O::BaseProjectile::automatic, true);
    //        }
    //    }
    //   }
    //}
}


namespace Core {
    void EntityUpdate() {
        while (true) {
            // Faster updates to remove dead players immediately
            std::this_thread::sleep_for(std::chrono::milliseconds(1)); // ~1000fps update rate - immediate dead player removal

            esp->data_temp.clear();
            auto Objects = BaseNetworkable::GetObjects();
            if (!Objects) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            auto GetData = Objects->GetData();
            if (!GetData) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            data->LocalPlayer = GetData->GetLocalPlayer();
            if (!data->LocalPlayer) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            size_t size = Objects->GetSize();
            if (size == 0 || size > 100000) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            // Limit processing to prevent lag spikes
            constexpr size_t MAX_ENTITIES_PER_UPDATE = 5000;
            size_t processSize = (size > MAX_ENTITIES_PER_UPDATE) ? MAX_ENTITIES_PER_UPDATE : size;
            
            esp->data_temp.reserve(processSize);
            for (size_t i = 0; i < processSize; ++i) {
                auto pEntity = GetData->GetEntity(i);
                if (!pEntity) continue;

                auto EntityObject = pEntity->GetEntityObject();
                if (!EntityObject) continue;

                auto GameObject = EntityObject->GetGameObject();
                if (!GameObject) continue;

                std::string GameBuff = GameObject->GetGameBuff();
                if (GameBuff.empty()) continue;

                esp->data_temp.emplace_back(ESP::ESPData{ GameBuff, (BasePlayer*)pEntity, pEntity, EntityObject });
            }

            esp->data_list = std::move(esp->data_temp);
            esp->player_temp.clear();
            esp->player_temp.reserve(esp->data_list.size() / 5); // Increased reserve for better performance

            // Aggressive validation - remove dead players immediately
            for (const auto& entity : esp->data_list) {
                if (entity.gamebuff.find(oxorany("player.prefab")) != std::string::npos ||
                    (entity.gamebuff.find(oxorany("scientistnpc")) != std::string::npos && var::esp::show_scientists)) {
                    if (!entity.player || !Valid((uintptr_t)entity.player)) continue;
                    
                    // Aggressive dead player detection - check model AND bone location
                    try {
                        auto playerModel = entity.player->model();
                        if (!playerModel || !Valid((uintptr_t)playerModel)) continue; // Dead players have null model
                        
                        // Check pelvis bone (dead players return empty/zero)
                        Vector3 testPos = entity.player->GetBoneLocation(0);
                        if (testPos.empty() || testPos.Zero()) {
                            // Try head bone as fallback
                            testPos = entity.player->GetBoneLocation(47);
                            if (testPos.empty() || testPos.Zero()) {
                                continue; // Player is dead - skip immediately
                            }
                        }
                        
                        esp->m_player.ptr = entity.player;
                        esp->m_player.position = testPos;
                        esp->player_temp.emplace_back(esp->m_player);
                    } catch (...) {
                        continue; // Player is invalid/dead
                    }
                }
            }

            // Thread-safe update of player_list
            {
                std::lock_guard<std::mutex> lock(esp->player_list_mutex);
                if (!esp->player_temp.empty()) {
                    esp->player_list = std::move(esp->player_temp);
                } else {
                    esp->player_list.clear();
                }
            }
        }
    }
    void Run() {
        EntityUpdate();
    }
}