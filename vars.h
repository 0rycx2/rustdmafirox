#pragma once
#include "Core/ImGui/imgui.h"
#include "Windows.h"

namespace var
{
	namespace settings
	{
		bool AntiRecord = false;
	}
	namespace aim
	{
		bool Enable = true;
		bool Smoothness = false;
		bool SkipSleepers = false;
		bool Prediction = false;
		float PredictionStrength = 1.0f; // Prediction strength multiplier (0.0-2.0)
		bool SmoothPrediction = true; // Smooth velocity changes for better prediction
		auto Key = VK_XBUTTON2;
		bool silentaim = false;
		bool targetline = true;
		bool WaitingForKey = false;
		float Smooth = 1.f;
		float fovsize = 90.0f;
		bool fovvisible = true;
		float fovthickness = 1.0f;
		float fovsegments = 100;
		bool norecoil = false;
	}

	namespace esp
	{
		bool SkipSleepers = true;
		bool Outlined = false;
		bool SkipKnocked = true;
		bool TeamCheck = false;
		bool CornerBox = false;
		bool Name = true;
		bool Box = true;
		bool show_scientists = false;
		bool Weapon = false;
		bool fovarrows = true;
		bool Distance = false;
		bool Skeleton = true;
		bool HeadCircle = false;
		float HeadCircleSize = 10.0f;
		bool DrawBones = false;
		float MaxDistance = 300.0f;
		
		// ESP features from rust test 2
		bool HealthBar = false;
		float HealthBarDistance = 300.0f;
		bool Crosshair = false;
		bool CrosshairScoped = false;
		float CrosshairLength = 14.0f;
		float CrosshairGap = 0.0f;
		float CrosshairThickness = 2.0f;
		float CrosshairColor[3] = { 1.0f, 1.0f, 1.0f };
		bool Snaplines = false;
		bool DroppedItems = false;
		float DroppedItemsDistance = 200.0f;
		float DroppedItemsColor[3] = { 1.0f, 0.94f, 0.0f };
		
		// External ESP features
		bool CullingESP = false;
		float ExternalFOV = 90.0f;
		bool UseExternalFOV = false;

		bool usernames_radar = false;
		bool distance_radar = false;
		float RadarX = 0.0f;
		float RadarY = 0.0f;
		bool Radar = true;

		float VisualsColor[3] = { 1.0f, 0.2f, 1.0f };
		float ScientistColor[3] = { 1.0f, 0.2f, 1.0f };
		float WoundedColor[3] = { 1.0f, 0.2f, 1.0f };
		float SleeperColor[3] = { 1.0f, 0.2f, 1.0f };
		float FovColor[3] = { 1.0f, 0.2f, 1.0f };

		namespace chams
		{
			bool PlayerChams = false;
			bool HandChams = false;
			bool WeaponChams = false;
			int chamtype = 1;
		}

		namespace world
		{
			bool enable = false;

			bool bear = false;
			bool bearimage = false;

			bool deer = false;
			bool deerimage = false;

			bool snake = false;
			bool snakeimage = false;

			bool chicken = false;
			bool chickenimage = false;

			bool boar = false;
			bool boarimage = false;

			bool shark = false;
			bool sharkimage = false;

			bool wolf = false;
			bool wolfimage = false;

			bool horse = false;
			bool horseimage = false;
		}
		
		namespace deployables
		{
			bool enable = false;
			bool sleepingbag = false;
			bool bed_deployed = false;
			bool toolcupboard = false;
			bool turret = false;
			bool guntrap = false;
			bool patrolheli = false;
			bool beartrap = false;
			bool fireturret = false;
			bool samsite = false;
			bool landmine = false;
			bool vendingmachine = false;
			bool generator = false;
			bool battery = false;
		}

		namespace exploits {
			bool enable = false;
			bool spiderman = false;
			bool shoot_in_air = false;
			bool no_bob = false;
			bool fake_admin = false;
			bool printgun = false;
			bool fast_burst = false;
			bool instant_eoka = false;
			bool always_automatic = false;
			bool force_burst = false;
			bool no_lower = false;
			bool thirdperson = false;
			bool bright_night = false;
			bool freecam = false;
			float freecam_speed = 5.0f;
			float freecam_sensitivity = 1.0f;
			int freecam_toggle_key = VK_F6;
			float eoka_chance = 0.0f;
			float norecoil_x = 100.0f;
			float norecoil_y = 100.0;
			float spread_value = 100.0f;
			float adjustable_recoil = 100.0f; // Adjustable recoil percentage (0-100)
			bool use_punches_clear = false; // Use simple punches clear method
			
			// Weapon exploits from rust test 2
			bool rapid_fire = false;
			float rapidfire_value = 0.01f;
			bool instant_compound = false;
			bool long_hit = false;
			bool run_hit = false;
			bool fat_bullet = false;
			bool fast_med = false;
			float fast_med_value = 1.0f;
			bool no_spread = false;
			bool no_sway = false;
			bool fast_switch_weapons = false;
			
			// Movement exploits from rust test 2
			bool fast_kill = false;
			int fast_kill_key = 0;
			bool super_jump = false;
			float gravity_slider = 10.0f;
			bool infinite_jump = false;
			int jump_key = 0;
			bool speed_hack = false;
			int speed_hack_key = 0;
			float speed_hack_speed = 0.0f;
			bool walk_on_water = false;
			int walk_water_key = 0;
			
			// Player exploits from rust test 2
			bool long_neck = false;
			int long_neck_key = 0;
			bool freeze = false;
			bool player_swim = false;
			bool debug_fix = false;
			bool shoot_mounted = false;
			bool auto_shoot = false;
			bool anti_heavy = false;
		}

	}

	namespace menu
	{
		ImU32 AccentColor = ImColor(255, 120, 255, 255);
		HWND hwnd;
		bool Watermark = true;
	}
}

