#include "ItemRuleService.h"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <sstream>
#include <unordered_set>
#include <vector>

#include <Logger/Logger.h>

namespace
{
constexpr size_t kListPageSize = 10;

uint64_t GetUnixTimeSeconds()
{
	return static_cast<uint64_t>(std::time(nullptr));
}

std::string Trim(const std::string& value)
{
	const auto first = std::find_if_not(value.begin(), value.end(), [](unsigned char character)
	{
		return std::isspace(character) != 0;
	});

	if (first == value.end())
	{
		return {};
	}

	const auto last = std::find_if_not(value.rbegin(), value.rend(), [](unsigned char character)
	{
		return std::isspace(character) != 0;
	}).base();

	return std::string(first, last);
}

std::string DescribeCraftLimits(const ExoItems::QualityCraftLimits& limits)
{
	std::vector<std::string> entries;

	const auto append = [&](const char* name, const std::optional<int>& value)
	{
		if (value.has_value())
		{
			entries.emplace_back(std::string(name) + "=" + std::to_string(*value));
		}
	};

	append("any", limits.any);
	append("primitive", limits.primitive);
	append("ramshackle", limits.ramshackle);
	append("apprentice", limits.apprentice);
	append("journeyman", limits.journeyman);
	append("mastercraft", limits.mastercraft);
	append("ascendant", limits.ascendant);
	append("tek", limits.tek);

	std::ostringstream stream;
	for (size_t index = 0; index < entries.size(); ++index)
	{
		if (index > 0)
		{
			stream << ", ";
		}

		stream << entries[index];
	}

	return stream.str();
}
} // namespace

namespace ExoItems
{
ItemRuleService::ItemRuleService(std::filesystem::path config_path)
	: config_service_(std::move(config_path)),
	  active_config_(std::make_shared<ItemsConfig>())
{
}

void ItemRuleService::LoadInitialConfig()
{
	ReloadConfigInternal(true);
}

void ItemRuleService::Shutdown()
{
	craft_limit_service_.Shutdown();

	std::lock_guard<std::mutex> lock(cluster_upload_mutex_);
	upload_command_expirations_.clear();
	upload_prompt_cooldowns_.clear();
}

FString ItemRuleService::ReloadConfig()
{
	return ReloadConfigInternal(false);
}

FString ItemRuleService::ValidateConfig() const
{
	const ConfigLoadResult load_result = config_service_.Load();
	if (!load_result.success)
	{
		Log::GetLog()->error("ExoItems validation failed for {}", config_service_.GetPath().string());
		for (const auto& error : load_result.errors)
		{
			Log::GetLog()->error("Config validation error: {}", error);
		}

		std::ostringstream stream;
		stream << "ExoItems validation failed with " << load_result.errors.size() << " error(s).";
		for (const auto& error : load_result.errors)
		{
			stream << "\n- " << error;
		}

		return FString(stream.str());
	}

	std::ostringstream stream;
	stream << "ExoItems validated " << load_result.config->rules.size() << " rule(s) with "
		<< load_result.config->CountConfiguredBehaviors() << " configured behavior(s).";

	return FString(stream.str());
}

FString ItemRuleService::ListRules(const std::string& filter, int page) const
{
	const auto config = GetConfigSnapshot();
	std::vector<const ItemRule*> matches;
	matches.reserve(config ? config->rules.size() : 0);

	const std::string normalized_filter = BlueprintUtils::ToLowerAscii(Trim(filter));
	if (config != nullptr)
	{
		for (const auto& [blueprint, rule] : config->rules)
		{
			if (!normalized_filter.empty() && blueprint.find(normalized_filter) == std::string::npos)
			{
				continue;
			}

			matches.push_back(&rule);
		}
	}

	std::sort(matches.begin(), matches.end(), [](const ItemRule* left, const ItemRule* right)
	{
		return left->blueprint < right->blueprint;
	});

	if (matches.empty())
	{
		return FString("ExoItems list found no matching rules.");
	}

	const size_t total_pages = (matches.size() + kListPageSize - 1) / kListPageSize;
	size_t bounded_page = static_cast<size_t>(page > 1 ? page : 1);
	if (bounded_page > total_pages)
	{
		bounded_page = total_pages;
	}

	const size_t start_index = (bounded_page - 1) * kListPageSize;
	size_t end_index = start_index + kListPageSize;
	if (end_index > matches.size())
	{
		end_index = matches.size();
	}

	std::ostringstream stream;
	stream << "ExoItems list: showing " << (start_index + 1) << "-" << end_index << " of "
		<< matches.size() << " rule(s)";
	if (!normalized_filter.empty())
	{
		stream << " matching '" << normalized_filter << "'";
	}
	stream << ". Page " << bounded_page << "/" << total_pages;

	for (size_t index = start_index; index < end_index; ++index)
	{
		const ItemRule& rule = *matches[index];
		stream << "\n" << (index + 1) << ". " << rule.blueprint << " => ";

		std::vector<std::string> behaviors;
		if (rule.weight_multiplier.has_value())
		{
			std::ostringstream weight;
			weight << "weight_multiplier=" << *rule.weight_multiplier;
			behaviors.push_back(weight.str());
		}

		if (rule.blueprint_craft_limits.CountDefined() > 0)
		{
			behaviors.push_back("craft_limits(" + DescribeCraftLimits(rule.blueprint_craft_limits) + ")");
		}

		if (rule.block_item)
		{
			behaviors.emplace_back("block_item");
		}

		if (rule.block_blueprint)
		{
			behaviors.emplace_back("block_blueprint");
		}

		if (rule.block_engram)
		{
			behaviors.emplace_back("block_engram");
		}

		if (!rule.allow_block_bypass)
		{
			behaviors.emplace_back("allow_block_bypass=false");
		}

		if (!rule.allow_engram_bypass)
		{
			behaviors.emplace_back("allow_engram_bypass=false");
		}

		if (rule.tribute_upload == TributeTransferPolicy::Allow)
		{
			behaviors.emplace_back("tribute_upload=allow");
		}
		else if (rule.tribute_upload == TributeTransferPolicy::Deny)
		{
			behaviors.emplace_back("tribute_upload=deny");
		}

		if (!rule.allow_upload_bypass)
		{
			behaviors.emplace_back("allow_upload_bypass=false");
		}

		for (size_t behavior_index = 0; behavior_index < behaviors.size(); ++behavior_index)
		{
			if (behavior_index > 0)
			{
				stream << ", ";
			}

			stream << behaviors[behavior_index];
		}
	}

	return FString(stream.str());
}

FString ItemRuleService::ResolveBlueprint(const std::string& blueprint_input) const
{
	std::string normalization_error;
	const std::string normalized_blueprint = ConfigService::NormalizeBlueprintPath(blueprint_input, &normalization_error);
	if (!normalization_error.empty())
	{
		return FString("ExoItems resolve failed: blueprint " + normalization_error);
	}

	const auto config = GetConfigSnapshot();
	const ItemRule* rule = FindRuleForBlueprint(config, normalized_blueprint);

	std::ostringstream stream;
	stream << "Normalized blueprint: " << normalized_blueprint;
	stream << "\nMatch: " << (rule != nullptr ? "yes" : "no");
	if (rule != nullptr)
	{
		stream << "\nConfigured behaviors: " << rule->CountBehaviors();
	}

	return FString(stream.str());
}

FString ItemRuleService::ExplainBlueprint(
	const std::string& blueprint_input,
	const std::optional<uint64_t>& steam_id) const
{
	std::string normalization_error;
	const std::string normalized_blueprint = ConfigService::NormalizeBlueprintPath(blueprint_input, &normalization_error);
	if (!normalization_error.empty())
	{
		return FString("ExoItems explain failed: blueprint " + normalization_error);
	}

	const auto config = GetConfigSnapshot();
	const ItemRule* rule = FindRuleForBlueprint(config, normalized_blueprint);

	std::ostringstream stream;
	stream << "Normalized blueprint: " << normalized_blueprint;
	stream << "\nMatch: " << (rule != nullptr ? "yes" : "no");

	if (config != nullptr)
	{
		stream << "\nPermissions enabled: " << (config->permissions.enabled ? "yes" : "no");
	}

	if (rule != nullptr)
	{
		stream << "\nRule behaviors: " << rule->CountBehaviors();
		stream << "\nBlock bypass allowed: " << (rule->allow_block_bypass ? "yes" : "no");
		stream << "\nEngram bypass allowed: " << (rule->allow_engram_bypass ? "yes" : "no");
		stream << "\nUpload bypass allowed: " << (rule->allow_upload_bypass ? "yes" : "no");
	}

	if (config != nullptr && steam_id.has_value())
	{
		const std::vector<std::string> groups = PermissionService::GetGroupsForSteamId(config->permissions, *steam_id);
		stream << "\nSteamID: " << *steam_id;
		stream << "\nGroups: ";
		if (groups.empty())
		{
			stream << "(none)";
		}
		else
		{
			for (size_t index = 0; index < groups.size(); ++index)
			{
				if (index > 0)
				{
					stream << ", ";
				}
				stream << groups[index];
			}
		}

		if (rule != nullptr)
		{
			const bool block_bypass =
				rule->allow_block_bypass &&
				PermissionService::IsSteamIdInAnyGroup(
					config->permissions,
					*steam_id,
					config->permissions.block_bypass_groups);
			const bool engram_bypass =
				rule->allow_engram_bypass &&
				PermissionService::IsSteamIdInAnyGroup(
					config->permissions,
					*steam_id,
					config->permissions.engram_bypass_groups);
			const bool upload_bypass =
				rule->allow_upload_bypass &&
				PermissionService::IsSteamIdInAnyGroup(
					config->permissions,
					*steam_id,
					config->permissions.tribute_upload_bypass_groups);

			stream << "\nEffective block bypass: " << (block_bypass ? "yes" : "no");
			stream << "\nEffective engram bypass: " << (engram_bypass ? "yes" : "no");
			stream << "\nEffective upload bypass: " << (upload_bypass ? "yes" : "no");
		}
	}

	return FString(stream.str());
}

FString ItemRuleService::DescribeGroups(const uint64_t steam_id) const
{
	const auto config = GetConfigSnapshot();
	if (config == nullptr)
	{
		return FString("ExoItems groups unavailable: no active config.");
	}

	const std::vector<std::string> groups = PermissionService::GetGroupsForSteamId(config->permissions, steam_id);
	std::ostringstream stream;
	stream << "SteamID " << steam_id << " groups: ";

	if (groups.empty())
	{
		stream << "(none)";
	}
	else
	{
		for (size_t index = 0; index < groups.size(); ++index)
		{
			if (index > 0)
			{
				stream << ", ";
			}
			stream << groups[index];
		}
	}

	return FString(stream.str());
}

FString ItemRuleService::UploadItems(AShooterPlayerController* player_controller)
{
	const auto config = GetConfigSnapshot();
	if (!IsClusterUploadsEnabled(config))
	{
		return FString(config != nullptr ? config->messages.uploads_disabled : "Plugin uploads are disabled.");
	}

	if (player_controller == nullptr)
	{
		return FString("Upload failed: no player controller.");
	}

	if (!config->cluster_uploads.uploads_enabled)
	{
		return FString(config->messages.uploads_disabled);
	}

	if (!IsUploadCommandActive(config, player_controller))
	{
		std::unordered_map<std::string, std::string> replacements;
		replacements.emplace("command", config->cluster_uploads.upload_command);
		return FString(FormatMessage(config->messages.upload_command_expired, replacements));
	}

	const auto steam_id = PermissionService::GetSteamId(player_controller);
	if (!steam_id.has_value())
	{
		return FString("Upload failed: unable to resolve SteamID.");
	}

	std::vector<std::string> schema_errors;
	if (!cluster_upload_store_.EnsureSchema(&schema_errors))
	{
		std::ostringstream details;
		for (size_t index = 0; index < schema_errors.size(); ++index)
		{
			if (index > 0)
			{
				details << "; ";
			}

			details << schema_errors[index];
		}

		std::unordered_map<std::string, std::string> replacements;
		replacements.emplace("details", details.str());
		return FString(FormatMessage(config->messages.upload_failed, replacements));
	}

	cluster_upload_store_.PurgeExpired(GetUnixTimeSeconds(), nullptr);

	UPrimalInventoryComponent* inventory = player_controller->GetPlayerInventoryComponent();
	AShooterCharacter* character = player_controller->GetPlayerCharacter();
	if (inventory == nullptr || character == nullptr)
	{
		return FString("Upload failed: player inventory is unavailable.");
	}

	std::unordered_set<uint64_t> seen_item_ids;
	std::vector<UPrimalItem*> upload_candidates;
	for (UPrimalItem* item : inventory->InventoryItemsField())
	{
		if (item == nullptr)
		{
			continue;
		}

		const auto blueprint = BlueprintUtils::GetItemBlueprint(item);
		if (!blueprint.has_value())
		{
			continue;
		}

		const ItemRule* rule = FindRuleForBlueprint(config, *blueprint);
		if (rule == nullptr || rule->tribute_upload != TributeTransferPolicy::Deny)
		{
			continue;
		}

		if (CanBypassTributeUpload(config, rule, player_controller))
		{
			continue;
		}

		const FItemNetID item_id = item->ItemIDField();
		const uint64_t unique_id =
			(static_cast<uint64_t>(item_id.ItemID1) << 32) | static_cast<uint64_t>(item_id.ItemID2);
		if (!seen_item_ids.insert(unique_id).second)
		{
			continue;
		}

		upload_candidates.push_back(item);
		if (static_cast<int>(upload_candidates.size()) >= config->cluster_uploads.max_upload_items_per_command)
		{
			break;
		}
	}

	if (upload_candidates.empty())
	{
		return FString(config->messages.no_uploadable_items);
	}

	const uint64_t now_utc = GetUnixTimeSeconds();
	const uint64_t expires_at_utc =
		config->cluster_uploads.items_expire_after_minutes > 0
		? now_utc + static_cast<uint64_t>(config->cluster_uploads.items_expire_after_minutes) * 60ull
		: 0ull;

	std::string map_name;
	if (AShooterGameMode* game_mode = ArkApi::GetApiUtils().GetShooterGameMode(); game_mode != nullptr)
	{
		FString raw_map_name;
		game_mode->GetMapName(&raw_map_name);
		map_name = raw_map_name.ToString();
	}

	int uploaded_count = 0;
	for (UPrimalItem* item : upload_candidates)
	{
		ItemNetInfoHolder item_net_info = ItemNetInfoCodec::Allocate();
		if (!item_net_info)
		{
			continue;
		}

		item->GetItemNetInfo(item_net_info.Get(), false);

		std::string payload;
		std::string item_name;
		std::string blueprint;
		std::string serialize_error;
		if (!ItemNetInfoCodec::Serialize(item_net_info.Get(), &payload, &item_name, &blueprint, &serialize_error))
		{
			continue;
		}

		FItemNetID item_id = item->ItemIDField();
		if (!inventory->RemoveItem(&item_id, false, false, true, false))
		{
			continue;
		}

		StoredUploadRecord record;
		record.steam_id = *steam_id;
		record.source_server = config->cluster_uploads.server_id;
		record.source_map = map_name;
		record.blueprint = blueprint;
		record.item_name = item_name;
		record.payload = payload;
		record.uploaded_at_utc = now_utc;
		record.has_expiration = expires_at_utc > 0;
		record.expires_at_utc = expires_at_utc;

		std::vector<std::string> store_errors;
		if (!cluster_upload_store_.StoreUploadedItem(record, &store_errors))
		{
			inventory->AddItem(item_net_info.Get(), false, false, true, nullptr, false, false, false, character, false);
			continue;
		}

		++uploaded_count;
	}

	if (uploaded_count <= 0)
	{
		return FString("Upload failed: no items were persisted.");
	}

	std::unordered_map<std::string, std::string> replacements;
	replacements.emplace("count", std::to_string(uploaded_count));
	replacements.emplace("command", config->cluster_uploads.download_command);
	replacements.emplace("minutes", std::to_string(config->cluster_uploads.items_expire_after_minutes));

	const std::string message =
		config->cluster_uploads.items_expire_after_minutes > 0
		? FormatMessage(config->messages.items_uploaded_expire, replacements)
		: FormatMessage(config->messages.items_uploaded, replacements);

	return FString(message);
}

FString ItemRuleService::DownloadItems(AShooterPlayerController* player_controller)
{
	const auto config = GetConfigSnapshot();
	if (!IsClusterUploadsEnabled(config))
	{
		return FString(config != nullptr ? config->messages.downloads_disabled : "Plugin downloads are disabled.");
	}

	if (player_controller == nullptr)
	{
		return FString("Download failed: no player controller.");
	}

	if (!config->cluster_uploads.downloads_enabled)
	{
		return FString(config->messages.downloads_disabled);
	}

	const auto steam_id = PermissionService::GetSteamId(player_controller);
	if (!steam_id.has_value())
	{
		return FString("Download failed: unable to resolve SteamID.");
	}

	std::vector<std::string> schema_errors;
	if (!cluster_upload_store_.EnsureSchema(&schema_errors))
	{
		std::ostringstream details;
		for (size_t index = 0; index < schema_errors.size(); ++index)
		{
			if (index > 0)
			{
				details << "; ";
			}

			details << schema_errors[index];
		}

		std::unordered_map<std::string, std::string> replacements;
		replacements.emplace("details", details.str());
		return FString(FormatMessage(config->messages.download_failed, replacements));
	}

	const uint64_t now_utc = GetUnixTimeSeconds();
	cluster_upload_store_.PurgeExpired(now_utc, nullptr);

	std::vector<std::string> load_errors;
	std::vector<StoredUploadRecord> records = cluster_upload_store_.LoadPendingUploads(*steam_id, &load_errors);
	if (!load_errors.empty())
	{
		std::ostringstream details;
		for (size_t index = 0; index < load_errors.size(); ++index)
		{
			if (index > 0)
			{
				details << "; ";
			}

			details << load_errors[index];
		}

		std::unordered_map<std::string, std::string> replacements;
		replacements.emplace("details", details.str());
		return FString(FormatMessage(config->messages.download_failed, replacements));
	}

	if (records.empty())
	{
		return FString(config->messages.items_download_none);
	}

	UPrimalInventoryComponent* inventory = player_controller->GetPlayerInventoryComponent();
	AShooterCharacter* character = player_controller->GetPlayerCharacter();
	if (inventory == nullptr || character == nullptr)
	{
		return FString("Download failed: player inventory is unavailable.");
	}

	int downloaded_count = 0;
	int remaining_count = 0;
	for (const StoredUploadRecord& record : records)
	{
		if (!config->cluster_uploads.allow_same_server_download
			&& record.source_server == config->cluster_uploads.server_id)
		{
			++remaining_count;
			continue;
		}

		ItemNetInfoHolder item_net_info = ItemNetInfoCodec::Allocate();
		if (!item_net_info)
		{
			++remaining_count;
			continue;
		}

		std::string deserialize_error;
		if (!ItemNetInfoCodec::Deserialize(record.payload, item_net_info.Get(), &deserialize_error))
		{
			++remaining_count;
			continue;
		}

		UPrimalItem* added_item =
			inventory->AddItem(item_net_info.Get(), false, false, true, nullptr, false, false, false, character, false);
		if (added_item == nullptr)
		{
			++remaining_count;
			continue;
		}

		cluster_upload_store_.DeleteUpload(record.id, nullptr);
		++downloaded_count;
	}

	if (downloaded_count <= 0)
	{
		return FString(config->messages.items_download_none);
	}

	std::unordered_map<std::string, std::string> replacements;
	replacements.emplace("count", std::to_string(downloaded_count));
	replacements.emplace("remaining", std::to_string(remaining_count));

	if (remaining_count > 0)
	{
		return FString(FormatMessage(config->messages.items_download_partial, replacements));
	}

	return FString(FormatMessage(config->messages.items_downloaded, replacements));
}

FString ItemRuleService::DescribePendingUploads(const uint64_t steam_id) const
{
	const auto config = GetConfigSnapshot();
	if (!IsClusterUploadsEnabled(config))
	{
		return FString("Cluster uploads are disabled.");
	}

	std::vector<std::string> errors;
	const int count = cluster_upload_store_.CountPendingUploads(steam_id, &errors);
	if (!errors.empty())
	{
		std::ostringstream stream;
		stream << "Failed to query pending uploads.";
		for (const std::string& error : errors)
		{
			stream << "\n- " << error;
		}

		return FString(stream.str());
	}

	std::unordered_map<std::string, std::string> replacements;
	replacements.emplace("steamid", std::to_string(steam_id));
	replacements.emplace("count", std::to_string(count));
	return FString(FormatMessage(config->messages.pending_uploads, replacements));
}

float ItemRuleService::ApplyWeightScale(UPrimalItem* item, const float base_multiplier) const
{
	const auto blueprint = BlueprintUtils::GetItemBlueprint(item);
	if (!blueprint.has_value())
	{
		return base_multiplier;
	}

	const auto config = GetConfigSnapshot();
	const ItemRule* rule = FindRuleForBlueprint(config, *blueprint);

	float multiplier = config != nullptr ? config->general.default_weight_multiplier : 1.0f;
	if (rule != nullptr && rule->weight_multiplier.has_value())
	{
		multiplier = *rule->weight_multiplier;
	}

	return base_multiplier * multiplier;
}

void ItemRuleService::OnItemAdded(UPrimalItem* item)
{
	const auto config = GetConfigSnapshot();
	const auto blueprint = BlueprintUtils::GetItemBlueprint(item);
	const ItemRule* rule = blueprint.has_value() ? FindRuleForBlueprint(config, *blueprint) : nullptr;
	craft_limit_service_.OnItemAdded(config, rule, item);
}

bool ItemRuleService::AllowInventoryAdd(
	UPrimalInventoryComponent* inventory,
	UPrimalItem* item,
	AShooterPlayerController* initiator) const
{
	if (inventory == nullptr || item == nullptr)
	{
		return true;
	}

	const auto blueprint = BlueprintUtils::GetItemBlueprint(item);
	if (!blueprint.has_value())
	{
		return true;
	}

	const auto config = GetConfigSnapshot();
	const ItemRule* rule = FindRuleForBlueprint(config, *blueprint);
	if (rule == nullptr)
	{
		return true;
	}

	const bool is_blueprint_item = item->bIsBlueprint().Get();
	if (rule->block_item || (is_blueprint_item && rule->block_blueprint))
	{
		AShooterPlayerController* target_pc = initiator != nullptr ? initiator : inventory->GetOwnerController();
		if (CanBypassBlockedItem(config, rule, target_pc))
		{
			return true;
		}

		if (config != nullptr && config->general.show_block_messages)
		{
			const std::string& template_text =
				is_blueprint_item && rule->block_blueprint ? config->messages.blocked_blueprint : config->messages.blocked_item;
			SendRuleMessage(target_pc, config, template_text, BlueprintUtils::GetItemDisplayName(item));
		}

		return false;
	}

	return true;
}

bool ItemRuleService::AllowRemoteAdd(
	UPrimalInventoryComponent* inventory,
	UPrimalItem* item,
	AShooterPlayerController* initiator) const
{
	if (!AllowInventoryAdd(inventory, item, initiator))
	{
		return false;
	}

	if (inventory == nullptr || item == nullptr)
	{
		return true;
	}

	if (!inventory->bIsTributeInventory().Get())
	{
		return true;
	}

	const auto blueprint = BlueprintUtils::GetItemBlueprint(item);
	if (!blueprint.has_value())
	{
		return true;
	}

	const auto config = GetConfigSnapshot();
	const ItemRule* rule = FindRuleForBlueprint(config, *blueprint);
	if (rule == nullptr || rule->tribute_upload != TributeTransferPolicy::Deny)
	{
		return true;
	}

	if (CanBypassTributeUpload(config, rule, initiator))
	{
		return true;
	}

	if (IsClusterUploadsEnabled(config))
	{
		MaybeActivateUploadWindow(config, initiator);
	}
	else if (config != nullptr && config->general.show_block_messages)
	{
		SendRuleMessage(initiator, config, config->messages.blocked_upload, BlueprintUtils::GetItemDisplayName(item));
	}

	return false;
}

bool ItemRuleService::AllowUseInInventory(UPrimalItem* item, AShooterPlayerController* initiator) const
{
	if (item == nullptr)
	{
		return true;
	}

	const auto blueprint = BlueprintUtils::GetItemBlueprint(item);
	if (!blueprint.has_value())
	{
		return true;
	}

	const auto config = GetConfigSnapshot();
	const ItemRule* rule = FindRuleForBlueprint(config, *blueprint);
	if (rule == nullptr)
	{
		return true;
	}

	const bool is_blueprint_item = item->bIsBlueprint().Get();
	if (rule->block_item || (is_blueprint_item && rule->block_blueprint))
	{
		if (CanBypassBlockedItem(config, rule, initiator))
		{
			return true;
		}

		if (config != nullptr && config->general.show_block_messages)
		{
			SendRuleMessage(initiator, config, config->messages.blocked_use, BlueprintUtils::GetItemDisplayName(item));
		}

		return false;
	}

	return true;
}

bool ItemRuleService::AllowArkTributeUpload(
	AShooterPlayerController* player_controller,
	UPrimalInventoryComponent* inventory,
	const FItemNetID item_id) const
{
	if (inventory == nullptr)
	{
		return true;
	}

	int item_index = INDEX_NONE;
	UPrimalItem* item = inventory->FindItem(const_cast<FItemNetID*>(&item_id), true, true, &item_index);
	if (item == nullptr)
	{
		return true;
	}

	const auto blueprint = BlueprintUtils::GetItemBlueprint(item);
	if (!blueprint.has_value())
	{
		return true;
	}

	const auto config = GetConfigSnapshot();
	const ItemRule* rule = FindRuleForBlueprint(config, *blueprint);
	if (rule == nullptr || rule->tribute_upload != TributeTransferPolicy::Deny)
	{
		return true;
	}

	if (CanBypassTributeUpload(config, rule, player_controller))
	{
		return true;
	}

	if (IsClusterUploadsEnabled(config))
	{
		MaybeActivateUploadWindow(config, player_controller);
	}
	else if (config != nullptr && config->general.show_block_messages)
	{
		SendRuleMessage(player_controller, config, config->messages.blocked_upload, BlueprintUtils::GetItemDisplayName(item));
	}

	return false;
}

bool ItemRuleService::AllowEngramUnlock(AShooterPlayerState* player_state, TSubclassOf<UPrimalItem> item_class) const
{
	const auto blueprint = BlueprintUtils::GetItemClassBlueprint(item_class);
	if (!blueprint.has_value())
	{
		return true;
	}

	const auto config = GetConfigSnapshot();
	const ItemRule* rule = FindRuleForBlueprint(config, *blueprint);
	if (rule == nullptr || !rule->block_engram)
	{
		return true;
	}

	AShooterPlayerController* player_controller =
		player_state != nullptr ? player_state->GetShooterController() : nullptr;
	if (CanBypassBlockedEngram(config, rule, player_controller))
	{
		return true;
	}

	if (config != nullptr && config->general.show_block_messages)
	{
		SendRuleMessage(
			player_controller,
			config,
			config->messages.blocked_engram,
			BlueprintUtils::GetBlueprintDisplayName(item_class));
	}

	return false;
}

bool ItemRuleService::AllowEngramInventoryAddition(AShooterPlayerState* player_state, TSubclassOf<UPrimalItem> item_class) const
{
	return AllowEngramUnlock(player_state, item_class);
}

bool ItemRuleService::CanCraft(UPrimalItem* item)
{
	const auto config = GetConfigSnapshot();
	const auto blueprint = BlueprintUtils::GetItemBlueprint(item);
	const ItemRule* rule = blueprint.has_value() ? FindRuleForBlueprint(config, *blueprint) : nullptr;
	return craft_limit_service_.CanCraft(config, rule, item);
}

void ItemRuleService::OnCraftFinished(UPrimalItem* item, const int previous_remaining)
{
	const auto config = GetConfigSnapshot();
	const auto blueprint = BlueprintUtils::GetItemBlueprint(item);
	const ItemRule* rule = blueprint.has_value() ? FindRuleForBlueprint(config, *blueprint) : nullptr;
	craft_limit_service_.OnCraftFinished(config, rule, item, previous_remaining);
}

void ItemRuleService::AppendCraftInfo(UPrimalItem* item, FString* description) const
{
	const auto config = GetConfigSnapshot();
	const auto blueprint = BlueprintUtils::GetItemBlueprint(item);
	const ItemRule* rule = blueprint.has_value() ? FindRuleForBlueprint(config, *blueprint) : nullptr;
	craft_limit_service_.AppendCraftInfo(config, rule, item, description);
}

std::shared_ptr<const ItemsConfig> ItemRuleService::GetConfigSnapshot() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return active_config_;
}

FString ItemRuleService::ReloadConfigInternal(const bool startup)
{
	const ConfigLoadResult load_result = config_service_.Load();
	if (!load_result.success)
	{
		Log::GetLog()->error("Failed to load ExoItems config from {}", config_service_.GetPath().string());
		for (const auto& error : load_result.errors)
		{
			Log::GetLog()->error("Config validation error: {}", error);
		}

		if (startup)
		{
			Log::GetLog()->warn("ExoItems started with an empty rule registry");
			return FString("ExoItems config failed to load. No rules are active.");
		}

		std::ostringstream stream;
		stream << "ExoItems reload failed with " << load_result.errors.size() << " error(s).";
		for (const auto& error : load_result.errors)
		{
			stream << "\n- " << error;
		}

		return FString(stream.str());
	}

	{
		std::lock_guard<std::mutex> lock(mutex_);
		active_config_ = load_result.config;
	}

	cluster_upload_store_.Configure(load_result.config->mysql);
	if (load_result.config->cluster_uploads.enabled && load_result.config->mysql.enabled)
	{
		std::vector<std::string> errors;
		if (!cluster_upload_store_.EnsureSchema(&errors))
		{
			Log::GetLog()->error(
				"Failed to initialize ExoItems cluster upload schema on {}",
				cluster_upload_store_.GetConnectionSummary());
			for (const std::string& error : errors)
			{
				Log::GetLog()->error("Cluster upload schema error: {}", error);
			}
		}
		else
		{
			cluster_upload_store_.PurgeExpired(GetUnixTimeSeconds(), nullptr);
		}
	}

	std::ostringstream stream;
	stream << "ExoItems "
		<< (startup ? "loaded" : "reloaded")
		<< " " << load_result.config->rules.size() << " rule(s) with "
		<< load_result.config->CountConfiguredBehaviors() << " configured behavior(s).";

	return FString(stream.str());
}

const ItemRule* ItemRuleService::FindRuleForBlueprint(
	const std::shared_ptr<const ItemsConfig>& config,
	const std::string& blueprint) const
{
	return config != nullptr ? config->FindRule(blueprint) : nullptr;
}

bool ItemRuleService::IsClusterUploadsEnabled(const std::shared_ptr<const ItemsConfig>& config) const
{
	return config != nullptr && config->cluster_uploads.enabled && config->mysql.enabled;
}

void ItemRuleService::SendPlayerMessage(AShooterPlayerController* player_controller, const std::string& message) const
{
	if (player_controller == nullptr || message.empty())
	{
		return;
	}

	FString text(message);
	player_controller->ClientServerChatDirectMessage(&text, FColorList::Yellow, false);
}

void ItemRuleService::SendRuleMessage(
	AShooterPlayerController* player_controller,
	const std::shared_ptr<const ItemsConfig>& config,
	const std::string& template_text,
	const std::string& item_name) const
{
	if (config == nullptr)
	{
		return;
	}

	SendPlayerMessage(player_controller, ReplaceItemToken(template_text, item_name));
}

std::string ItemRuleService::FormatMessage(
	const std::string& template_text,
	const std::unordered_map<std::string, std::string>& replacements) const
{
	std::string result = template_text;

	for (const auto& [key, value] : replacements)
	{
		const std::string token = "{" + key + "}";
		size_t position = 0;
		while ((position = result.find(token, position)) != std::string::npos)
		{
			result.replace(position, token.size(), value);
			position += value.size();
		}
	}

	return result;
}

void ItemRuleService::MaybeActivateUploadWindow(
	const std::shared_ptr<const ItemsConfig>& config,
	AShooterPlayerController* player_controller) const
{
	if (!IsClusterUploadsEnabled(config) || player_controller == nullptr)
	{
		return;
	}

	const auto steam_id = PermissionService::GetSteamId(player_controller);
	if (!steam_id.has_value())
	{
		return;
	}

	const uint64_t now_utc = GetUnixTimeSeconds();
	bool should_prompt = false;

	{
		std::lock_guard<std::mutex> lock(cluster_upload_mutex_);
		upload_command_expirations_[*steam_id] =
			now_utc + static_cast<uint64_t>(config->cluster_uploads.command_active_seconds);

		const auto iterator = upload_prompt_cooldowns_.find(*steam_id);
		if (iterator == upload_prompt_cooldowns_.end() || iterator->second <= now_utc)
		{
			upload_prompt_cooldowns_[*steam_id] =
				now_utc + static_cast<uint64_t>(config->cluster_uploads.prompt_cooldown_seconds);
			should_prompt = true;
		}
	}

	if (!should_prompt)
	{
		return;
	}

	std::unordered_map<std::string, std::string> replacements;
	replacements.emplace("command", config->cluster_uploads.upload_command);
	replacements.emplace("seconds", std::to_string(config->cluster_uploads.command_active_seconds));
	SendPlayerMessage(player_controller, FormatMessage(config->messages.use_upload_command, replacements));
}

bool ItemRuleService::IsUploadCommandActive(
	const std::shared_ptr<const ItemsConfig>& config,
	AShooterPlayerController* player_controller) const
{
	if (!IsClusterUploadsEnabled(config) || player_controller == nullptr)
	{
		return false;
	}

	if (player_controller->bIsViewingTributeInventoryField())
	{
		return true;
	}

	const auto steam_id = PermissionService::GetSteamId(player_controller);
	if (!steam_id.has_value())
	{
		return false;
	}

	const uint64_t now_utc = GetUnixTimeSeconds();
	std::lock_guard<std::mutex> lock(cluster_upload_mutex_);
	const auto iterator = upload_command_expirations_.find(*steam_id);
	return iterator != upload_command_expirations_.end() && iterator->second >= now_utc;
}

bool ItemRuleService::CanBypassBlockedItem(
	const std::shared_ptr<const ItemsConfig>& config,
	const ItemRule* rule,
	AShooterPlayerController* player_controller) const
{
	return config != nullptr
		&& rule != nullptr
		&& rule->allow_block_bypass
		&& PermissionService::IsPlayerInAnyGroup(
			config->permissions,
			player_controller,
			config->permissions.block_bypass_groups);
}

bool ItemRuleService::CanBypassBlockedEngram(
	const std::shared_ptr<const ItemsConfig>& config,
	const ItemRule* rule,
	AShooterPlayerController* player_controller) const
{
	return config != nullptr
		&& rule != nullptr
		&& rule->allow_engram_bypass
		&& PermissionService::IsPlayerInAnyGroup(
			config->permissions,
			player_controller,
			config->permissions.engram_bypass_groups);
}

bool ItemRuleService::CanBypassTributeUpload(
	const std::shared_ptr<const ItemsConfig>& config,
	const ItemRule* rule,
	AShooterPlayerController* player_controller) const
{
	return config != nullptr
		&& rule != nullptr
		&& rule->allow_upload_bypass
		&& PermissionService::IsPlayerInAnyGroup(
			config->permissions,
			player_controller,
			config->permissions.tribute_upload_bypass_groups);
}

std::string ItemRuleService::ReplaceItemToken(std::string text, const std::string& item_name)
{
	const std::string token = "{item}";
	size_t position = 0;
	while ((position = text.find(token, position)) != std::string::npos)
	{
		text.replace(position, token.size(), item_name);
		position += item_name.size();
	}

	return text;
}
} // namespace ExoItems
