#include "GameInput.h"
#include "manager/editor/EditorWidgets.h"
#include "input/Input.h"
#include "input/SensorInput.h"
#include "input/SensorNames.h"
#include "base/Logger.h"
#include "engine/base/PathManager.h"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#include "manager/editor/DebugUIManager.h"
#endif

namespace KCE
{
	namespace
	{
		// ゲームパッドの台数の上限（XInput の仕様）
		constexpr DWORD kGamepadSlotCount = 4;

		// スティックをデジタル入力（押した/押していない）として扱うためのしきい値
		constexpr float kStickDigitalThreshold = 0.5f;

		// GetMoveVector でスティックの入力を無視してキーボード入力を使うしきい値（デッドゾーンより少し大きめ）
		constexpr float kStickAnalogDeadZone = 0.2f;

		// カメラ用の右スティックのデッドゾーン（エンジン側のデッドゾーンに加えて、ドリフトで勝手に回らないよう少し広めに取る）
		constexpr float kCameraStickDeadZone = 0.15f;

		// 圧力センサーを押したとみなす値（analogRead の 0〜1023）の既定値。Settings の「デバッグ > ゲーム入力」で調整して保存する
		constexpr float kPressThreshold = 600.0f;

		// しきい値の保存先（application/Resources から）。アクション名ごとに 1 つ
		constexpr char kThresholdFile[] = "json/input/sensor.json";

		float GetStickAxisValue(DWORD gamepadIndex, InputBinding::GamepadAxis axis)
		{
			const Input* input = Input::GetInstance();
			switch (axis)
			{
			case InputBinding::GamepadAxis::LeftStickX:
				return input->GetLeftStick(gamepadIndex).x;
			case InputBinding::GamepadAxis::LeftStickY:
				return input->GetLeftStick(gamepadIndex).y;
			case InputBinding::GamepadAxis::RightStickX:
				return input->GetRightStick(gamepadIndex).x;
			case InputBinding::GamepadAxis::RightStickY:
				return input->GetRightStick(gamepadIndex).y;
			}
			return 0.0f;
		}

		// デバッグ表示用の名前。enum の並びと合わせる
		constexpr const char* kActionNames[] = {"Primary", "Secondary", "Pause", "Select", "MoveForward", "MoveBack", "MoveLeft", "MoveRight", "Attack", "Dodge", "Parry", "Assist", "Skip", "CameraReset", "SkillDash", "SkillFinal"};
		static_assert(std::size(kActionNames) == static_cast<size_t>(GameAction::Count), "アクション名の数が合わない");

		constexpr const char* kLockNames[] = {"Intro", "Pause", "DebugCamera"};
		static_assert(std::size(kLockNames) == static_cast<size_t>(InputLockReason::Count), "ロック名の数が合わない");

		size_t ToIndex(GameAction action)
		{
			return static_cast<size_t>(action);
		}

		uint32_t ToBit(InputLockReason reason)
		{
			return 1u << static_cast<uint32_t>(reason);
		}
	} // namespace

	std::unique_ptr<GameInput> GameInput::instance_ = nullptr;

	GameInput* GameInput::GetInstance()
	{
		if (!instance_)
		{
			instance_ = std::make_unique<GameInput>();
		}
		return instance_.get();
	}

	void GameInput::Initialize()
	{
		for (auto& bindings : bindings_)
		{
			bindings.clear();
		}
		ignoreLock_.fill(false);
		current_.fill(false);
		previous_.fill(false);
		wasBlocked_.fill(false);
		lockMask_ = 0;
		gamepadIndex_ = 0;
		debugTriggerCounts_.fill(0);
		debugReleaseCounts_.fill(0);

		SetDefaultBindings();
		LoadThresholds();

#ifdef USE_IMGUI
		// 呼び直されても二重に出さない
		DebugUIManager::GetInstance()->Unregister(this);
		DebugUIManager::GetInstance()->RegisterGameSection(this, "ゲーム入力", [this]()
		{ this->DrawImGui(); });
#endif
	}

	void GameInput::Finalize()
	{
#ifdef USE_IMGUI
		if (DebugUIManager::HasInstance())
		{
			DebugUIManager::GetInstance()->Unregister(this);
		}
#endif
	}

	GameInput::~GameInput()
	{
		Finalize();
	}

	void GameInput::SetDefaultBindings()
	{
		using Device = InputBinding::Device;
		constexpr uint32_t kMouseLeft = 0;
		constexpr uint32_t kMouseRight = 2;

		using Axis = InputBinding::GamepadAxis;

		// 1 つの入力を Primary と Secondary の両方に付けない（両方が同時に押された扱いになる）
		AddBinding(GameAction::Primary, {Device::Keyboard, DIK_SPACE});
		AddBinding(GameAction::Primary, {Device::Keyboard, DIK_J});
		AddBinding(GameAction::Primary, {Device::Mouse, kMouseLeft});
		AddBinding(GameAction::Primary, {Device::Gamepad, XINPUT_GAMEPAD_A});
		AddBinding(GameAction::Primary, InputBinding::FromSensor(FinalFrame::SensorName::kPrimary, kPressThreshold));

		AddBinding(GameAction::Secondary, {Device::Keyboard, DIK_SPACE});
		AddBinding(GameAction::Secondary, {Device::Keyboard, DIK_J});
		AddBinding(GameAction::Secondary, {Device::Mouse, kMouseLeft});
		AddBinding(GameAction::Secondary, {Device::Gamepad, XINPUT_GAMEPAD_A});
		AddBinding(GameAction::Secondary, InputBinding::FromSensor(FinalFrame::SensorName::kSecondary, kPressThreshold));

		// ポーズはロック中でも開け閉めできるようにしておく
		AddBinding(GameAction::Pause, {Device::Keyboard, DIK_ESCAPE});
		AddBinding(GameAction::Pause, {Device::Gamepad, XINPUT_GAMEPAD_START});

		AddBinding(GameAction::Select, {Device::Keyboard, DIK_SPACE});
		AddBinding(GameAction::Select, {Device::Gamepad, XINPUT_GAMEPAD_A});

		// 移動。キーボードは WASD と矢印、パッドは十字キー。左スティックは GetMoveVector でアナログに読む
		AddBinding(GameAction::MoveForward, {Device::Keyboard, DIK_W});
		AddBinding(GameAction::MoveForward, {Device::Keyboard, DIK_UP});
		AddBinding(GameAction::MoveForward, {Device::Gamepad, XINPUT_GAMEPAD_DPAD_UP});
		AddBinding(GameAction::MoveBack, {Device::Keyboard, DIK_S});
		AddBinding(GameAction::MoveBack, {Device::Keyboard, DIK_DOWN});
		AddBinding(GameAction::MoveBack, {Device::Gamepad, XINPUT_GAMEPAD_DPAD_DOWN});
		AddBinding(GameAction::MoveLeft, {Device::Keyboard, DIK_A});
		AddBinding(GameAction::MoveLeft, {Device::Keyboard, DIK_LEFT});
		AddBinding(GameAction::MoveLeft, {Device::Gamepad, XINPUT_GAMEPAD_DPAD_LEFT});
		AddBinding(GameAction::MoveRight, {Device::Keyboard, DIK_D});
		AddBinding(GameAction::MoveRight, {Device::Keyboard, DIK_RIGHT});
		AddBinding(GameAction::MoveRight, {Device::Gamepad, XINPUT_GAMEPAD_DPAD_RIGHT});

		// 攻撃。キーボード J / マウス左 / パッド X。Primary と同じキーを使うが、攻撃は Attack だけを読む
		AddBinding(GameAction::Attack, {Device::Keyboard, DIK_J});
		AddBinding(GameAction::Attack, {Device::Mouse, kMouseLeft});
		AddBinding(GameAction::Attack, {Device::Gamepad, XINPUT_GAMEPAD_X});

		// 回避。スペース / 左シフト / パッド A。スペースと A は Primary（タイトルの決定）にも付いているが、アリーナは Primary を読まない
		AddBinding(GameAction::Dodge, {Device::Keyboard, DIK_SPACE});
		AddBinding(GameAction::Dodge, {Device::Keyboard, DIK_LSHIFT});
		AddBinding(GameAction::Dodge, {Device::Gamepad, XINPUT_GAMEPAD_A});

		// パリィ。K / マウス右 / パッド B・LB。Dodge・Attack・Pause と重ならない組み合わせにしてある
		AddBinding(GameAction::Parry, {Device::Keyboard, DIK_K});
		AddBinding(GameAction::Parry, {Device::Mouse, kMouseRight});
		AddBinding(GameAction::Parry, {Device::Gamepad, XINPUT_GAMEPAD_B});
		AddBinding(GameAction::Parry, {Device::Gamepad, XINPUT_GAMEPAD_LEFT_SHOULDER});
		// お供の支援スキル。Q / パッド Y。Parry・Attack・Dodge・デバッグキー（1〜6 B N V P C H）と重ならない
		AddBinding(GameAction::Assist, {Device::Keyboard, DIK_Q});
		AddBinding(GameAction::Assist, {Device::Gamepad, XINPUT_GAMEPAD_Y});

		// チュートリアルのスキップ。Tab / パッド BACK（長押しで使う。START はポーズ）
		AddBinding(GameAction::Skip, {Device::Keyboard, DIK_TAB});
		AddBinding(GameAction::Skip, {Device::Gamepad, XINPUT_GAMEPAD_BACK});

		// カメラのリセット。R / 右スティック押し込み（R3）。既存のキー（WASD・矢印・J・K・Q・Tab・Space・LShift・1〜6・B N V P C H G・F1）と重ならない
		AddBinding(GameAction::CameraReset, {Device::Keyboard, DIK_R});
		AddBinding(GameAction::CameraReset, {Device::Gamepad, XINPUT_GAMEPAD_RIGHT_THUMB});
		// プレイヤーのスキル。抜刀突進は E / RB、必殺は F / 左スティック押し込み（L3）
		AddBinding(GameAction::SkillDash, {Device::Keyboard, DIK_E});
		AddBinding(GameAction::SkillDash, {Device::Gamepad, XINPUT_GAMEPAD_RIGHT_SHOULDER});
		AddBinding(GameAction::SkillFinal, {Device::Keyboard, DIK_F});
		AddBinding(GameAction::SkillFinal, {Device::Gamepad, XINPUT_GAMEPAD_LEFT_THUMB});
		SetIgnoreLock(GameAction::Pause, true);
	}

	void GameInput::LoadThresholds()
	{
		std::ifstream input(PathManager::ResolveApplicationResource(kThresholdFile));
		if (!input)
		{
			return;
		}
		try
		{
			const nlohmann::json json = nlohmann::json::parse(input);
			for (size_t i = 0; i < kActionCount; ++i)
			{
				for (InputBinding& binding : bindings_[i])
				{
					if (binding.device == InputBinding::Device::Sensor)
					{
						binding.threshold = json.value(kActionNames[i], binding.threshold);
					}
				}
			}
		}
		catch (const std::exception& e)
		{
			Logger::Log("GameInput: sensor.json を読めません（既定のしきい値を使います）: " + std::string(e.what()) + "\n",
				Logger::LogLevel::Warning);
		}
	}

	bool GameInput::SaveThresholds() const
	{
		nlohmann::json json = nlohmann::json::object();
		for (size_t i = 0; i < kActionCount; ++i)
		{
			for (const InputBinding& binding : bindings_[i])
			{
				if (binding.device == InputBinding::Device::Sensor)
				{
					json[kActionNames[i]] = binding.threshold;
				}
			}
		}

		const auto path = PathManager::ResolveApplicationResource(kThresholdFile);
		std::error_code error;
		std::filesystem::create_directories(path.parent_path(), error);
		std::ofstream output(path);
		output << json.dump(2) << '\n';
		output.close();
		if (!output)
		{
			Logger::Log("GameInput: sensor.json を書き出せません: " + path.string() + "\n", Logger::LogLevel::Error);
			return false;
		}
		return true;
	}

	void GameInput::ResolveGamepad()
	{
		const Input* input = Input::GetInstance();
		// 今の台がつながっている間は変えない（2台目を挿しても、操作が途中で入れ替わらない）
		if (input->IsConnected(gamepadIndex_))
		{
			return;
		}
		for (DWORD i = 0; i < kGamepadSlotCount; ++i)
		{
			if (input->IsConnected(i))
			{
				gamepadIndex_ = i;
				return;
			}
		}
	}

	void GameInput::Update()
	{
		previous_ = current_;
		ResolveGamepad();

		// F1 か F2 でマウスカメラモードの入り切り。F1 はエンジンのマウス固定の切り替えでもあるので、同じ状態にそろえる。ロック中（ポーズなど）は固定を外してカーソルを戻す
		if (Input::GetInstance()->TriggerKeyRaw(DIK_F1) || Input::GetInstance()->TriggerKeyRaw(DIK_F2))
		{
			SetMouseCameraMode(!mouseCameraMode_);
		}
		const bool wantApplied = mouseCameraMode_ && !IsLocked();
		if (wantApplied != mouseCameraApplied_)
		{
			mouseCameraApplied_ = wantApplied;
			Input::GetInstance()->SetMouseLockEnabled(wantApplied);
			Input::GetInstance()->SetMouseVisible(!wantApplied);
		}

		for (size_t i = 0; i < kActionCount; ++i)
		{
			const GameAction action = static_cast<GameAction>(i);
			const bool rawPressed = ReadRawPressed(action);
			const bool blocked = IsBlocked(action);

			current_[i] = rawPressed && !blocked;

			// ロック解除の瞬間に押しっぱなしだった分は「押した瞬間」にしない
			if (wasBlocked_[i] && !blocked)
			{
				previous_[i] = current_[i];
			}
			wasBlocked_[i] = blocked;

#ifdef USE_IMGUI
			if (current_[i] && !previous_[i])
			{
				++debugTriggerCounts_[i];
			}
			if (!current_[i] && previous_[i])
			{
				++debugReleaseCounts_[i];
			}
#endif
		}
	}

	void GameInput::DrawImGui()
	{
#ifdef USE_IMGUI
		ImGui::Text("Locked: %s", IsLocked() ? "yes" : "no");
		for (size_t i = 0; i < std::size(kLockNames); ++i)
		{
			const InputLockReason reason = static_cast<InputLockReason>(i);
			bool locked = IsLockedBy(reason);
			if (ImGui::Checkbox(kLockNames[i], &locked))
			{
				if (locked)
				{
					Lock(reason);
				}
				else
				{
					Unlock(reason);
				}
			}
		}

		ImGui::Separator();
		if (ImGui::BeginTable("GameInputActions", 4, ImGuiTableFlags_Borders))
		{
			ImGui::TableSetupColumn("Action");
			ImGui::TableSetupColumn("Pressed");
			ImGui::TableSetupColumn("Triggered");
			ImGui::TableSetupColumn("Released");
			ImGui::TableHeadersRow();
			for (size_t i = 0; i < kActionCount; ++i)
			{
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(kActionNames[i]);
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(current_[i] ? "ON" : "-");
				ImGui::TableNextColumn();
				ImGui::Text("%d", debugTriggerCounts_[i]);
				ImGui::TableNextColumn();
				ImGui::Text("%d", debugReleaseCounts_[i]);
			}
			ImGui::EndTable();
		}

		if (ImGui::Button("Reset Counts"))
		{
			debugTriggerCounts_.fill(0);
			debugReleaseCounts_.fill(0);
		}

		// センサーの割り当てごとに、今の値としきい値を並べる。しきい値はここで触って決める
		ImGui::Separator();
		ImGui::TextUnformatted("センサー");
		const SensorInput* sensor = SensorInput::GetInstance();
		if (!sensor->IsConnected())
		{
			ImGui::TextDisabled("未接続（Settings の「システム > センサー入力」で接続）");
		}
		for (size_t i = 0; i < kActionCount; ++i)
		{
			for (size_t j = 0; j < bindings_[i].size(); ++j)
			{
				InputBinding& binding = bindings_[i][j];
				if (binding.device != InputBinding::Device::Sensor || !binding.sensorName)
				{
					continue;
				}
				ImGui::PushID(static_cast<int>(i * 100 + j));
				ImGui::Text("%s ← %s（今 %.1f / 最大 %.1f）%s", kActionNames[i], binding.sensorName,
							sensor->GetValue(binding.sensorName), sensor->GetMax(binding.sensorName),
							sensor->IsOn(binding.sensorName, binding.threshold) ? " ON" : "");
				ImGui::DragFloat(KCE::EditorWidgets::Property("しきい値"), &binding.threshold, 1.0f, 0.0f, 1023.0f, "%.1f");
				// 値を決め終わった（ドラッグを離した・入力を確定した）ら保存する
				if (ImGui::IsItemDeactivatedAfterEdit())
				{
					SaveThresholds();
				}
				ImGui::PopID();
			}
		}
#endif
	}

	void GameInput::AddBinding(GameAction action, const InputBinding& binding)
	{
		bindings_[ToIndex(action)].push_back(binding);
	}

	void GameInput::ClearBindings(GameAction action)
	{
		bindings_[ToIndex(action)].clear();
	}

	void GameInput::SetIgnoreLock(GameAction action, bool ignore)
	{
		ignoreLock_[ToIndex(action)] = ignore;
	}

	bool GameInput::IsPressed(GameAction action) const
	{
		return current_[ToIndex(action)];
	}

	bool GameInput::IsTriggered(GameAction action) const
	{
		const size_t i = ToIndex(action);
		return current_[i] && !previous_[i];
	}

	bool GameInput::IsReleased(GameAction action) const
	{
		const size_t i = ToIndex(action);
		return !current_[i] && previous_[i];
	}


	Vector2 GameInput::GetMoveVector() const
	{
		if (IsLocked())
		{
			return {0.0f, 0.0f};
		}

		// スティックを大きく倒しているときはアナログのまま返す（長さは 1 まで）
		const Vector2 stick = Input::GetInstance()->GetLeftStick(gamepadIndex_);
		const float stickLength = std::sqrt(stick.x * stick.x + stick.y * stick.y);
		if (stickLength > kStickAnalogDeadZone)
		{
			const float scale = stickLength > 1.0f ? 1.0f / stickLength : 1.0f;
			return {stick.x * scale, stick.y * scale};
		}

		// キーボードと十字キー。斜めが速くならないように正規化する
		Vector2 digital{0.0f, 0.0f};
		digital.x += IsPressed(GameAction::MoveRight) ? 1.0f : 0.0f;
		digital.x -= IsPressed(GameAction::MoveLeft) ? 1.0f : 0.0f;
		digital.y += IsPressed(GameAction::MoveForward) ? 1.0f : 0.0f;
		digital.y -= IsPressed(GameAction::MoveBack) ? 1.0f : 0.0f;
		const float length = std::sqrt(digital.x * digital.x + digital.y * digital.y);
		if (length > 1.0f)
		{
			digital.x /= length;
			digital.y /= length;
		}
		return digital;
	}

	Vector2 GameInput::GetCameraVector() const
	{
		if (IsLocked())
		{
			return {0.0f, 0.0f};
		}

		Vector2 result{0.0f, 0.0f};
		// 右スティック。デッドゾーンの外だけ、デッドゾーンの分を引いて 0 から立ち上がるようにする
		const Vector2 stick = Input::GetInstance()->GetRightStick(gamepadIndex_);
		const float stickLength = std::sqrt(stick.x * stick.x + stick.y * stick.y);
		if (stickLength > kCameraStickDeadZone)
		{
			const float raw = (stickLength - kCameraStickDeadZone) / (1.0f - kCameraStickDeadZone);
			const float scaled = raw < 1.0f ? raw : 1.0f;
			result.x += stick.x / stickLength * scaled;
			result.y += stick.y / stickLength * scaled;
		}

		// キーボード。Z/X で左右、T/F で上下
		const Input* input = Input::GetInstance();
		result.x += (input->PushKey(DIK_X) ? 1.0f : 0.0f) - (input->PushKey(DIK_Z) ? 1.0f : 0.0f);
		result.y += (input->PushKey(DIK_T) ? 1.0f : 0.0f) - (input->PushKey(DIK_F) ? 1.0f : 0.0f);

		const float length = std::sqrt(result.x * result.x + result.y * result.y);
		if (length > 1.0f)
		{
			result.x /= length;
			result.y /= length;
		}
		return result;
	}

	Vector2 GameInput::GetCameraMouseDelta() const
	{
		if (!mouseCameraApplied_ || IsLocked())
		{
			return {0.0f, 0.0f};
		}
		const Input* input = Input::GetInstance();
		// 画面の下方向が正なので、y は上が正になるよう反転する
		return {input->GetMouseDeltaX(), -input->GetMouseDeltaY()};
	}

	void GameInput::SetMouseCameraMode(bool enabled)
	{
		mouseCameraMode_ = enabled;
	}

	void GameInput::SetVibration(uint16_t leftMotor, uint16_t rightMotor)
	{
		Input::GetInstance()->SetVibration(gamepadIndex_, leftMotor, rightMotor);
	}

	void GameInput::StopVibration()
	{
		Input::GetInstance()->SetVibration(gamepadIndex_, 0, 0);
	}

	void GameInput::Lock(InputLockReason reason)
	{
		lockMask_ |= ToBit(reason);
	}

	void GameInput::Unlock(InputLockReason reason)
	{
		lockMask_ &= ~ToBit(reason);
	}

	bool GameInput::IsLockedBy(InputLockReason reason) const
	{
		return (lockMask_ & ToBit(reason)) != 0;
	}

	bool GameInput::ReadRawPressed(GameAction action) const
	{
		const Input* input = Input::GetInstance();
		for (const InputBinding& binding : bindings_[ToIndex(action)])
		{
			bool pressed = false;
			switch (binding.device)
			{
			case InputBinding::Device::Keyboard:
				pressed = input->PushKey(static_cast<BYTE>(binding.code));
				break;
			case InputBinding::Device::Gamepad:
				pressed = input->IsButtonPressed(gamepadIndex_, binding.code);
				break;
			case InputBinding::Device::Mouse:
				pressed = mouseEnabled_ && input->IsMouseButtonPressed(static_cast<int>(binding.code));
				break;
			case InputBinding::Device::GamepadStickPlus:
				pressed = GetStickAxisValue(gamepadIndex_, static_cast<InputBinding::GamepadAxis>(binding.code)) >= kStickDigitalThreshold;
				break;
			case InputBinding::Device::GamepadStickMinus:
				pressed = GetStickAxisValue(gamepadIndex_, static_cast<InputBinding::GamepadAxis>(binding.code)) <= -kStickDigitalThreshold;
				break;
			case InputBinding::Device::Sensor:
				// フレーム中の最大で見るので、1 フレームより短い押下も拾える
				pressed = binding.sensorName && SensorInput::GetInstance()->IsOn(binding.sensorName, binding.threshold);
				break;
			}
			if (pressed)
			{
				return true;
			}
		}
		return false;
	}

	bool GameInput::IsBlocked(GameAction action) const
	{
		return IsLocked() && !ignoreLock_[ToIndex(action)];
	}
} // namespace KCE
