#include "BlueprintCraftLimitService.h"

#include <algorithm>
#include <optional>
#include <sstream>
#include <utility>
#include <vector>

#include "BlueprintUtils.h"

namespace
{
std::string QualityNameFromItem(UPrimalItem* item, const std::string& blueprint)
{
	if (ExoItems::BlueprintUtils::IsTekBlueprint(blueprint))
	{
		return "tek";
	}

	if (item == nullptr)
	{
		return "any";
	}

	switch (item->ItemQualityIndexField())
	{
	case 0:
		return "primitive";
	case 1:
		return "ramshackle";
	case 2:
		return "apprentice";
	case 3:
		return "journeyman";
	case 4:
		return "mastercraft";
	default:
		return "ascendant";
	}
}

std::optional<int> PickCraftLimitForQuality(const ExoItems::QualityCraftLimits& limits, const std::string& quality_name)
{
	if (quality_name == "tek" && limits.tek.has_value())
	{
		return limits.tek;
	}

	if (quality_name == "primitive" && limits.primitive.has_value())
	{
		return limits.primitive;
	}

	if (quality_name == "ramshackle" && limits.ramshackle.has_value())
	{
		return limits.ramshackle;
	}

	if (quality_name == "apprentice" && limits.apprentice.has_value())
	{
		return limits.apprentice;
	}

	if (quality_name == "journeyman" && limits.journeyman.has_value())
	{
		return limits.journeyman;
	}

	if (quality_name == "mastercraft" && limits.mastercraft.has_value())
	{
		return limits.mastercraft;
	}

	if (quality_name == "ascendant" && limits.ascendant.has_value())
	{
		return limits.ascendant;
	}

	return limits.any;
}
} // namespace

namespace ExoItems
{
void BlueprintCraftLimitService::Shutdown()
{
	std::lock_guard<std::mutex> lock(mutex_);
	runtime_state_.clear();
	touch_counter_ = 0;
}

bool BlueprintCraftLimitService::CanCraft(
	const std::shared_ptr<const ItemsConfig>& config,
	const ItemRule* rule,
	UPrimalItem* item)
{
	const std::optional<int> craft_limit = ObserveBlueprint(config, rule, item, InitializePolicy::WhenRemainingIsZero);
	if (!craft_limit.has_value() || item == nullptr)
	{
		return true;
	}

	return item->BlueprintAllowMaxCraftingsField() > 0;
}

void BlueprintCraftLimitService::OnItemAdded(
	const std::shared_ptr<const ItemsConfig>& config,
	const ItemRule* rule,
	UPrimalItem* item)
{
	static_cast<void>(ObserveBlueprint(config, rule, item, InitializePolicy::WhenRemainingIsZero));
}

void BlueprintCraftLimitService::OnCraftFinished(
	const std::shared_ptr<const ItemsConfig>& config,
	const ItemRule* rule,
	UPrimalItem* item,
	const int previous_remaining)
{
	if (item == nullptr)
	{
		return;
	}

	const std::optional<int> craft_limit = ObserveBlueprint(config, rule, item, InitializePolicy::Never);
	if (!craft_limit.has_value())
	{
		return;
	}

	int current_remaining = item->BlueprintAllowMaxCraftingsField();
	if (previous_remaining > 0 && current_remaining >= previous_remaining)
	{
		current_remaining = previous_remaining - 1;
		item->BlueprintAllowMaxCraftingsField() = current_remaining;
	}

	if (current_remaining <= 0)
	{
		MarkExhausted(item);
		item->RemoveItemFromInventory(true, false);
	}
	else
	{
		item->UpdatedItem(false);
	}
}

void BlueprintCraftLimitService::AppendCraftInfo(
	const std::shared_ptr<const ItemsConfig>& config,
	const ItemRule* rule,
	UPrimalItem* item,
	FString* description) const
{
	if (item == nullptr || description == nullptr || !item->bIsBlueprint().Get())
	{
		return;
	}

	const std::optional<int> crafts_left = ResolveDisplayCraftsLeft(config, rule, item);
	if (!crafts_left.has_value())
	{
		return;
	}

	std::ostringstream stream;
	stream << description->ToString() << "\nCrafts Left: " << *crafts_left;
	*description = FString(stream.str());
}

std::optional<int> BlueprintCraftLimitService::ResolveConfiguredBlueprintLimit(
	const std::shared_ptr<const ItemsConfig>& config,
	const ItemRule* rule,
	UPrimalItem* item) const
{
	if (config == nullptr || item == nullptr || !item->bIsBlueprint().Get())
	{
		return std::nullopt;
	}

	const auto blueprint = BlueprintUtils::GetItemBlueprint(item);
	if (!blueprint.has_value())
	{
		return std::nullopt;
	}

	const std::string quality_name = QualityNameFromItem(item, *blueprint);

	if (rule != nullptr)
	{
		if (const auto exact = PickCraftLimitForQuality(rule->blueprint_craft_limits, quality_name); exact.has_value())
		{
			return exact;
		}
	}

	return PickCraftLimitForQuality(config->general.blueprint_craft_limits, quality_name);
}

std::optional<int> BlueprintCraftLimitService::ObserveBlueprint(
	const std::shared_ptr<const ItemsConfig>& config,
	const ItemRule* rule,
	UPrimalItem* item,
	const InitializePolicy initialize_policy)
{
	if (item == nullptr || !item->bIsBlueprint().Get())
	{
		return std::nullopt;
	}

	const std::optional<int> configured_limit = ResolveConfiguredBlueprintLimit(config, rule, item);
	if (!configured_limit.has_value())
	{
		return std::nullopt;
	}

	const std::string state_key = MakeItemStateKey(item);
	const std::optional<RuntimeState> state = state_key.empty() ? std::nullopt : TouchState(state_key);

	if (state.has_value() && state->exhausted_by_plugin)
	{
		return configured_limit;
	}

	if (item->BlueprintAllowMaxCraftingsField() > 0)
	{
		return configured_limit;
	}

	if (initialize_policy != InitializePolicy::WhenRemainingIsZero)
	{
		return configured_limit;
	}

	item->BlueprintAllowMaxCraftingsField() = *configured_limit;
	item->UpdatedItem(false);

	if (!state_key.empty())
	{
		UpdateStateFlags(state_key, true, false);
	}

	return configured_limit;
}

std::optional<int> BlueprintCraftLimitService::ResolveDisplayCraftsLeft(
	const std::shared_ptr<const ItemsConfig>& config,
	const ItemRule* rule,
	UPrimalItem* item) const
{
	if (item == nullptr || !item->bIsBlueprint().Get())
	{
		return std::nullopt;
	}

	const std::optional<int> configured_limit = ResolveConfiguredBlueprintLimit(config, rule, item);
	if (!configured_limit.has_value())
	{
		return std::nullopt;
	}

	if (item->BlueprintAllowMaxCraftingsField() > 0)
	{
		return item->BlueprintAllowMaxCraftingsField();
	}

	const std::string state_key = MakeItemStateKey(item);
	const std::optional<RuntimeState> state = state_key.empty() ? std::nullopt : FindState(state_key);
	if (state.has_value() && state->exhausted_by_plugin)
	{
		return 0;
	}

	return configured_limit;
}

std::string BlueprintCraftLimitService::MakeItemStateKey(UPrimalItem* item) const
{
	if (item == nullptr)
	{
		return {};
	}

	const FItemNetID& item_id = item->ItemIDField();
	std::ostringstream stream;
	stream << item_id.ItemID1 << ":" << item_id.ItemID2;
	return stream.str();
}

std::optional<BlueprintCraftLimitService::RuntimeState> BlueprintCraftLimitService::TouchState(const std::string& state_key)
{
	if (state_key.empty())
	{
		return std::nullopt;
	}

	std::lock_guard<std::mutex> lock(mutex_);
	RuntimeState& state = runtime_state_[state_key];
	state.last_touch = ++touch_counter_;
	PruneIfNeededLocked();
	return state;
}

std::optional<BlueprintCraftLimitService::RuntimeState> BlueprintCraftLimitService::FindState(const std::string& state_key) const
{
	if (state_key.empty())
	{
		return std::nullopt;
	}

	std::lock_guard<std::mutex> lock(mutex_);
	const auto iterator = runtime_state_.find(state_key);
	if (iterator == runtime_state_.end())
	{
		return std::nullopt;
	}

	return iterator->second;
}

void BlueprintCraftLimitService::UpdateStateFlags(
	const std::string& state_key,
	const bool initialized_by_plugin,
	const bool exhausted_by_plugin)
{
	if (state_key.empty())
	{
		return;
	}

	std::lock_guard<std::mutex> lock(mutex_);
	RuntimeState& state = runtime_state_[state_key];
	state.initialized_by_plugin = initialized_by_plugin;
	state.exhausted_by_plugin = exhausted_by_plugin;
	state.last_touch = ++touch_counter_;
	PruneIfNeededLocked();
}

void BlueprintCraftLimitService::MarkExhausted(UPrimalItem* item)
{
	const std::string state_key = MakeItemStateKey(item);
	if (state_key.empty())
	{
		return;
	}

	UpdateStateFlags(state_key, true, true);
}

void BlueprintCraftLimitService::PruneIfNeededLocked()
{
	if (runtime_state_.size() <= kMaxRuntimeEntries)
	{
		return;
	}

	std::vector<std::pair<std::string, uint64_t>> usage;
	usage.reserve(runtime_state_.size());

	for (const auto& [key, state] : runtime_state_)
	{
		usage.emplace_back(key, state.last_touch);
	}

	std::sort(usage.begin(), usage.end(), [](const auto& left, const auto& right)
	{
		return left.second < right.second;
	});

	const size_t remove_count = usage.size() > kPruneTargetEntries ? usage.size() - kPruneTargetEntries : 0;
	for (size_t index = 0; index < remove_count; ++index)
	{
		runtime_state_.erase(usage[index].first);
	}
}
} // namespace ExoItems
