#include "AttackEditor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

#include "base/Logger.h"
#include "combat/BossAttackTable.h"
#include "combat/CombatDebugDraw.h"
#include "combat/ComboTuning.h"
#include "combat/DodgeTuning.h"
#include "combat/NoiseSoldier.h"
#include "combat/ParryTuning.h"
#include "combat/RushEnemy.h"
#include "engine/base/PathManager.h"
#include "feedback/AttackCue.h"
#include "math/Vector4.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

using KCE::Vector3;
using KCE::Vector4;

namespace
{
// --- 時間 ---
// 帯の最短の長さ（秒）。0 にすると帯が消えて掴めなくなる
constexpr float kMinBandSec = 0.02f;
// 0 割りよけ
constexpr float kMinDivisor = 0.001f;
// 時間軸の右端に足す余白（秒）
constexpr float kTailSec = 0.15f;
// 再生速度のスライダーの範囲
constexpr float kMinPlaySpeed = 0.1f;
constexpr float kMaxPlaySpeed = 2.0f;
// 連続攻撃の2発目以降の判定を、プレビューで光らせておく長さ（秒）
constexpr float kStrikeFlashSec = 0.12f;

// --- 時間軸の見た目（ピクセル） ---
constexpr float kPadding = 12.0f;
constexpr float kRulerHeight = 20.0f;
constexpr float kBandHeight = 34.0f;
constexpr float kMarkerRowHeight = 16.0f;
constexpr float kHandleHalfWidth = 5.0f;
constexpr float kTickSec = 0.1f;
constexpr float kLabelTickSec = 0.5f;
constexpr float kTickHeight = 5.0f;
constexpr float kLabelTickHeight = 9.0f;
constexpr float kCueMarkHalf = 6.0f;

#ifdef USE_IMGUI
// 色（帯は予兆＝橙、判定＝赤、隙＝青）
constexpr ImU32 kTelegraphColor = IM_COL32(230, 160, 40, 255);
constexpr ImU32 kActiveColor = IM_COL32(220, 60, 60, 255);
constexpr ImU32 kRecoveryColor = IM_COL32(70, 130, 210, 255);
constexpr ImU32 kParryWindowColor = IM_COL32(80, 200, 120, 200);
constexpr ImU32 kDodgeWindowColor = IM_COL32(60, 200, 230, 200);
constexpr ImU32 kCueColor = IM_COL32(255, 255, 255, 255);
constexpr ImU32 kCursorColor = IM_COL32(255, 255, 90, 255);
constexpr ImU32 kGuideColor = IM_COL32(255, 255, 255, 110);
constexpr ImU32 kRulerBackColor = IM_COL32(30, 30, 36, 255);
constexpr ImU32 kTickColor = IM_COL32(170, 170, 180, 255);
constexpr ImU32 kBandTextColor = IM_COL32(20, 20, 20, 255);
constexpr ImU32 kHandleColor = IM_COL32(255, 255, 255, 230);

// ウィンドウと一覧の大きさ
constexpr float kWindowWidth = 900.0f;
constexpr float kWindowHeight = 720.0f;
constexpr float kListWidth = 210.0f;
// 一覧の高さ（下に新規・複製・削除のボタンを置く）
constexpr float kListHeight = 300.0f;
constexpr float kItemWidth = 160.0f;
#endif

// --- プレビューの色（HDR）---
constexpr Vector4 kPreviewActiveColor = { 3.0f, 0.5f, 0.4f, 1.0f };
constexpr Vector4 kPreviewDimColor = { 1.6f, 1.4f, 0.4f, 1.0f };
constexpr Vector4 kPreviewDummyColor = { 0.4f, 1.6f, 2.4f, 1.0f };
// ダミーの印の半径（m）と、判定の球の高さ（m）
constexpr float kDummyMarkRadius = 0.5f;
constexpr float kPreviewHeight = 0.9f;
// 向きを決められないときに使う向き
constexpr Vector3 kFallbackDirection = { 0.0f, 0.0f, -1.0f };
constexpr float kDegToRad = 0.0174532925f;

// Boss の BossAttackType と同じ並び（ImGui のコンボ用）
constexpr const char* kTypeNames[] = { "Rush（突進）", "Slam（叩きつけ）", "Combo（連続攻撃）", "Wave（衝撃波）" };

Vector3 HorizontalDirection(const Vector3& from, const Vector3& to)
{
	const float dx = to.x - from.x;
	const float dz = to.z - from.z;
	const float length = std::sqrt(dx * dx + dz * dz);
	if (length < kMinDivisor)
	{
		return kFallbackDirection;
	}
	return { dx / length, 0.0f, dz / length };
}

Vector3 RotateY(const Vector3& v, float radians)
{
	const float c = std::cos(radians);
	const float s = std::sin(radians);
	return { v.x * c + v.z * s, 0.0f, -v.x * s + v.z * c };
}

float BossActiveLength(const BossAttackDef& d)
{
	switch (d.type)
	{
	case BossAttackType::Rush:
		return d.range / (std::max)(d.speed, kMinDivisor);
	case BossAttackType::Combo:
		return static_cast<float>((std::max)(d.hitCount, 1) - 1) * d.hitIntervalSec + d.activeSec;
	default:
		return d.activeSec;
	}
}
} // namespace

// ------------------------------------------------------------
// コンボの技の名前（ComboTuning::steps と同じ並び）
constexpr const char* kMoveNames[ComboTuning::kMoveCount] = { "コンボ 1 段目", "コンボ 2 段目", "コンボ 3 段目", "コンボ 4 段目", "コンボ 5 段目", "薙ぎ払い", "突き" };

// ------------------------------------------------------------
// 一覧
// ------------------------------------------------------------
size_t AttackEditor::EntryCount() const
{
	return ComboTuning::kMoveCount + (context_.bossTable ? context_.bossTable->GetCount() : 0) + 2;
}

AttackEditor::Selection AttackEditor::GetSelection(size_t entry) const
{
	size_t i = entry;
	if (i < ComboTuning::kMoveCount)
	{
		return { Kind::ComboStep, i };
	}
	i -= ComboTuning::kMoveCount;
	const size_t bossCount = context_.bossTable ? context_.bossTable->GetCount() : 0;
	if (i < bossCount)
	{
		return { Kind::Boss, i };
	}
	i -= bossCount;
	return { i == 0 ? Kind::Soldier : Kind::Rusher, 0 };
}

void AttackEditor::ClampSelection()
{
	const size_t count = EntryCount();
	if (selected_ >= count)
	{
		selected_ = count - 1;
	}
}

void AttackEditor::FormatEntryLabel(size_t entry, char* buffer, size_t length) const
{
	const Selection s = GetSelection(entry);
	switch (s.kind)
	{
	case Kind::ComboStep:
		snprintf(buffer, length, "プレイヤー %s", kMoveNames[s.index]);
		break;
	case Kind::Boss:
		snprintf(buffer, length, "ボス: %s", context_.bossTable->Get(s.index).name.c_str());
		break;
	case Kind::Soldier:
		snprintf(buffer, length, "ノイズ兵: 殴り");
		break;
	case Kind::Rusher:
		snprintf(buffer, length, "突進型: 突進");
		break;
	}
}

// ------------------------------------------------------------
// 時間軸のモデル
// ------------------------------------------------------------
AttackCueLead AttackEditor::GetLead() const
{
	const float parry = context_.parry ? context_.parry->windowBeforeSec : 0.0f;
	const float dodge = context_.dodge ? context_.dodge->justBeforeSec : 0.0f;
	return { context_.parry ? context_.parry->cueLeadSec : 0.0f, (std::max)(parry, dodge) };
}

bool AttackEditor::BuildTimeline(const Selection& selection, Timeline& out) const
{
	out = Timeline{};
#ifdef USE_IMGUI
	constexpr const char* kAnticipation = "構え";
	constexpr const char* kTelegraph = "予兆";
	constexpr const char* kActive = "判定";
	constexpr const char* kRecover = "戻り";
	constexpr const char* kRecoverEnemy = "隙";
	switch (selection.kind)
	{
	case Kind::ComboStep:
	{
		if (!context_.combo)
		{
			return false;
		}
		const ComboStepTuning& s = context_.combo->steps[selection.index];
		out.bands = { Band{ kAnticipation, kTelegraphColor, s.anticipationSec }, Band{ kActive, kActiveColor, s.activeSec }, Band{ kRecover, kRecoveryColor, s.recoverySec } };
		// 締めの技は次へつながらない
		if (selection.index != context_.combo->GetStepCount() - 1 && selection.index != ComboTuning::kSweep)
		{
			out.chainTime = s.anticipationSec + s.activeSec + s.chainStartSec;
		}
		break;
	}
	case Kind::Boss:
	{
		if (!context_.bossTable || selection.index >= context_.bossTable->GetCount())
		{
			return false;
		}
		const BossAttackDef& d = context_.bossTable->Get(selection.index);
		out.bands = { Band{ kTelegraph, kTelegraphColor, d.telegraphSec }, Band{ kActive, kActiveColor, BossActiveLength(d) }, Band{ kRecoverEnemy, kRecoveryColor, d.recoverySec } };
		out.enemy = true;
		out.lockTime = d.telegraphSec - d.lockSec;
		out.parryable = d.parryable;
		out.dodgeable = d.justDodgeable;
		const size_t strikes = d.type == BossAttackType::Combo ? static_cast<size_t>(std::clamp(d.hitCount, 1, static_cast<int>(kMaxHitMarkers))) : 1;
		for (size_t k = 0; k < strikes; ++k)
		{
			out.hits[k] = d.telegraphSec + static_cast<float>(k) * d.hitIntervalSec;
		}
		out.hitCount = strikes;
		break;
	}
	case Kind::Soldier:
	{
		if (!context_.soldier)
		{
			return false;
		}
		const NoiseSoldierTuning& t = *context_.soldier;
		out.bands = { Band{ kTelegraph, kTelegraphColor, t.telegraphSec }, Band{ kActive, kActiveColor, t.attackActiveSec }, Band{ kRecoverEnemy, kRecoveryColor, t.attackRecoverySec } };
		out.enemy = true;
		out.hits[0] = t.telegraphSec;
		out.hitCount = 1;
		break;
	}
	case Kind::Rusher:
	{
		if (!context_.rusher)
		{
			return false;
		}
		const RushEnemyTuning& t = *context_.rusher;
		out.bands = { Band{ kTelegraph, kTelegraphColor, t.telegraphSec }, Band{ kActive, kActiveColor, t.rushDistance / (std::max)(t.rushSpeed, kMinDivisor) }, Band{ kRecoverEnemy, kRecoveryColor, t.recoverySec } };
		out.enemy = true;
		out.lockTime = t.telegraphSec - t.telegraphLockSec;
		out.hits[0] = t.telegraphSec;
		out.hitCount = 1;
		break;
	}
	}
	for (Band& b : out.bands)
	{
		b.length = (std::max)(b.length, kMinBandSec);
		out.total += b.length;
	}
	// 連続攻撃は、最後の打撃より後ろまで軸を伸ばす
	if (out.hitCount > 0)
	{
		out.total = (std::max)(out.total, out.hits[out.hitCount - 1] + out.bands[1].length);
	}
	return true;
#else
	(void)selection;
	return false;
#endif
}

void AttackEditor::SetBandLength(const Selection& selection, size_t band, float length)
{
	length = (std::max)(length, kMinBandSec);
	switch (selection.kind)
	{
	case Kind::ComboStep:
	{
		ComboStepTuning& s = context_.combo->steps[selection.index];
		float* targets[3] = { &s.anticipationSec, &s.activeSec, &s.recoverySec };
		*targets[band] = length;
		s.chainStartSec = (std::min)(s.chainStartSec, s.recoverySec);
		break;
	}
	case Kind::Boss:
	{
		BossAttackDef& d = context_.bossTable->Get(selection.index);
		if (band == 0)
		{
			d.telegraphSec = length;
			d.lockSec = (std::min)(d.lockSec, d.telegraphSec);
		}
		else if (band == 1)
		{
			if (d.type == BossAttackType::Rush)
			{
				d.range = length * d.speed;
			}
			else if (d.type == BossAttackType::Combo)
			{
				d.activeSec = (std::max)(length - static_cast<float>((std::max)(d.hitCount, 1) - 1) * d.hitIntervalSec, kMinBandSec);
			}
			else
			{
				d.activeSec = length;
			}
		}
		else
		{
			d.recoverySec = length;
		}
		break;
	}
	case Kind::Soldier:
	{
		NoiseSoldierTuning& t = *context_.soldier;
		float* targets[3] = { &t.telegraphSec, &t.attackActiveSec, &t.attackRecoverySec };
		*targets[band] = length;
		break;
	}
	case Kind::Rusher:
	{
		RushEnemyTuning& t = *context_.rusher;
		if (band == 0)
		{
			t.telegraphSec = length;
			t.telegraphLockSec = (std::min)(t.telegraphLockSec, t.telegraphSec);
		}
		else if (band == 1)
		{
			t.rushDistance = length * t.rushSpeed;
		}
		else
		{
			t.recoverySec = length;
		}
		break;
	}
	}
}

// ------------------------------------------------------------
// 状態（Undo・元の値・見比べ・Save）
// ------------------------------------------------------------
nlohmann::json AttackEditor::Capture() const
{
	nlohmann::json state;
	state["combo"] = context_.combo->Serialize();
	state["boss"] = context_.bossTable->GetAll();
	state["soldier"] = context_.soldier->Serialize();
	state["rusher"] = context_.rusher->Serialize();
	return state;
}

void AttackEditor::Restore(const nlohmann::json& state)
{
	context_.combo->Deserialize(state["combo"]);
	context_.bossTable->SetAll(state["boss"].get<std::vector<BossAttackDef>>());
	context_.soldier->Deserialize(state["soldier"]);
	context_.rusher->Deserialize(state["rusher"]);
	ClampSelection();
}

void AttackEditor::PushUndo(const nlohmann::json& state)
{
	// 溜めすぎない（古いほうから捨てる）
	constexpr size_t kMaxUndo = 64;
	if (undo_.size() >= kMaxUndo)
	{
		undo_.erase(undo_.begin());
	}
	undo_.push_back(state);
}

void AttackEditor::Undo()
{
	// 今と同じ状態（クリックしただけで何も変えなかった分）は読み飛ばす
	const nlohmann::json now = Capture();
	while (!undo_.empty())
	{
		nlohmann::json state = std::move(undo_.back());
		undo_.pop_back();
		if (state != now)
		{
			Restore(state);
			return;
		}
	}
}

bool AttackEditor::SaveAll()
{
	bool ok = context_.combo->Save();
	ok = context_.bossTable->Save() && ok;
	ok = context_.soldier->Save() && ok;
	ok = context_.rusher->Save() && ok;
	if (ok)
	{
		baseline_ = Capture();
		hasBaseline_ = true;
		edited_ = false;
	}
	message_ = ok ? "保存した（combo / boss_attacks / noise_soldier / rush_enemy）" : "保存に失敗した（ログを見る）";
	return ok;
}

void AttackEditor::Rebase()
{
	undo_.clear();
	hasPending_ = false;
	hasStored_ = false;
	edited_ = false;
	message_.clear();
	hasBaseline_ = context_.combo && context_.bossTable && context_.soldier && context_.rusher;
	if (hasBaseline_)
	{
		baseline_ = Capture();
	}
}

void AttackEditor::RefreshProfileNames()
{
	profileNames_.clear();
	std::error_code error;
	const auto directory = KCE::PathManager::ResolveApplicationResource("json/arena/hit");
	for (const auto& entry : std::filesystem::directory_iterator(directory, error))
	{
		if (entry.is_regular_file() && entry.path().extension() == ".json")
		{
			profileNames_.push_back(entry.path().stem().string());
		}
	}
	std::sort(profileNames_.begin(), profileNames_.end());
}

// ------------------------------------------------------------
// ImGui
// ------------------------------------------------------------
void AttackEditor::DrawImGui()
{
#ifdef USE_IMGUI
	if (ImGui::Checkbox("攻撃エディタを開く", &open_) && open_)
	{
		RefreshProfileNames();
		// 開いた時点を「元の値」にする
		if (context_.combo && context_.bossTable && context_.soldier && context_.rusher)
		{
			baseline_ = Capture();
			hasBaseline_ = true;
		}
	}
	if (!open_ || !context_.combo || !context_.bossTable || !context_.soldier || !context_.rusher)
	{
		return;
	}
	ImGui::SetNextWindowSize(ImVec2(kWindowWidth, kWindowHeight), ImGuiCond_FirstUseEver);
	if (ImGui::Begin("攻撃エディタ", &open_))
	{
		DrawBody();
	}
	ImGui::End();
#endif
}

void AttackEditor::DrawBody()
{
#ifdef USE_IMGUI
	ClampSelection();
	// クリックした瞬間の状態を覚えておく。このあとウィジェットが掴まれたら Undo に積む
	if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
	{
		pending_ = Capture();
		hasPending_ = true;
	}

	DrawToolbar();
	ImGui::Separator();
	DrawList();
	ImGui::SameLine();
	ImGui::BeginGroup();
	Timeline timeline;
	if (BuildTimeline(GetSelection(selected_), timeline))
	{
		DrawPlayback(timeline.total);
		DrawTimeline();
		ImGui::Separator();
		DrawProperties();
	}
	ImGui::EndGroup();

	const bool anyActive = ImGui::IsAnyItemActive();
	if (anyActive && !prevAnyActive_ && hasPending_)
	{
		PushUndo(pending_);
		edited_ = true;
	}
	prevAnyActive_ = anyActive;
#endif
}

void AttackEditor::DrawToolbar()
{
#ifdef USE_IMGUI
	if (ImGui::Button("Undo"))
	{
		Undo();
	}
	ImGui::SameLine();
	ImGui::Text("(%d)", static_cast<int>(undo_.size()));
	ImGui::SameLine();
	if (ImGui::Button("全部 元の値に戻す") && hasBaseline_)
	{
		PushUndo(Capture());
		Restore(baseline_);
		message_ = "開いたとき（または前回の Save）の値に戻した";
	}
	ImGui::SameLine();
	if (ImGui::Button("Save"))
	{
		SaveAll();
	}
	ImGui::SameLine();
	ImGui::TextUnformatted(edited_ ? "* 未保存" : "保存済み");
	ImGui::SameLine();
	ImGui::Checkbox("範囲をシーンに出す", &previewEnabled_);

	// 見比べ: 今の値を覚えて、あとで切り替える
	if (ImGui::Button("今の値を覚える（Before）"))
	{
		stored_ = Capture();
		hasStored_ = true;
		message_ = "今の値を覚えた。いじったあと「切り替え」で見比べる";
	}
	ImGui::SameLine();
	if (ImGui::Button("覚えた値 ⇄ 今の値 切り替え") && hasStored_)
	{
		const nlohmann::json now = Capture();
		PushUndo(now);
		Restore(stored_);
		stored_ = now;
		message_ = "切り替えた（もう一度押すと戻る）";
	}
	ImGui::SameLine();
	if (ImGui::Button("ヒット演出の一覧を更新"))
	{
		RefreshProfileNames();
	}
	if (!message_.empty())
	{
		ImGui::TextUnformatted(message_.c_str());
	}
#endif
}

void AttackEditor::DrawList()
{
#ifdef USE_IMGUI
	ImGui::BeginGroup();
	ImGui::BeginChild("##attackList", ImVec2(kListWidth, kListHeight), true);
	std::array<char, kNameLength> label{};
	for (size_t i = 0; i < EntryCount(); ++i)
	{
		FormatEntryLabel(i, label.data(), label.size());
		ImGui::PushID(static_cast<int>(i));
		if (ImGui::Selectable(label.data(), selected_ == i))
		{
			selected_ = i;
			cursor_ = 0.0f;
			playing_ = false;
		}
		ImGui::PopID();
	}
	ImGui::EndChild();

	// 新規・複製・削除はボスの表とコンボの一覧では扱いが違う。コンボの段数・雑魚・突進は固定
	const Selection sel = GetSelection(selected_);
	BossAttackTable& table = *context_.bossTable;
	if (ImGui::Button("新規"))
	{
		PushUndo(Capture());
		BossAttackDef def;
		def.name = "new_attack";
		for (int n = 2; table.FindIndex(def.name) >= 0; ++n)
		{
			def.name = "new_attack" + std::to_string(n);
		}
		if (table.Insert(table.GetCount(), def))
		{
			selected_ = ComboTuning::kMoveCount + table.GetCount() - 1;
			edited_ = true;
		}
		else
		{
			message_ = "ボスの表がいっぱい（最大 16）";
		}
	}
	ImGui::SameLine();
	if (ImGui::Button("複製") && sel.kind == Kind::Boss)
	{
		PushUndo(Capture());
		BossAttackDef copy = table.Get(sel.index);
		const std::string base = copy.name + "_copy";
		copy.name = base;
		for (int n = 2; table.FindIndex(copy.name) >= 0; ++n)
		{
			copy.name = base + std::to_string(n);
		}
		if (table.Insert(sel.index + 1, copy))
		{
			selected_ = ComboTuning::kMoveCount + sel.index + 1;
			edited_ = true;
		}
	}
	ImGui::SameLine();
	if (ImGui::Button("削除") && sel.kind == Kind::Boss && table.GetCount() > 1)
	{
		PushUndo(Capture());
		table.Remove(sel.index);
		ClampSelection();
		edited_ = true;
	}
	ImGui::TextUnformatted("新規・複製・削除はボスの表だけ。\nコンボ・ノイズ兵・突進型は固定で、編集のみ");
	ImGui::EndGroup();
#endif
}

void AttackEditor::DrawPlayback(float total)
{
#ifdef USE_IMGUI
	if (ImGui::Button(playing_ ? "停止" : "再生"))
	{
		playing_ = !playing_;
		if (playing_ && cursor_ >= total)
		{
			cursor_ = 0.0f;
		}
	}
	ImGui::SameLine();
	if (ImGui::Button("頭へ"))
	{
		cursor_ = 0.0f;
	}
	ImGui::SameLine();
	ImGui::Checkbox("ループ", &loop_);
	ImGui::SameLine();
	ImGui::SetNextItemWidth(kItemWidth);
	ImGui::SliderFloat("速さ", &playSpeed_, kMinPlaySpeed, kMaxPlaySpeed, "x%.2f");
	ImGui::SameLine();
	ImGui::Text("%.3f / %.3f 秒", cursor_, total);

	if (playing_)
	{
		cursor_ += ImGui::GetIO().DeltaTime * playSpeed_;
		if (cursor_ >= total)
		{
			if (loop_)
			{
				cursor_ = 0.0f;
			}
			else
			{
				cursor_ = total;
				playing_ = false;
			}
		}
	}
#else
	(void)total;
#endif
}

void AttackEditor::DrawTimeline()
{
#ifdef USE_IMGUI
	const Selection sel = GetSelection(selected_);
	Timeline tl;
	if (!BuildTimeline(sel, tl))
	{
		return;
	}
	const float lead = GetLead().Get(tl.parryable);
	const float parryBefore = context_.parry ? context_.parry->windowBeforeSec : 0.0f;
	const float parryAfter = context_.parry ? context_.parry->windowAfterSec : 0.0f;
	const float dodgeBefore = context_.dodge ? context_.dodge->justBeforeSec : 0.0f;
	const float dodgeAfter = context_.dodge ? context_.dodge->justAfterSec : 0.0f;

	// 軸の左端は、判定より前に出る窓の分だけ負にする
	float tMin = 0.0f;
	float tMax = tl.total + kTailSec;
	if (tl.enemy)
	{
		tMin = (std::min)(0.0f, tl.hits[0] - (std::max)(lead, (std::max)(parryBefore, dodgeBefore)));
		tMax = (std::max)(tMax, tl.hits[tl.hitCount - 1] + (std::max)(parryAfter, dodgeAfter) + kTailSec);
	}
	const float rows = tl.enemy ? 3.0f : 0.0f;
	const float height = kRulerHeight + kBandHeight + rows * kMarkerRowHeight;
	const ImVec2 origin = ImGui::GetCursorScreenPos();
	const float width = (std::max)(ImGui::GetContentRegionAvail().x, 1.0f);
	const float pixelsPerSec = (std::max)(width - kPadding * 2.0f, 1.0f) / (tMax - tMin);
	const auto toX = [&](float t) { return origin.x + kPadding + (t - tMin) * pixelsPerSec; };
	const auto toTime = [&](float x) { return (x - origin.x - kPadding) / pixelsPerSec + tMin; };

	// 操作の部分を先に処理して、動いたあとの形で描く
	// 定規: クリック・ドラッグで再生位置を動かす
	ImGui::SetCursorScreenPos(origin);
	ImGui::InvisibleButton("##ruler", ImVec2(width, kRulerHeight));
	if (ImGui::IsItemActive())
	{
		cursor_ = std::clamp(toTime(ImGui::GetIO().MousePos.x), 0.0f, tl.total);
		playing_ = false;
	}
	// 帯の終わりの境目: ドラッグで長さを変える
	float edge = 0.0f;
	for (size_t i = 0; i < tl.bands.size(); ++i)
	{
		edge += tl.bands[i].length;
		ImGui::SetCursorScreenPos(ImVec2(toX(edge) - kHandleHalfWidth, origin.y + kRulerHeight));
		ImGui::PushID(static_cast<int>(i));
		ImGui::InvisibleButton("##handle", ImVec2(kHandleHalfWidth * 2.0f, kBandHeight));
		ImGui::PopID();
		if (ImGui::IsItemHovered() || ImGui::IsItemActive())
		{
			ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
		}
		if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f))
		{
			SetBandLength(sel, i, tl.bands[i].length + ImGui::GetIO().MouseDelta.x / pixelsPerSec);
			edited_ = true;
		}
	}
	BuildTimeline(sel, tl);

	ImDrawList* list = ImGui::GetWindowDrawList();
	const float bandTop = origin.y + kRulerHeight;
	const float bandBottom = bandTop + kBandHeight;
	// 定規
	list->AddRectFilled(origin, ImVec2(origin.x + width, bandTop), kRulerBackColor);
	const int firstTick = static_cast<int>(std::floor(tMin / kTickSec));
	const int lastTick = static_cast<int>(std::ceil(tMax / kTickSec));
	for (int k = firstTick; k <= lastTick; ++k)
	{
		const float t = static_cast<float>(k) * kTickSec;
		const bool labeled = std::fabs(std::fmod(t + kMinDivisor, kLabelTickSec)) < kMinDivisor * 2.0f;
		const float x = toX(t);
		list->AddLine(ImVec2(x, bandTop - (labeled ? kLabelTickHeight : kTickHeight)), ImVec2(x, bandTop), kTickColor);
		if (labeled)
		{
			char text[16];
			snprintf(text, sizeof(text), "%.1f", t);
			list->AddText(ImVec2(x + 2.0f, origin.y), kTickColor, text);
		}
	}
	// 帯
	float start = 0.0f;
	for (const Band& b : tl.bands)
	{
		const float x0 = toX(start);
		const float x1 = toX(start + b.length);
		list->AddRectFilled(ImVec2(x0, bandTop), ImVec2(x1, bandBottom), b.color);
		char text[48];
		snprintf(text, sizeof(text), "%s %.2f", b.label, b.length);
		list->PushClipRect(ImVec2(x0, bandTop), ImVec2(x1, bandBottom), true);
		list->AddText(ImVec2(x0 + 3.0f, bandTop + 3.0f), kBandTextColor, text);
		list->PopClipRect();
		list->AddLine(ImVec2(x1, bandTop), ImVec2(x1, bandBottom), kHandleColor, 2.0f);
		start += b.length;
	}
	// 向きを固定する時刻・つなぎ始める時刻
	if (tl.lockTime >= 0.0f)
	{
		list->AddText(ImVec2(toX(tl.lockTime) + 2.0f, bandBottom - 16.0f), kBandTextColor, "向き固定");
		list->AddLine(ImVec2(toX(tl.lockTime), bandTop), ImVec2(toX(tl.lockTime), bandBottom), kBandTextColor);
	}
	if (tl.chainTime >= 0.0f)
	{
		list->AddText(ImVec2(toX(tl.chainTime) + 2.0f, bandBottom - 16.0f), kBandTextColor, "次段OK");
		list->AddLine(ImVec2(toX(tl.chainTime), bandTop), ImVec2(toX(tl.chainTime), bandBottom), kBandTextColor);
	}
	// 敵の攻撃: 合図・パリィ窓・ジャスト回避窓
	if (tl.enemy)
	{
		const float cueY = bandBottom;
		const float parryY = cueY + kMarkerRowHeight;
		const float dodgeY = parryY + kMarkerRowHeight;
		for (size_t k = 0; k < tl.hitCount; ++k)
		{
			const float hit = tl.hits[k];
			list->AddLine(ImVec2(toX(hit), bandTop), ImVec2(toX(hit), dodgeY + kMarkerRowHeight), kGuideColor);
			// 合図: 窓の始まりに出る
			const float cx = toX(hit - lead);
			const float cy = cueY + kMarkerRowHeight * 0.5f;
			list->AddTriangleFilled(ImVec2(cx, cy - kCueMarkHalf), ImVec2(cx - kCueMarkHalf, cy + kCueMarkHalf), ImVec2(cx + kCueMarkHalf, cy + kCueMarkHalf), kCueColor);
			if (tl.parryable)
			{
				list->AddRectFilled(ImVec2(toX(hit - parryBefore), parryY + 2.0f), ImVec2(toX(hit + parryAfter), parryY + kMarkerRowHeight - 2.0f), kParryWindowColor);
			}
			if (tl.dodgeable)
			{
				list->AddRectFilled(ImVec2(toX(hit - dodgeBefore), dodgeY + 2.0f), ImVec2(toX(hit + dodgeAfter), dodgeY + kMarkerRowHeight - 2.0f), kDodgeWindowColor);
			}
		}
		list->AddText(ImVec2(toX(tMin) + 2.0f, cueY), kCueColor, "合図");
		list->AddText(ImVec2(toX(tMin) + 2.0f, parryY), tl.parryable ? kParryWindowColor : kTickColor, tl.parryable ? "パリィ窓" : "パリィ不可");
		list->AddText(ImVec2(toX(tMin) + 2.0f, dodgeY), tl.dodgeable ? kDodgeWindowColor : kTickColor, tl.dodgeable ? "ジャスト回避窓" : "ジャスト回避なし");
	}
	// 再生位置
	const float cx = toX(cursor_);
	list->AddLine(ImVec2(cx, origin.y), ImVec2(cx, origin.y + height), kCursorColor, 2.0f);

	ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + height + 2.0f));
	ImGui::Dummy(ImVec2(width, 1.0f));
	ImGui::TextUnformatted("帯の右端をドラッグで長さ変更。上の目盛りをクリックで再生位置。窓の数値は parry.json / dodge.json（別の項目で編集）");
#endif
}

bool AttackEditor::DrawProfileCombo(const char* label, std::string& name)
{
#ifdef USE_IMGUI
	bool changed = false;
	ImGui::SetNextItemWidth(kItemWidth);
	if (ImGui::BeginCombo(label, name.c_str()))
	{
		for (const std::string& candidate : profileNames_)
		{
			if (ImGui::Selectable(candidate.c_str(), candidate == name))
			{
				name = candidate;
				changed = true;
			}
		}
		ImGui::EndCombo();
	}
	return changed;
#else
	(void)label;
	(void)name;
	return false;
#endif
}

void AttackEditor::DrawProperties()
{
#ifdef USE_IMGUI
	const Selection sel = GetSelection(selected_);
	ImGui::PushItemWidth(kItemWidth);
	switch (sel.kind)
	{
	case Kind::ComboStep:
		DrawComboProperties(sel.index);
		break;
	case Kind::Boss:
		DrawBossProperties(sel.index);
		break;
	case Kind::Soldier:
		DrawSoldierProperties();
		break;
	case Kind::Rusher:
		DrawRusherProperties();
		break;
	}
	ImGui::PopItemWidth();
#endif
}

void AttackEditor::DrawComboProperties(size_t step)
{
#ifdef USE_IMGUI
	ComboStepTuning& s = context_.combo->steps[step];
	ImGui::Text("プレイヤー %s（時間はプレイヤーの時計の秒）", kMoveNames[step]);
	ImGui::DragFloat("構え（秒）", &s.anticipationSec, 0.005f, kMinBandSec, 2.0f, "%.3f");
	ImGui::DragFloat("判定（秒）", &s.activeSec, 0.005f, kMinBandSec, 2.0f, "%.3f");
	ImGui::DragFloat("戻り（秒）", &s.recoverySec, 0.005f, kMinBandSec, 3.0f, "%.3f");
	ImGui::DragFloat("次段へつなげられるまで（秒）", &s.chainStartSec, 0.005f, 0.0f, s.recoverySec, "%.3f");
	ImGui::DragFloat("判定の半径（m）", &s.hitRadius, 0.01f, 0.1f, 5.0f);
	ImGui::DragFloat("判定を前へ出す距離（m）", &s.hitForwardOffset, 0.01f, 0.0f, 5.0f);
	ImGui::DragFloat("判定の高さ（m）", &s.hitHeight, 0.01f, 0.0f, 3.0f);
	ImGui::DragFloat("前進する距離（m）", &s.advanceDistance, 0.01f, 0.0f, 6.0f);
	ImGui::DragInt("ダメージ", &s.damage, 0.2f, 0, 999);
	ImGui::DragFloat("ゲージと崩しの増える量（倍率）", &s.gaugeScale, 0.01f, 0.0f, 3.0f);
	ImGui::SliderFloat("ヒット演出の強さ", &s.intensity, 0.0f, 1.0f);
	DrawProfileCombo("ヒット演出", s.hitProfile);
	ImGui::DragFloat("吹き飛ばす距離（m。0 で飛ばさない）", &s.launchMeters, 0.05f, 0.0f, 20.0f);
	ImGui::DragFloat("宙にいる秒", &s.launchSec, 0.005f, 0.0f, 2.0f, "%.3f");
	ImGui::DragFloat("浮く高さ（m）", &s.launchHeight, 0.02f, 0.0f, 6.0f);
	ImGui::DragFloat("回る数", &s.launchFlips, 0.05f, 0.0f, 4.0f);
	ImGui::SliderFloat("横へ飛ばす割合（左 -1 〜 右 1）", &s.launchSide, -1.0f, 1.0f);
	ImGui::DragFloat("飛んだ相手が動けない秒", &s.launchStunSec, 0.01f, 0.0f, 4.0f);
	ImGui::SliderFloat("音の高さ（半音）", &s.soundSemitones, -12.0f, 12.0f);
	ImGui::DragFloat("床を割る半径（m。0 で割らない）", &s.groundRadius, 0.05f, 0.0f, 8.0f);
	ComboTuning& combo = *context_.combo;
	ImGui::SliderInt("コンボの段数（最後の段が締め）", &combo.stepCount, 1, static_cast<int>(ComboTuning::kMaxStepCount));
	if (step >= ComboTuning::kMaxStepCount)
	{
		ImGui::SliderInt("体の動き（コンボの何段目を借りるか）", &s.motionStep, 1, static_cast<int>(combo.GetStepCount()));
	}
	if (step == ComboTuning::kSweep)
	{
		ImGui::DragFloat("受付の始まり（2段目の判定のあと。秒）", &combo.sweepStartSec, 0.005f, 0.0f, combo.sweepEndSec, "%.3f");
		ImGui::DragFloat("受付の終わり（秒）", &combo.sweepEndSec, 0.005f, combo.sweepStartSec, 3.0f, "%.3f");
	}
	else if (step == ComboTuning::kThrust)
	{
		ImGui::DragFloat("回避のあとの受付（秒）", &combo.thrustWindowSec, 0.005f, 0.0f, 1.0f, "%.3f");
		ImGui::DragFloat("相手へ向く距離（m）", &combo.thrustAimRange, 0.05f, 0.0f, 20.0f);
		ImGui::DragFloat("入力の向きから探す角度（片側。度）", &combo.thrustAimDegrees, 0.5f, 0.0f, 180.0f);
		ImGui::DragFloat("相手の手前で止まる距離（m）", &combo.thrustStopDistance, 0.01f, 0.0f, 5.0f);
	}
	ImGui::Separator();
	ImGui::DragFloat("入力バッファ（秒。全段共通）", &combo.inputBufferSec, 0.005f, 0.0f, 1.0f);
#else
	(void)step;
#endif
}

void AttackEditor::DrawBossProperties(size_t index)
{
#ifdef USE_IMGUI
	BossAttackDef& d = context_.bossTable->Get(index);
	// 名前: 編集中は入力欄の中身を優先する（毎フレーム上書きすると打てない）
	if (!nameActive_)
	{
		snprintf(nameBuffer_.data(), nameBuffer_.size(), "%s", d.name.c_str());
	}
	if (ImGui::InputText("名前", nameBuffer_.data(), nameBuffer_.size()))
	{
		d.name = nameBuffer_.data();
	}
	nameActive_ = ImGui::IsItemActive();

	int type = static_cast<int>(d.type);
	if (ImGui::Combo("種類", &type, kTypeNames, static_cast<int>(sizeof(kTypeNames) / sizeof(kTypeNames[0]))))
	{
		d.type = static_cast<BossAttackType>(type);
	}
	ImGui::TextDisabled("Rush: 範囲=突進の距離 / 幅=判定の半径 / 速さ=突進の速さ");
	ImGui::TextDisabled("Slam: 範囲=円の半径    Combo: 範囲=打撃の前方距離 / 幅=打撃の半径");
	ImGui::TextDisabled("Wave: 範囲=飛ぶ距離 / 幅=波の幅 / ヒット数=本数 / 扇の角度");

	ImGui::SeparatorText("時間");
	ImGui::DragFloat("予兆（秒）", &d.telegraphSec, 0.005f, kMinBandSec, 5.0f, "%.3f");
	ImGui::DragFloat("向き固定（予兆の最後の秒）", &d.lockSec, 0.005f, 0.0f, d.telegraphSec, "%.3f");
	ImGui::DragFloat("判定の余韻（秒。Rush は距離/速さで決まる）", &d.activeSec, 0.005f, kMinBandSec, 3.0f, "%.3f");
	ImGui::DragFloat("隙（秒）", &d.recoverySec, 0.005f, kMinBandSec, 8.0f, "%.3f");
	ImGui::DragFloat("パリィで崩したときの隙（秒）", &d.parryRecoverSec, 0.01f, 0.0f, 10.0f);

	ImGui::SeparatorText("形");
	ImGui::DragFloat("範囲（m）", &d.range, 0.05f, 0.0f, 40.0f);
	ImGui::DragFloat("幅（m）", &d.width, 0.02f, 0.05f, 10.0f);
	ImGui::DragFloat("速さ（m/s）", &d.speed, 0.1f, 0.1f, 80.0f);
	ImGui::DragInt("ヒット数", &d.hitCount, 0.1f, 1, 16);
	ImGui::DragFloat("打撃の間隔（秒）", &d.hitIntervalSec, 0.005f, 0.05f, 3.0f, "%.3f");
	ImGui::DragFloat("扇の角度（度）", &d.fanAngleDeg, 0.2f, 0.0f, 90.0f);

	ImGui::SeparatorText("当たり");
	ImGui::DragInt("ダメージ", &d.damage, 0.2f, 0, 999);
	DrawProfileCombo("ヒット演出", d.hitProfile);
	ImGui::SliderFloat("ヒット演出の強さ", &d.hitIntensity, 0.0f, 1.0f);
	ImGui::Checkbox("パリィできる", &d.parryable);
	ImGui::SameLine();
	ImGui::Checkbox("ジャスト回避できる", &d.justDodgeable);
	ImGui::DragFloat("パリィできる距離（m。0 で無制限）", &d.parryReach, 0.05f, 0.0f, 20.0f);

	ImGui::SeparatorText("選ばれ方");
	ImGui::DragFloat("重み フェーズ1", &d.weight, 0.05f, 0.0f, 20.0f);
	ImGui::DragFloat("重み フェーズ2", &d.weightPhase2, 0.05f, 0.0f, 20.0f);
	ImGui::DragFloat("プレイヤーまで 最短（m）", &d.minDistance, 0.1f, 0.0f, 40.0f);
	ImGui::DragFloat("プレイヤーまで 最長（m。0 以下で無制限）", &d.maxDistance, 0.1f, 0.0f, 40.0f);
	ImGui::SliderFloat("ボスの体力 最小の割合", &d.minHpRatio, 0.0f, 1.0f);
	ImGui::SliderFloat("ボスの体力 最大の割合", &d.maxHpRatio, 0.0f, 1.0f);
	ImGui::Checkbox("直前と同じ攻撃は選ばない", &d.avoidRepeat);
	ImGui::ColorEdit3("予兆の色（HDR）", d.telegraphColor.data(), ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float);
#else
	(void)index;
#endif
}

void AttackEditor::DrawSoldierProperties()
{
#ifdef USE_IMGUI
	NoiseSoldierTuning& t = *context_.soldier;
	ImGui::TextUnformatted("ノイズ兵の殴り（1つだけ。時間は敵の時計の秒）");
	ImGui::DragFloat("予兆（秒）", &t.telegraphSec, 0.005f, kMinBandSec, 3.0f, "%.3f");
	ImGui::DragFloat("判定（秒）", &t.attackActiveSec, 0.005f, kMinBandSec, 2.0f, "%.3f");
	ImGui::DragFloat("隙（秒）", &t.attackRecoverySec, 0.005f, kMinBandSec, 4.0f, "%.3f");
	ImGui::DragFloat("予兆に入る距離（m）", &t.attackRange, 0.02f, 0.2f, 10.0f);
	ImGui::DragFloat("判定を前へ出す距離（m）", &t.attackReach, 0.02f, 0.0f, 5.0f);
	ImGui::DragFloat("判定の半径（m）", &t.attackRadius, 0.02f, 0.1f, 5.0f);
	ImGui::DragFloat("前へ出る距離（m）", &t.lungeDistance, 0.02f, 0.0f, 5.0f);
	ImGui::DragFloat("予兆で膨らむ量", &t.telegraphScaleUp, 0.01f, 0.0f, 1.0f);
	ImGui::DragInt("ダメージ", &t.damage, 0.2f, 0, 999);
	DrawProfileCombo("ヒット演出", t.hitProfile);
	ImGui::SliderFloat("ヒット演出の強さ", &t.hitIntensity, 0.0f, 1.0f);
#endif
}

void AttackEditor::DrawRusherProperties()
{
#ifdef USE_IMGUI
	RushEnemyTuning& t = *context_.rusher;
	ImGui::TextUnformatted("突進型の突進（1つだけ。判定の長さは 距離 / 速さ）");
	ImGui::DragFloat("予兆（秒）", &t.telegraphSec, 0.005f, kMinBandSec, 3.0f, "%.3f");
	ImGui::DragFloat("向き固定（予兆の最後の秒）", &t.telegraphLockSec, 0.005f, 0.0f, t.telegraphSec, "%.3f");
	ImGui::DragFloat("隙（秒）", &t.recoverySec, 0.005f, kMinBandSec, 6.0f, "%.3f");
	ImGui::DragFloat("突進の距離（m）", &t.rushDistance, 0.05f, 0.5f, 40.0f);
	ImGui::DragFloat("突進の速さ（m/s）", &t.rushSpeed, 0.1f, 1.0f, 80.0f);
	ImGui::DragFloat("判定の半径（m）", &t.rushHitRadius, 0.02f, 0.1f, 5.0f);
	ImGui::DragFloat("予兆に入る距離（m）", &t.telegraphRange, 0.05f, 1.0f, 40.0f);
	ImGui::DragFloat("予兆で縮む量", &t.telegraphShrink, 0.01f, 0.0f, 0.9f);
	ImGui::DragInt("ダメージ", &t.damage, 0.2f, 0, 999);
	DrawProfileCombo("ヒット演出", t.hitProfile);
	ImGui::SliderFloat("ヒット演出の強さ", &t.hitIntensity, 0.0f, 1.0f);
#endif
}

// ------------------------------------------------------------
// シーン上のプレビュー
// ------------------------------------------------------------
void AttackEditor::DrawPreview(const Vector3& playerPosition, float playerYaw, const Vector3& dummyPosition) const
{
#ifdef USE_IMGUI
	if (!open_ || !previewEnabled_ || !context_.combo || !context_.bossTable || !context_.soldier || !context_.rusher || !context_.cue)
	{
		return;
	}
	const Selection sel = GetSelection(selected_);
	Timeline tl;
	if (!BuildTimeline(sel, tl))
	{
		return;
	}
	const float t = cursor_;

	if (sel.kind == Kind::ComboStep)
	{
		// 判定の球。構えの間は暗く、判定の間は明るく。戻りは出さない
		const ComboStepTuning& s = context_.combo->steps[sel.index];
		const Vector3 dir = { std::sin(playerYaw), 0.0f, std::cos(playerYaw) };
		const bool active = t >= s.anticipationSec && t < s.anticipationSec + s.activeSec;
		if (t < s.anticipationSec + s.activeSec)
		{
			const Vector3 center = { playerPosition.x + dir.x * s.hitForwardOffset, s.hitHeight, playerPosition.z + dir.z * s.hitForwardOffset };
			CombatDebug::DrawWireSphere(center, s.hitRadius, active ? kPreviewActiveColor : kPreviewDimColor);
		}
		if (t >= s.anticipationSec && t < s.anticipationSec + s.activeSec)
		{
			// 前進する距離の線
			KCE::LineManager::GetInstance()->DrawLine({ playerPosition.x, kPreviewHeight, playerPosition.z }, { playerPosition.x + dir.x * s.advanceDistance, kPreviewHeight, playerPosition.z + dir.z * s.advanceDistance }, kPreviewDimColor);
		}
		return;
	}

	// 敵の攻撃は、ダミーの的から出す。向きはプレイヤーのほう
	const Vector3 origin = { dummyPosition.x, 0.0f, dummyPosition.z };
	const Vector3 dir = HorizontalDirection(dummyPosition, playerPosition);
	CombatDebug::DrawWireSphere({ origin.x, kPreviewHeight, origin.z }, kDummyMarkRadius, kPreviewDummyColor);
	const float hit = tl.hits[0];
	const float timeToHit = hit - t;
	const float progress = std::clamp(t / (std::max)(hit, kMinDivisor), 0.0f, 1.0f);
	const AttackCue& cue = *context_.cue;
	const bool telegraphing = t < hit;
	// 判定の間（最初の打撃から、判定の長さのあいだ）
	const float activeLength = tl.bands[1].length;
	const float sinceHit = t - hit;
	const bool active = sinceHit >= 0.0f && sinceHit < activeLength;

	if (sel.kind == Kind::Boss)
	{
		const BossAttackDef& d = context_.bossTable->Get(sel.index);
		switch (d.type)
		{
		case BossAttackType::Rush:
		{
			cue.DrawLaneArea(origin, dir, d.range, d.width, telegraphing ? progress : 1.0f, d.parryable);
			if (telegraphing)
			{
				cue.DrawSignal(this, origin, origin, d.width, timeToHit, d.parryable);
			}
			else if (active)
			{
				const float run = (std::min)(d.speed * sinceHit, d.range);
				CombatDebug::DrawWireSphere({ origin.x + dir.x * run, kPreviewHeight, origin.z + dir.z * run }, d.width, kPreviewActiveColor);
			}
			break;
		}
		case BossAttackType::Slam:
			cue.DrawCircleArea(origin, d.range, telegraphing ? progress : 1.0f, d.parryable);
			if (telegraphing)
			{
				cue.DrawSignal(this, origin, origin, d.range, timeToHit, d.parryable);
			}
			else if (active)
			{
				CombatDebug::DrawWireSphere({ origin.x, kPreviewHeight, origin.z }, d.range, kPreviewActiveColor);
			}
			break;
		case BossAttackType::Combo:
		{
			const Vector3 center = { origin.x + dir.x * d.range, 0.0f, origin.z + dir.z * d.range };
			// 次に当たる打撃（なければ最後）に向けて、範囲と輪を出す
			size_t next = tl.hitCount - 1;
			for (size_t k = 0; k < tl.hitCount; ++k)
			{
				if (t < tl.hits[k])
				{
					next = k;
					break;
				}
			}
			const float untilNext = tl.hits[next] - t;
			const float span = next == 0 ? tl.hits[0] : d.hitIntervalSec;
			cue.DrawCircleArea(center, d.width, untilNext > 0.0f ? std::clamp(1.0f - untilNext / (std::max)(span, kMinDivisor), 0.0f, 1.0f) : 1.0f, d.parryable);
			if (untilNext > 0.0f)
			{
				cue.DrawSignal(this, origin, center, d.width, untilNext, d.parryable);
			}
			for (size_t k = 0; k < tl.hitCount; ++k)
			{
				if (t >= tl.hits[k] && t < tl.hits[k] + kStrikeFlashSec)
				{
					CombatDebug::DrawWireSphere({ center.x, kPreviewHeight, center.z }, d.width, kPreviewActiveColor);
				}
			}
			break;
		}
		case BossAttackType::Wave:
		{
			const size_t count = static_cast<size_t>((std::max)(d.hitCount, 1));
			for (size_t i = 0; i < count; ++i)
			{
				const float offset = (static_cast<float>(i) - static_cast<float>(count - 1) * 0.5f) * d.fanAngleDeg * kDegToRad;
				const Vector3 lane = RotateY(dir, offset);
				cue.DrawLaneArea(origin, lane, d.range, d.width, telegraphing ? progress : 1.0f, d.parryable);
				if (!telegraphing)
				{
					const float run = (std::min)(d.speed * sinceHit, d.range);
					CombatDebug::DrawWireSphere({ origin.x + lane.x * run, kPreviewHeight, origin.z + lane.z * run }, d.width, kPreviewActiveColor);
				}
			}
			if (telegraphing)
			{
				cue.DrawSignal(this, origin, origin, d.width, timeToHit, d.parryable);
			}
			break;
		}
		}
		return;
	}

	if (sel.kind == Kind::Soldier)
	{
		const NoiseSoldierTuning& s = *context_.soldier;
		const Vector3 center = { origin.x + dir.x * s.attackReach, 0.0f, origin.z + dir.z * s.attackReach };
		cue.DrawCircleArea(center, s.attackRadius, telegraphing ? progress : 1.0f, true);
		if (telegraphing)
		{
			cue.DrawSignal(this, origin, center, s.attackRadius, timeToHit, true);
		}
		else if (active)
		{
			CombatDebug::DrawWireSphere({ center.x, kPreviewHeight, center.z }, s.attackRadius, kPreviewActiveColor);
		}
		return;
	}

	const RushEnemyTuning& r = *context_.rusher;
	cue.DrawLaneArea(origin, dir, r.rushDistance, r.rushHitRadius, telegraphing ? progress : 1.0f, r.parryable);
	if (telegraphing)
	{
		cue.DrawSignal(this, origin, origin, r.rushHitRadius, timeToHit, r.parryable);
	}
	else if (active)
	{
		const float run = (std::min)(r.rushSpeed * sinceHit, r.rushDistance);
		CombatDebug::DrawWireSphere({ origin.x + dir.x * run, kPreviewHeight, origin.z + dir.z * run }, r.rushHitRadius, kPreviewActiveColor);
	}
#else
	(void)playerPosition;
	(void)playerYaw;
	(void)dummyPosition;
#endif
}
