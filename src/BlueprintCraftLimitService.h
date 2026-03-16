#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

#include <API/ARK/Ark.h>

#include "Config.h"

namespace ExoItems
{
class BlueprintCraftLimitService
{
public:
	BlueprintCraftLimitService() = default;

	void Shutdown();

	bool CanCraft(const std::shared_ptr<const ItemsConfig>& config, const ItemRule* rule, UPrimalItem* item);
	void OnItemAdded(const std::shared_ptr<const ItemsConfig>& config, const ItemRule* rule, UPrimalItem* item);
	void OnCraftFinished(
		const std::shared_ptr<const ItemsConfig>& config,
		const ItemRule* rule,
		UPrimalItem* item,
		int previous_remaining);
	void AppendCraftInfo(
		const std::shared_ptr<const ItemsConfig>& config,
		const ItemRule* rule,
		UPrimalItem* item,
		FString* description) const;

private:
	enum class InitializePolicy
	{
		Never,
		WhenRemainingIsZero
	};

	struct RuntimeState
	{
		bool initialized_by_plugin = false;
		bool exhausted_by_plugin = false;
		uint64_t last_touch = 0;
	};

	std::optional<int> ResolveConfiguredBlueprintLimit(
		const std::shared_ptr<const ItemsConfig>& config,
		const ItemRule* rule,
		UPrimalItem* item) const;
	std::optional<int> ObserveBlueprint(
		const std::shared_ptr<const ItemsConfig>& config,
		const ItemRule* rule,
		UPrimalItem* item,
		InitializePolicy initialize_policy);
	std::optional<int> ResolveDisplayCraftsLeft(
		const std::shared_ptr<const ItemsConfig>& config,
		const ItemRule* rule,
		UPrimalItem* item) const;
	std::string MakeItemStateKey(UPrimalItem* item) const;
	std::optional<RuntimeState> TouchState(const std::string& state_key);
	std::optional<RuntimeState> FindState(const std::string& state_key) const;
	void UpdateStateFlags(const std::string& state_key, bool initialized_by_plugin, bool exhausted_by_plugin);
	void MarkExhausted(UPrimalItem* item);
	void PruneIfNeededLocked();

private:
	static constexpr size_t kMaxRuntimeEntries = 10000;
	static constexpr size_t kPruneTargetEntries = 8000;

	mutable std::mutex mutex_;
	mutable uint64_t touch_counter_ = 0;
	std::unordered_map<std::string, RuntimeState> runtime_state_;
};
} // namespace ExoItems
