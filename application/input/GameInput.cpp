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
		// 見るゲームパッドの番号。今は1人プレイ前提
		constexpr DWORD kGamepadIndex = 0;

		// スティックをデジタル入力（押した/押していない）として扱うためのしきい値
		constexpr float kStickDigitalThreshold = 0.5f;

		// GetMoveVector でスティックの入力を無視してキーボード入力を使うしきい値（デッドゾーンより少し大きめ）
		constexpr float kStickAnalogDeadZone = 0.2f;

		// 圧力センサーを押したとみなす値（analogRead の 0〜1023）の既定値。Settings の「デバッグ > ゲーム入力」で調整して保存する
		constexpr float kPressThreshold = 600.0f;

		// しきい値の保存先（application/Resources から）。アクション名ごとに 1 つ
		constexpr char kThresholdFile[] = "json/input/sensor.json";

		float GetStickAxisValue(InputBinding::GamepadAxis axis)
		{
			const Input* input = Input::GetInstance();
			switch (axis)
			{
			case InputBinding::GamepadAxis::LeftStickX:
				return input->GetLeftStick(kGamepadIndex).x;
			case InputBinding::GamepadAxis::LeftStickY:
				return input->GetLeftStick(kGamepadIndex).y;
			case InputBinding::GamepadAxis::RightStickX:
				return input->GetRightStick(kGamepadIndex).x;
			case InputBinding::GamepadAxis::RightStickY:
				return input->GetRightStick(kGamepadIndex).y;
			}
			return 0.0f;
		}

		// デバッグ表示用の名前。enum の並びと合わせる
		constexpr const char* kActionNames[] = {"Primary", "Secondary", "Pause", "Select"};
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

	void GameInput::Update()
	{
		previous_ = current_;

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


	void GameInput::SetVibration(uint16_t leftMotor, uint16_t rightMotor)
	{
		Input::GetInstance()->SetVibration(kGamepadIndex, leftMotor, rightMotor);
	}

	void GameInput::StopVibration()
	{
		Input::GetInstance()->SetVibration(kGamepadIndex, 0, 0);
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
				pressed = input->IsButtonPressed(kGamepadIndex, binding.code);
				break;
			case InputBinding::Device::Mouse:
				pressed = mouseEnabled_ && input->IsMouseButtonPressed(static_cast<int>(binding.code));
				break;
			case InputBinding::Device::GamepadStickPlus:
				pressed = GetStickAxisValue(static_cast<InputBinding::GamepadAxis>(binding.code)) >= kStickDigitalThreshold;
				break;
			case InputBinding::Device::GamepadStickMinus:
				pressed = GetStickAxisValue(static_cast<InputBinding::GamepadAxis>(binding.code)) <= -kStickDigitalThreshold;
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
