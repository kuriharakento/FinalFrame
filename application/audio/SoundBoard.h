#pragma once
#include <array>
#include <map>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "audio/Audio.h"

/**
 * @brief 名前で音を鳴らす窓口。音の一覧（json/audio/sounds.json）を読んで KCE::Audio に渡す。
 *
 * - 名前1つに、ファイル（複数なら毎回ランダム）・音量・ピッチのゆらぎ・最短間隔・重ねる音を持たせる
 * - ファイルが無い音は黙って飛ばす。ログは音ごとに最初の1回だけ
 * - 読み込みは Initialize と、ImGui の「読み直す」だけ。鳴らすときにファイルは触らない
 * - KCE::Audio は同じ登録名の音を重ねられない（前の音が切れる）。なので1ファイルを voices 個の別名で登録して、順番に使う
 * - ループ（BGM・環境音）のフェードも自前。エンジンの FadeIn / FadeOut は、途中で止めた音に触って壊れることがある
 * - メインスレッドからだけ使う
 */
class SoundBoard
{
public:
	/** @brief アプリに1つだけの実体。寿命はプログラムの終わりまで */
	static SoundBoard& GetInstance();

	/** @brief 一覧を読んで、全部の音を先に読み込む。KCE::Audio の初期化より後に呼ぶ */
	void Initialize();

	/** @brief 音を止めて、読み込んだものを手放す。KCE::Audio の終了より前に呼ぶ */
	void Finalize();

	/**
	 * @brief フェードと時間を進める。毎フレーム1回。
	 * @param realDt 実時間の秒（スローやヒットストップに引きずられないように）
	 */
	void Update(float realDt);

	/**
	 * @brief 効果音を1回鳴らす。
	 * @param name 一覧の名前。一覧に無い・ファイルが無いなら何もしない
	 * @param volumeScale 音量の倍率（0〜1）。弱い当たりを小さくするときに使う
	 * @param semitones 高さをずらす量（半音）
	 */
	void Play(std::string_view name, float volumeScale = 1.0f, float semitones = 0.0f);

	/** @brief 単発の効果音を途中で止める。layers は止めない。一覧に無ければ何もしない */
	void Stop(std::string_view name);

	/**
	 * @brief BGM を切り替える。前の曲はフェードで消えて、入れ替わる。
	 * @param name 一覧の名前。空なら止める。今と同じなら何もしないので、毎フレーム呼んでよい
	 */
	void SetBgm(std::string_view name) { SetLoop(bgmName_, name); }

	/** @brief 環境音を切り替える。使い方は SetBgm と同じ */
	void SetAmbient(std::string_view name) { SetLoop(ambientName_, name); }

	/**
	 * @brief 設定画面の音量。一覧（sounds.json）の音量に掛ける。鳴っているループにもすぐ効く
	 * @param bgm BGM の倍率（0〜1）
	 * @param se それ以外（効果音・声・環境音）の倍率（0〜1）
	 */
	void SetUserVolume(float bgm, float se);

	/** @brief BGM を一時的に下げる。見せ場の静けさに使う。1 で元どおり */
	void SetBgmDuck(float scale);

	/**
	 * @brief 負けた時の BGM。下げながら少し遅くして、こもって沈むように聞かせる。
	 *
	 * - SetBgmDuck とは別の倍率なので、ほかの演出の上げ下げで戻ることはない
	 * - false にすると、沈んだ BGM はその場で止めて倍率を戻す（次の BGM は普通の音で始まる）
	 */
	void SetBgmSink(bool sink);

private:
	static constexpr size_t kGroupCount = 4;

	/** @brief ファイル1つ分。同時に鳴らせるように、別名で複数登録してある */
	struct Clip
	{
		std::vector<std::string> keys; // KCE::Audio の登録名
		size_t nextKey = 0;            // 次に使う番号。一番古いものから使い回す
	};

	/** @brief 一覧の1行と、その実行中の状態 */
	struct Sound
	{
		// --- JSON の項目 ---
		std::string name;
		std::string note;                // 何の音かのメモ。動作には使わない
		std::vector<std::string> files;  // Resources/audio/ からの相対
		std::vector<std::string> layers; // 一緒に鳴らす音の名前（1段だけ。重ねた先の layers は見ない）
		KCE::SoundGroup group = KCE::SoundGroup::SE;
		float volume = 1.0f;
		float pitchRange = 0.0f; // ピッチのゆらぎ（±半音）
		float minIntervalSec = 0.0f;
		int voices = 1;

		// --- 実行中の状態 ---
		std::vector<Clip> clips; // 読めたファイルだけ
		size_t lastClip = 0;
		double lastPlayTime = 0.0;
		bool played = false;
		// ループ中の登録名。空ならループしていない
		std::string loopKey;
		float loopGain = 0.0f;
		float loopTarget = 0.0f;
	};

	SoundBoard() = default;

	/** @brief 一覧を読んで音を読み込む。前の中身は捨てる */
	void Reload();
	bool LoadList();
	bool SaveList() const;
	void LoadClips(Sound& sound);
	void UnloadClips();

	Sound* Find(std::string_view name);
	/** @brief 1つ鳴らす（layers は見ない）。最短間隔に引っかかったら false */
	bool PlayOne(Sound& sound, float volumeScale, float semitones);
	void SetLoop(std::string& current, std::string_view next);
	void StartLoop(std::string_view name);
	void StopLoop(Sound& sound);
	float GetGroupVolume(KCE::SoundGroup group) const
	{
		return groupVolumes_[static_cast<size_t>(group)] * (group == KCE::SoundGroup::BGM ? userBgmVolume_ * bgmDuck_ * sinkGain_ : userSeVolume_);
	}
	/** @brief 鳴っているループの音量を入れ直す */
	void ApplyLoopVolumes() const;
	void ApplyMasterVolume() const;
	/** @brief 音が無いことを、名前ごとに1回だけログに出す */
	void ReportMissing(std::string_view name, const char* reason);
	void DrawImGui();

	std::vector<Sound> sounds_;
	// 名前から sounds_ の番号。string_view のまま引けるように less<> にしておく（鳴らすたびに確保しない）
	std::map<std::string, size_t, std::less<>> indices_;
	std::set<std::string, std::less<>> reported_;

	std::string bgmName_;
	std::string ambientName_;

	float masterVolume_ = 1.0f;
	// 設定画面の音量。sounds.json には保存しない
	float userBgmVolume_ = 1.0f;
	float userSeVolume_ = 1.0f;
	float bgmDuck_ = 1.0f;
	// 負けの沈み。進み（0〜1）と、そこから決まる BGM の倍率
	bool sinking_ = false;
	float sink01_ = 0.0f;
	float sinkGain_ = 1.0f;
	bool mute_ = false;
	std::array<float, kGroupCount> groupVolumes_ = { 1.0f, 1.0f, 1.0f, 1.0f };
	// BGM・環境音の入れ替わりにかける秒
	float loopFadeSec_ = 1.0f;

	// 起動からの実時間。最短間隔の判定に使う
	double time_ = 0.0;
	std::minstd_rand random_{ std::random_device{}() };
};
