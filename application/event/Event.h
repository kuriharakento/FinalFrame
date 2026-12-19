#pragma once
#include <cassert>
#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace KCE
{
namespace detail
{
/**
 * @brief Subscription から登録を外すための窓口。
 *
 * Event<Args...> の型を Subscription に持ち込まないために使う。
 */
class EventStateBase
{
public:
	virtual ~EventStateBase() = default;

	/**
	 * @brief 指定の番号の登録を外す。
	 * @param id Subscribe で発行した番号
	 */
	virtual void Unsubscribe(uint64_t id) = 0;
};
} // namespace detail

/**
 * @brief 登録の「券」。持っている間だけ登録が有効で、消えると自動で登録を外す。
 *
 * - コピー不可・ムーブ可
 * - Event が先に消えていても、安全に消せる（Event の中身を weak_ptr で見ている）
 */
class Subscription
{
public:
	Subscription() = default;

	~Subscription() { Reset(); }

	Subscription(Subscription&& other) noexcept
		: target_(std::move(other.target_)), id_(other.id_)
	{
		other.id_ = 0;
	}

	Subscription& operator=(Subscription&& other) noexcept
	{
		if (this != &other)
		{
			// 今持っている登録は外してから受け取る
			Reset();
			target_ = std::move(other.target_);
			id_ = other.id_;
			other.id_ = 0;
		}
		return *this;
	}

	Subscription(const Subscription&) = delete;
	Subscription& operator=(const Subscription&) = delete;

	/**
	 * @brief 今すぐ登録を外す。2回呼んでもよい。
	 */
	void Reset()
	{
		if (auto target = target_.lock())
		{
			target->Unsubscribe(id_);
		}
		target_.reset();
		id_ = 0;
	}

	/**
	 * @brief 登録が有効か。
	 * @return 登録中で、Event もまだ残っているなら true
	 */
	bool IsActive() const { return !target_.expired(); }

private:
	template<typename... Args>
	friend class Event;

	Subscription(std::weak_ptr<detail::EventStateBase> target, uint64_t id)
		: target_(std::move(target)), id_(id)
	{
	}

	std::weak_ptr<detail::EventStateBase> target_;
	uint64_t id_ = 0;
};

/**
 * @brief 複数の関数を登録しておき、Invoke で全員を呼ぶ通知。
 *
 * - 呼ぶ順番は登録した順。戻り値なし。メインスレッドからだけ使う
 * - Invoke の最中に登録・解除してもよい
 *   - 最中に外されたものは、それ以降呼ばない
 *   - 最中に足されたものは、今回の Invoke では呼ばない（次回から）
 * - コピー・ムーブ不可（Subscription が中身を指しているため）
 * @tparam Args 通知と一緒に渡す値
 */
template<typename... Args>
class Event
{
public:
	using Callback = std::function<void(Args...)>;

	Event() : state_(std::make_shared<State>()) {}

	Event(const Event&) = delete;
	Event& operator=(const Event&) = delete;
	Event(Event&&) = delete;
	Event& operator=(Event&&) = delete;

	/**
	 * @brief 関数を登録する。
	 * @param callback 呼ばれる関数。空は不可
	 * @return 登録の券。持っている間だけ有効
	 */
	[[nodiscard]] Subscription Subscribe(Callback callback)
	{
		assert(callback && "空の関数は登録できない");
		const uint64_t id = state_->nextId++;
		// Invoke の最中は本体のリストを触らず、終わってから合流させる
		auto& list = state_->invokeDepth > 0 ? state_->pending : state_->entries;
		list.push_back(Entry{ id, std::move(callback), true });
		return Subscription(state_, id);
	}

	/**
	 * @brief 登録された関数を、登録した順に全員呼ぶ。
	 * @param args 通知と一緒に渡す値
	 */
	void Invoke(Args... args)
	{
		// 呼んだ先で Event 自体が消えても、呼び終わるまで中身を生かしておく
		std::shared_ptr<State> state = state_;
		InvokeScope scope(*state);

		// Invoke 中は entries の長さが変わらないので、添字で回せる
		const size_t count = state->entries.size();
		for (size_t i = 0; i < count; ++i)
		{
			Entry& entry = state->entries[i];
			if (entry.alive)
			{
				entry.callback(args...);
			}
		}
	}

	/**
	 * @brief 登録されている数（デバッグ表示用）。
	 * @return 有効な登録の数。Invoke 中に足されたものも含む
	 */
	size_t GetSubscriberCount() const
	{
		size_t count = 0;
		for (const Entry& entry : state_->entries) { if (entry.alive) { ++count; } }
		return count + state_->pending.size();
	}

private:
	struct Entry
	{
		uint64_t id;
		Callback callback;
		bool alive; // Invoke 中に外されたら false。片付けは Invoke の後
	};

	struct State : detail::EventStateBase
	{
		std::vector<Entry> entries;
		std::vector<Entry> pending; // Invoke 中に足されたもの
		uint64_t nextId = 1;        // 0 は「未登録」に使う
		int invokeDepth = 0;        // Invoke の中から Invoke されることもあるので回数で持つ

		void Unsubscribe(uint64_t id) override
		{
			// まだ合流していないものは、すぐ消してよい
			for (auto it = pending.begin(); it != pending.end(); ++it)
			{
				if (it->id == id) { pending.erase(it); return; }
			}
			for (auto it = entries.begin(); it != entries.end(); ++it)
			{
				if (it->id != id) { continue; }
				if (invokeDepth > 0)
				{
					// 呼んでいる最中の関数を消すと危ないので、印だけ付ける
					it->alive = false;
				}
				else
				{
					entries.erase(it);
				}
				return;
			}
		}

		/** @brief 外された登録を片付け、Invoke 中に足された登録を合流させる */
		void Flush()
		{
			std::erase_if(entries, [](const Entry& entry) { return !entry.alive; });
			for (Entry& entry : pending) { entries.push_back(std::move(entry)); }
			pending.clear();
		}
	};

	/** @brief Invoke の出入りで invokeDepth を数え、一番外側を抜けるときに Flush する */
	struct InvokeScope
	{
		explicit InvokeScope(State& s) : state(s) { ++state.invokeDepth; }
		~InvokeScope()
		{
			if (--state.invokeDepth == 0) { state.Flush(); }
		}
		InvokeScope(const InvokeScope&) = delete;
		InvokeScope& operator=(const InvokeScope&) = delete;

		State& state;
	};

	std::shared_ptr<State> state_;
};
} // namespace KCE
