#include "SoundBoard.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

#include "base/Logger.h"
#include "engine/base/PathManager.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#include "manager/editor/DebugUIManager.h"
#endif

namespace
{
constexpr char kListPath[] = "json/audio/sounds.json";
constexpr char kAudioDirectory[] = "audio/";
// KCE::Audio に登録する名前の頭。ほかで読んだ音とぶつからないようにする
constexpr char kKeyPrefix[] = "board/";
constexpr int kJsonIndent = 2;
// 同時に鳴らせる数の上限。その数だけ波形をメモリに持つので、増やしすぎない
constexpr int kMaxVoices = 8;
// JSON に voices が無いとき
constexpr int kDefaultVoices = 2;
// ピッチのゆらぎの上限（半音）。1オクターブ
constexpr float kMaxPitchRange = 12.0f;
constexpr float kMaxFadeSec = 10.0f;
// 負けた時の BGM: 沈みきるまでの秒、音量の倍率、再生の速さ（下げると低くこもる）
constexpr float kSinkSec = 0.6f;
constexpr float kSinkBgmGain = 0.3f;
constexpr float kSinkBgmSpeed = 0.84f;

// KCE::SoundGroup と同じ並び
constexpr const char* kGroupNames[] = { "BGM", "SE", "Voice", "Ambient" };

KCE::SoundGroup ParseGroup(const std::string& name)
{
	for (size_t i = 0; i < std::size(kGroupNames); ++i)
	{
		if (name == kGroupNames[i])
		{
			return static_cast<KCE::SoundGroup>(i);
		}
	}
	return KCE::SoundGroup::SE;
}

/** @brief 保存用に桁を丸める。float のまま書くと 0.8 が 0.800000011920929 になって読みにくい */
double RoundForSave(float value)
{
	constexpr double kSaveScale = 1000.0;
	return std::round(static_cast<double>(value) * kSaveScale) / kSaveScale;
}
} // namespace

SoundBoard& SoundBoard::GetInstance()
{
	static SoundBoard instance;
	return instance;
}

void SoundBoard::Initialize()
{
	Reload();
#ifdef USE_IMGUI
	KCE::DebugUIManager::GetInstance()->RegisterSettingsPage(this, "システム", "ゲームの音", [this]() { this->DrawImGui(); });
#endif
}

void SoundBoard::Finalize()
{
#ifdef USE_IMGUI
	if (KCE::DebugUIManager::HasInstance())
	{
		KCE::DebugUIManager::GetInstance()->Unregister(this);
	}
#endif
	UnloadClips();
	sounds_.clear();
	indices_.clear();
	bgmName_.clear();
	ambientName_.clear();
}

void SoundBoard::Update(float realDt)
{
	time_ += realDt;

	KCE::Audio* audio = KCE::Audio::GetInstance();
	const float step = loopFadeSec_ > 0.0f ? realDt / loopFadeSec_ : 1.0f;
	for (Sound& sound : sounds_)
	{
		if (sound.loopKey.empty() || sound.loopGain == sound.loopTarget)
		{
			continue;
		}
		sound.loopGain = sound.loopGain < sound.loopTarget
			? (std::min)(sound.loopGain + step, sound.loopTarget)
			: (std::max)(sound.loopGain - step, sound.loopTarget);
		if (sound.loopGain <= 0.0f)
		{
			StopLoop(sound);
			continue;
		}
		audio->SetVolume(sound.loopKey, sound.loopGain * sound.volume * GetGroupVolume(sound.group));
	}

	if (!sinking_ || sink01_ >= 1.0f)
	{
		return;
	}
	sink01_ = (std::min)(sink01_ + realDt / kSinkSec, 1.0f);
	sinkGain_ = 1.0f + (kSinkBgmGain - 1.0f) * sink01_;
	ApplyLoopVolumes();
	for (const Sound& sound : sounds_)
	{
		if (!sound.loopKey.empty() && sound.group == KCE::SoundGroup::BGM)
		{
			audio->SetSpeed(sound.loopKey, 1.0f + (kSinkBgmSpeed - 1.0f) * sink01_);
		}
	}
}

void SoundBoard::Stop(std::string_view name)
{
	if (const Sound* sound = Find(name))
	{
		for (const Clip& clip : sound->clips)
		{
			for (const std::string& key : clip.keys)
			{
				KCE::Audio::GetInstance()->StopWave(key);
			}
		}
	}
}

void SoundBoard::SetBgmSink(bool sink)
{
	sinking_ = sink;
	if (sink || sink01_ <= 0.0f)
	{
		return;
	}
	for (Sound& sound : sounds_)
	{
		if (!sound.loopKey.empty() && sound.group == KCE::SoundGroup::BGM)
		{
			StopLoop(sound);
		}
	}
	sink01_ = 0.0f;
	sinkGain_ = 1.0f;
}

// ------------------------------------------------------------
// 鳴らす
// ------------------------------------------------------------
SoundBoard::Sound* SoundBoard::Find(std::string_view name)
{
	const auto it = indices_.find(name);
	return it != indices_.end() ? &sounds_[it->second] : nullptr;
}

void SoundBoard::Play(std::string_view name, float volumeScale, float semitones)
{
	Sound* sound = Find(name);
	if (!sound)
	{
		ReportMissing(name, "一覧（json/audio/sounds.json）に無い");
		return;
	}
	if (!PlayOne(*sound, volumeScale, semitones))
	{
		return;
	}
	for (const std::string& layerName : sound->layers)
	{
		if (Sound* layer = Find(layerName))
		{
			PlayOne(*layer, volumeScale, semitones);
		}
		else
		{
			ReportMissing(layerName, "一覧（json/audio/sounds.json）に無い");
		}
	}
}

bool SoundBoard::PlayOne(Sound& sound, float volumeScale, float semitones)
{
	// ループで流している最中のものは、単発で鳴らし直さない（登録名が同じなので、ループが切れてしまう）
	if (!sound.loopKey.empty())
	{
		return false;
	}
	// 同じ音が短い間に何度も来たら間引く（3体に同時に当たったときに、音量が跳ね上がるのを防ぐ）
	if (sound.played && time_ - sound.lastPlayTime < sound.minIntervalSec)
	{
		return false;
	}
	sound.played = true;
	sound.lastPlayTime = time_;

	if (sound.clips.empty())
	{
		// 重ねる音だけ先にそろっていることもあるので、true で返して layers は鳴らす
		ReportMissing(sound.name, "使えるファイルが無い");
		return true;
	}

	// ファイルが複数あるなら、直前と違うものを選ぶ
	size_t clipIndex = 0;
	if (sound.clips.size() > 1)
	{
		std::uniform_int_distribution<size_t> offset(1, sound.clips.size() - 1);
		clipIndex = (sound.lastClip + offset(random_)) % sound.clips.size();
	}
	sound.lastClip = clipIndex;

	Clip& clip = sound.clips[clipIndex];
	const std::string& key = clip.keys[clip.nextKey];
	clip.nextKey = (clip.nextKey + 1) % clip.keys.size();

	KCE::SoundSettings settings;
	settings.volume = sound.volume * GetGroupVolume(sound.group) * volumeScale;
	if (sound.pitchRange > 0.0f)
	{
		std::uniform_real_distribution<float> sway(-sound.pitchRange, sound.pitchRange);
		semitones += sway(random_);
	}
	if (semitones != 0.0f)
	{
		settings.speed = KCE::Audio::SemitonesToSpeed(semitones);
	}

	// 音量とピッチは再生前に決めておく（鳴り始めてから変えると頭が聞こえてしまう）
	KCE::Audio* audio = KCE::Audio::GetInstance();
	audio->StopWave(key);
	audio->SetSoundSettings(key, settings);
	audio->PlayWave(key);
	return true;
}

void SoundBoard::ReportMissing(std::string_view name, const char* reason)
{
	if (reported_.find(name) != reported_.end())
	{
		return;
	}
	reported_.emplace(name);
	KCE::Logger::Log("SoundBoard: \"" + std::string(name) + "\" は鳴らさない（" + reason + "）\n", KCE::Logger::LogLevel::Warning);
}

// ------------------------------------------------------------
// ループ（BGM・環境音）
// ------------------------------------------------------------
void SoundBoard::SetLoop(std::string& current, std::string_view next)
{
	if (current == next)
	{
		return;
	}
	if (Sound* sound = Find(current))
	{
		sound->loopTarget = 0.0f;
	}
	current = next;
	StartLoop(current);
}

void SoundBoard::StartLoop(std::string_view name)
{
	if (name.empty())
	{
		return;
	}
	Sound* sound = Find(name);
	if (!sound || sound->clips.empty())
	{
		ReportMissing(name, sound ? "使えるファイルが無い" : "一覧（json/audio/sounds.json）に無い");
		return;
	}
	sound->loopTarget = 1.0f;
	if (!sound->loopKey.empty())
	{
		// 消えかけの途中で戻ってきた。頭からやり直さず、そのまま音量を戻す
		return;
	}
	sound->loopKey = sound->clips.front().keys.front();
	sound->loopGain = 0.0f;

	KCE::SoundSettings settings;
	settings.volume = 0.0f;
	KCE::Audio* audio = KCE::Audio::GetInstance();
	audio->SetSoundSettings(sound->loopKey, settings);
	audio->PlayWave(sound->loopKey, true);
}

void SoundBoard::StopLoop(Sound& sound)
{
	KCE::Audio::GetInstance()->StopWave(sound.loopKey);
	sound.loopKey.clear();
	sound.loopGain = 0.0f;
	sound.loopTarget = 0.0f;
}

void SoundBoard::SetUserVolume(float bgm, float se)
{
	userBgmVolume_ = std::clamp(bgm, 0.0f, 1.0f);
	userSeVolume_ = std::clamp(se, 0.0f, 1.0f);
	ApplyLoopVolumes();
}

void SoundBoard::SetBgmDuck(float scale)
{
	bgmDuck_ = std::clamp(scale, 0.0f, 1.0f);
	ApplyLoopVolumes();
}

void SoundBoard::ApplyLoopVolumes() const
{
	for (const Sound& sound : sounds_)
	{
		if (!sound.loopKey.empty())
		{
			KCE::Audio::GetInstance()->SetVolume(sound.loopKey, sound.loopGain * sound.volume * GetGroupVolume(sound.group));
		}
	}
}

void SoundBoard::ApplyMasterVolume() const
{
	// 確認用の起動（FF_BACKGROUND）は、ほかの作業の邪魔をしないように音を出さない
	const bool isBackgroundLaunch = GetEnvironmentVariableW(L"FF_BACKGROUND", nullptr, 0) > 0;
	KCE::Audio::GetInstance()->SetMasterVolume(mute_ || isBackgroundLaunch ? 0.0f : masterVolume_);
}

// ------------------------------------------------------------
// 読み書き
// ------------------------------------------------------------
void SoundBoard::Reload()
{
	UnloadClips();
	reported_.clear();
	LoadList();
	for (Sound& sound : sounds_)
	{
		LoadClips(sound);
	}
	ApplyMasterVolume();
	// 鳴っていたループは、新しい中身でつなぎ直す
	StartLoop(bgmName_);
	StartLoop(ambientName_);
}

bool SoundBoard::LoadList()
{
	std::ifstream input(KCE::PathManager::ResolveApplicationResource(kListPath));
	const nlohmann::json json = input ? nlohmann::json::parse(input, nullptr, false) : nlohmann::json();
	if (!json.is_object() || !json.contains("sounds") || !json["sounds"].is_array())
	{
		KCE::Logger::Log(std::string("SoundBoard: ") + kListPath + " を読めません（今の一覧のまま）\n", KCE::Logger::LogLevel::Warning);
		return false;
	}

	// 途中で型の間違いが見つかったら全部やめたいので、別の入れ物に読んでから差し替える
	std::vector<Sound> loaded;
	try
	{
		for (const nlohmann::json& item : json["sounds"])
		{
			Sound sound;
			sound.name = item.value("name", std::string());
			sound.note = item.value("note", std::string());
			sound.files = item.value("files", std::vector<std::string>());
			sound.layers = item.value("layers", std::vector<std::string>());
			sound.group = ParseGroup(item.value("group", std::string("SE")));
			sound.volume = std::clamp(item.value("volume", 1.0f), 0.0f, 1.0f);
			sound.pitchRange = std::clamp(item.value("pitchRange", 0.0f), 0.0f, kMaxPitchRange);
			sound.minIntervalSec = (std::max)(item.value("minIntervalSec", 0.0f), 0.0f);
			sound.voices = std::clamp(item.value("voices", kDefaultVoices), 1, kMaxVoices);
			loaded.push_back(std::move(sound));
		}
		masterVolume_ = std::clamp(json.value("masterVolume", 1.0f), 0.0f, 1.0f);
		mute_ = json.value("mute", false);
		loopFadeSec_ = std::clamp(json.value("loopFadeSec", 1.0f), 0.0f, kMaxFadeSec);
		const nlohmann::json groups = json.value("groupVolumes", nlohmann::json::object());
		for (size_t i = 0; i < kGroupCount; ++i)
		{
			groupVolumes_[i] = std::clamp(groups.value(kGroupNames[i], 1.0f), 0.0f, 1.0f);
		}
	}
	catch (const nlohmann::json::exception& e)
	{
		KCE::Logger::Log(std::string("SoundBoard: ") + kListPath + " の書き方が違います（今の一覧のまま）: " + e.what() + "\n", KCE::Logger::LogLevel::Error);
		return false;
	}

	sounds_ = std::move(loaded);
	indices_.clear();
	for (size_t i = 0; i < sounds_.size(); ++i)
	{
		indices_.emplace(sounds_[i].name, i);
	}
	return true;
}

bool SoundBoard::SaveList() const
{
	// 項目の並びを保ちたいので ordered_json を使う
	nlohmann::ordered_json root;
	root["masterVolume"] = RoundForSave(masterVolume_);
	root["mute"] = mute_;
	root["loopFadeSec"] = RoundForSave(loopFadeSec_);
	for (size_t i = 0; i < kGroupCount; ++i)
	{
		root["groupVolumes"][kGroupNames[i]] = RoundForSave(groupVolumes_[i]);
	}
	root["sounds"] = nlohmann::ordered_json::array();
	for (const Sound& sound : sounds_)
	{
		nlohmann::ordered_json item;
		item["name"] = sound.name;
		item["note"] = sound.note;
		item["files"] = sound.files;
		item["layers"] = sound.layers;
		item["group"] = kGroupNames[static_cast<size_t>(sound.group)];
		item["volume"] = RoundForSave(sound.volume);
		item["pitchRange"] = RoundForSave(sound.pitchRange);
		item["minIntervalSec"] = RoundForSave(sound.minIntervalSec);
		item["voices"] = sound.voices;
		root["sounds"].push_back(std::move(item));
	}

	const auto fullPath = KCE::PathManager::ResolveApplicationResource(kListPath);
	std::ofstream output(fullPath);
	output << root.dump(kJsonIndent) << '\n';
	output.close();
	if (!output)
	{
		KCE::Logger::Log("SoundBoard: " + fullPath.string() + " を書き出せません\n", KCE::Logger::LogLevel::Error);
		return false;
	}
	return true;
}

void SoundBoard::LoadClips(Sound& sound)
{
	KCE::Audio* audio = KCE::Audio::GetInstance();
	const bool isLoop = sound.group == KCE::SoundGroup::BGM || sound.group == KCE::SoundGroup::Ambient;
	// BGM と環境音は重ならないので1つでいい（長いので、増やすとメモリを食う）
	const int voices = isLoop ? 1 : sound.voices;
	for (const std::string& file : sound.files)
	{
		std::error_code error;
		if (!std::filesystem::is_regular_file(KCE::PathManager::ResolveApplicationResource(kAudioDirectory + file), error))
		{
			continue;
		}
		Clip clip;
		for (int i = 0; i < voices; ++i)
		{
			std::string key = kKeyPrefix + sound.name + "/" + file + "#" + std::to_string(i);
			audio->Load(key, file, sound.group);
			if (!audio->IsLoaded(key))
			{
				break;
			}
			clip.keys.push_back(std::move(key));
		}
		if (!clip.keys.empty())
		{
			sound.clips.push_back(std::move(clip));
		}
	}
}

void SoundBoard::UnloadClips()
{
	KCE::Audio* audio = KCE::Audio::GetInstance();
	for (Sound& sound : sounds_)
	{
		if (!sound.loopKey.empty())
		{
			StopLoop(sound);
		}
		for (const Clip& clip : sound.clips)
		{
			for (const std::string& key : clip.keys)
			{
				audio->UnloadWave(key);
			}
		}
		sound.clips.clear();
		sound.lastClip = 0;
	}
}

// ------------------------------------------------------------
// ImGui
// ------------------------------------------------------------
void SoundBoard::DrawImGui()
{
#ifdef USE_IMGUI
	constexpr float kIntervalDragSpeed = 0.005f;
	constexpr float kMaxIntervalSec = 5.0f;
	constexpr ImVec4 kMissingColor = { 0.6f, 0.6f, 0.6f, 1.0f };

	if (ImGui::Button("Save"))
	{
		SaveList();
	}
	ImGui::SameLine();
	// ファイルを足したあとに押せば、ゲームを止めずに鳴る。保存していない変更は消える
	if (ImGui::Button("読み直す（JSON と音のファイル）"))
	{
		Reload();
	}
	ImGui::SameLine();
	ImGui::TextDisabled("%s", kListPath);

	bool changed = ImGui::Checkbox("ミュート", &mute_);
	changed |= ImGui::SliderFloat("全体の音量", &masterVolume_, 0.0f, 1.0f, "%.2f");
	if (changed)
	{
		ApplyMasterVolume();
	}
	bool loopVolumeChanged = false;
	for (size_t i = 0; i < kGroupCount; ++i)
	{
		loopVolumeChanged |= ImGui::SliderFloat(kGroupNames[i], &groupVolumes_[i], 0.0f, 1.0f, "%.2f");
	}
	ImGui::SliderFloat("BGM・環境音のフェード秒", &loopFadeSec_, 0.0f, kMaxFadeSec, "%.1f");
	ImGui::Text("BGM: %s   環境音: %s", bgmName_.empty() ? "-" : bgmName_.c_str(), ambientName_.empty() ? "-" : ambientName_.c_str());

	ImGui::SeparatorText("音の一覧（灰色はファイルがまだ無い）");
	for (Sound& sound : sounds_)
	{
		ImGui::PushID(sound.name.c_str());
		if (ImGui::SmallButton("試聴"))
		{
			// ゲーム中と同じ鳴り方（重ねる音・ゆらぎ込み）で鳴らす。連打できるように間隔だけ忘れる
			sound.played = false;
			Play(sound.name);
		}
		ImGui::SameLine();
		if (ImGui::SmallButton("止める"))
		{
			for (const Clip& clip : sound.clips)
			{
				for (const std::string& key : clip.keys)
				{
					// ゲームが流しているループは触らない
					if (key != sound.loopKey)
					{
						KCE::Audio::GetInstance()->StopWave(key);
					}
				}
			}
		}
		ImGui::SameLine();
		const bool missing = sound.clips.empty();
		if (missing)
		{
			ImGui::PushStyleColor(ImGuiCol_Text, kMissingColor);
		}
		const bool open = ImGui::TreeNode("detail", "%s  (%d/%d)  %s", sound.name.c_str(), static_cast<int>(sound.clips.size()), static_cast<int>(sound.files.size()), sound.note.c_str());
		if (missing)
		{
			ImGui::PopStyleColor();
		}
		if (open)
		{
			loopVolumeChanged |= ImGui::SliderFloat("音量", &sound.volume, 0.0f, 1.0f, "%.2f");
			ImGui::SliderFloat("ピッチのゆらぎ（±半音）", &sound.pitchRange, 0.0f, kMaxPitchRange, "%.1f");
			ImGui::DragFloat("最短間隔（秒）", &sound.minIntervalSec, kIntervalDragSpeed, 0.0f, kMaxIntervalSec, "%.3f");
			ImGui::SliderInt("同時に鳴らせる数（Save して読み直すと効く）", &sound.voices, 1, kMaxVoices);
			for (const std::string& file : sound.files)
			{
				ImGui::BulletText("audio/%s", file.c_str());
			}
			for (const std::string& layer : sound.layers)
			{
				ImGui::BulletText("重ねる: %s", layer.c_str());
			}
			ImGui::TreePop();
		}
		ImGui::PopID();
	}

	// 効果音は次に鳴らすときに効く。鳴りっぱなしのループだけ、その場で反映する
	if (loopVolumeChanged)
	{
		ApplyLoopVolumes();
	}
#endif
}
