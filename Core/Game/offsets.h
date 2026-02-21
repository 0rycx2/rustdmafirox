#pragma once
#include "thread"
#include <iostream>
#include <cstdint>
#include <string>
#include <vector>
#include <array>
#include <algorithm>

// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources

// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources

// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources

// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources

// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources

// heil firox @everyone stop selling wrongfully obtained sources
// heil firox @everyone stop selling wrongfully obtained sources

namespace O
{
    uintptr_t dwMainCamera = 0xD600288; // MainCamera 
    uintptr_t dwBaseNetworkable = 0xD654E00; // BaseNetworkable
    uintptr_t ghandle = 0xD94B0E0; // Il2CppGetHandle
    uintptr_t Graphics = 0xD68F150;  // ConvarGraphics 
    uintptr_t entitycount = 0x18; // PlayerList
	uintptr_t entityarray = 0x10; // EntitySize
    
    // External ESP offsets (updated October 15, 2023)
    constexpr uintptr_t ConVarGraphics_Typeinfo = 53743944; // ConVar.Graphics_TypeInfo
    constexpr uintptr_t OcclusionCulling_Typeinfo = 54013888; // OcclusionCulling_Typeinfo

    namespace BN // Basenetworkable all updated
    {
        inline uintptr_t List1 = 0x10; // BaseNetworkable1 
        inline uintptr_t List2 = 0x10; // BaseNetworkable2 
		inline uintptr_t List3 = 0x10; // BaseNetworkable3
    }

    namespace Graphic
    {
        constexpr uint64_t fov = 0xC0; // updated
    }

    namespace BasePlayer
    {
        constexpr uint64_t playerFlags = 0x5E8; // updated
        constexpr uint64_t playerTeam = 0x4A0; // CurrentTeam
        constexpr uint64_t Mounted = 0x480; // unknown
        constexpr uint64_t _displayName = 0x2F0; // updated
        constexpr uint64_t _Model = 0xE8; // BaseEntity::Model
        constexpr uint64_t input = 0x358; // PlayerInput
        constexpr uint64_t PlayerModel = 0x658; // updated
        constexpr uint64_t PlayerEyes = 0x480; // updated
        constexpr uint64_t PlayerInventory = 0x350; // updated
        constexpr uint64_t PlayerMovement = 0x4F8; // BaseMovement
        constexpr uint64_t ModelState = 0x280; // could be lifestate idk
        constexpr uint64_t clActiveItem = 0x4D0; // updated

    }

    namespace BaseProjectile {
        inline int recoil = 0x380; // recoilproperties
        inline int automatic = 0x310; // upd
        inline int isBurstWeapon = 0x3B7; // upd
        inline int internalBurstFireRateScale = 0x3C0; //upd

        inline int viewModel = 0x250; // updated 
        inline int is_reloading = 0x3B8;
        inline int reloadDuration = 0x350; // updated
        inline int primaryMagazine = 0x358; // updated
        inline int sightAimConeScale = 0x3EC; 
        inline int hipAimConeScale = 0x3F4; // updated
        inline int _punches = 0x1E0; // HeldEntity:_punches (List<PunchEntry>)
    }

    namespace BaseProjectileExploits
    {
        constexpr uintptr_t automatic = 0x310; // updated
        constexpr uintptr_t FlintStrikeWeapon = 0x438; // successFraction
        constexpr uintptr_t DidShitTick = 0x448; // encrypted value 
    }


    namespace RecoilProperties {
        constexpr uintptr_t new_recoil = 0x80;
        constexpr uintptr_t recoilYawMin = 0x18;
        constexpr uintptr_t recoilYawMax = 0x1C;
        constexpr uintptr_t recoilPitchMin = 0x20;
        constexpr uintptr_t recoilPitchMax = 0x24;
        constexpr uintptr_t newRecoilOverride = 0x80;
    }

    namespace PlayerInventory
    {
        constexpr uint64_t ClActiveItem = 0x4D0; // updated
        constexpr uint64_t Belt = 0x58;;; // updated
        constexpr uint64_t Wear = 0x30; // updated
        constexpr uint64_t ItemDisplayName = 0x40; // updated
        constexpr uint64_t ShortName = 0x28; // updated
        constexpr uint64_t ItemDisplayEnglish = 0x20;
        constexpr uint64_t ItemId = 0x60; // updated
        constexpr uint64_t ItemList = 0x28; // updated

        constexpr uint64_t ItemDefinition = 0x88; // updated / iteminfo
    }

    namespace PlayerModel
    {
        constexpr uint64_t new_velocity = 0x21C; // updated
        constexpr uintptr_t position = 0x1F8; // updated
        constexpr uintptr_t InGesture = 0x2A0; // Stops SpineIK which causes bone flickering
        constexpr uintptr_t CurrentGestureConfig = 0x2A8; // Gesture config
    }
    
    namespace GestureConfig
    {
        constexpr uintptr_t PlayerModelLayer = 0x10; // PlayerModelLayer offset
    }

    namespace CameraManager
    {
        inline uintptr_t CameraObject = 0x68; //MainCamera1 OR MainCamera = 0xD676960; // --> THIS IS THE OFFSET 0x58
    }
    
    namespace MainCamera
    {
        inline uintptr_t Camera = 0x10;
        constexpr uintptr_t MainCamera_TypeInfo = 0xD676960; // MainCamera TypeInfo (same as dwMainCamera)
    }

    namespace Recoil
    {
        constexpr uintptr_t RecoilProperties = 0x380;
        constexpr uintptr_t NewRecoilOverride = 0x80; // updated
    }
    namespace Eyes
    {
        constexpr uintptr_t eye_offset = 0x400;
        constexpr uintptr_t eye_rotation = 0x6C;
        constexpr uintptr_t body_rotation = 0x50;
        constexpr uintptr_t view_offset = 0x40;
    }

    namespace Sky
    {
        inline uintptr_t TOD_Sky = 0xd21d8b0; // updated
        constexpr uintptr_t Step1 = 0xB8;
        constexpr uintptr_t Step2 = 0x90;
        constexpr uintptr_t Step3 = 0x10;
        constexpr uintptr_t Step4 = 0x20;
        inline uintptr_t NightParameters = 0x60;
        inline uintptr_t AmbientParameters = 0x98;
        
        namespace TOD_NightParameters {
            inline uintptr_t runtimeAmbientMultiplier = 0x60;
        }
        
        namespace TOD_AmbientParameters {
            inline uintptr_t Saturation = 0x14;
        }
    }

    namespace Model
    {
        inline uintptr_t boneTransforms = 0x50;
    }
    namespace Projectile
    {
        inline uintptr_t HeldItem = 0x10; // updated
        inline uintptr_t PrimaryMagazine = 0x358; // updated
    }
    
    // BaseMovement offsets (from rust test 2)
    namespace BaseMovement
    {
        inline uintptr_t BaseMovement = 0x508; // BasePlayer::PlayerMovement
        inline uintptr_t waterLevel = 0x24; // public float waterLevel
        inline uintptr_t gravityTestRadius = 0x80; // public float gravityTestRadius
        inline uintptr_t groundAngle = 0xC8; // groundAngle
        inline uintptr_t groundAngleNew = 0xC4; // groundAngleNew
        inline uintptr_t capsuleHeight = 0x68; // public float capsuleHeight
        inline uintptr_t capsuleCenter = 0x6C; // public float capsuleCenter
        inline uintptr_t gravityMultiplier = 0x84; // public float gravityMultiplier
        inline uintptr_t wasFalling = 0x00; // private bool wasFalling
        inline uintptr_t previousVelocity = 0xE4; // private Vector3 previousVelocity
        inline uintptr_t groundTime = 0xCC; // private float groundTime
        inline uintptr_t clothingMoveSpeedReduction = 0x72C; // public float clothingMoveSpeedReduction (on BasePlayer)
    }
    
    // Additional weapon offsets (from rust test 2)
    namespace WeaponExploits
    {
        inline uintptr_t fireRate = 0x1F4; // BaseProjectile fire rate
        inline uintptr_t automatic = 0x298; // BaseProjectile automatic fire
        inline uintptr_t deployDelay = 0x1F0; // BaseProjectile deploy delay
        inline uintptr_t longHit = 0x290; // BaseProjectile long hit
        inline uintptr_t fastMed = 0x280; // BaseProjectile fast med
        inline uintptr_t runHit = 0x299; // BaseProjectile run hit
        inline uintptr_t compoundStringHoldDurationMax = 0x378; // Compound bow
        inline uintptr_t compoundStringBonusDamage = 0x37C; // Compound bow
        inline uintptr_t compoundMovementPenaltyRampUpTime = 0x388; // Compound bow
        inline uintptr_t eokaDidSparkThisFrame = 0x370; // Eoka
        inline uintptr_t eokaSuccessFraction = 0x360; // Eoka
        inline uintptr_t createdProjectiles = 0x358; // BaseProjectile createdProjectiles list
        inline uintptr_t projectileRadius = 0x2C; // Projectile radius
        inline uintptr_t spread1 = 0x31C; // Spread offset 1
        inline uintptr_t spread2 = 0x320; // Spread offset 2
        inline uintptr_t sway1 = 0x2B8; // Sway offset 1
        inline uintptr_t sway2 = 0x2BC; // Sway offset 2
    }
    
    // Player exploit offsets (from rust test 2)
    namespace PlayerExploits
    {
        inline uintptr_t Mounted = 0x5E8; // BasePlayer mounted
        inline uintptr_t mountedCanWieldItems = 0x2B0; // Mounted can wield items
        inline uintptr_t PlayerEyes = 0x5F8; // BasePlayer eyes
        inline uintptr_t eyeOffset = 0x38; // Eye offset
        inline uintptr_t alwaysShoot = 0x48; // BaseMovement always shoot
        inline uintptr_t gravity = 0x7C; // BaseMovement gravity
        inline uintptr_t infiniteJump1 = 0xC0; // Infinite jump offset 1
        inline uintptr_t infiniteJump2 = 0xBC; // Infinite jump offset 2
        inline uintptr_t antiHeavy = 0x724; // Clothing speed reduction
    }
}
