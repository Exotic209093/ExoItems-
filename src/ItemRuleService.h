#pragma once

#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

#include <API/ARK/Ark.h>

#include "BlueprintCraftLimitService.h"
#include "BlueprintUtils.h"
#include "ClusterUploadStore.h"
#include "Config.h"
#include "ItemNetInfoCodec.h"
#include "PermissionService.h"

namespace ExoItems
{
class ItemRuleService
{
public:
	explicit ItemRuleService(std::filesystem::path config_path);

	void LoadInitialConfig();
	void Shutdown();

	FString ReloadConfig();
	FString ValidateConfig() const;
	FString ListRules(const std::string& filter, int page) const;
	FString ResolveBlueprint(const std::string& blueprint_input) const;
	FString ExplainBlueprint(const std::string& blueprint_input, const std::optional<uint64_t>& steam_id = std::nullopt) const;
	FString DescribeGroups(uint64_t steam_id) const;
	FString UploadItems(AShooterPlayerController* player_controller);
	FString DownloadItems(AShooterPlayerController* player_controller);
	FString DescribePendingUploads(uint64_t steam_id) const;

	float ApplyWeightScale(UPrimalItem* item, float base_multiplier) const;
	void OnItemAdded(UPrimalItem* item);
	bool AllowInventoryAdd(UPrimalInventoryComponent* inventory, UPrimalItem* item, AShooterPlayerController* initiator) const;
	bool AllowRemoteAdd(UPrimalInventoryComponent* inventory, UPrimalItem* item, AShooterPlayerController* initiator) const;
	bool AllowUseInInventory(UPrimalItem* item, AShooterPlayerController* initiator) const;
	bool AllowArkTributeUpload(AShooterPlayerController* player_controller, UPrimalInventoryComponent* inventory, FItemNetID item_id) const;
	bool AllowEngramUnlock(AShooterPlayerState* player_state, TSubclassOf<UPrimalItem> item_class) const;
	bool AllowEngramInventoryAddition(AShooterPlayerState* player_state, TSubclassOf<UPrimalItem> item_class) const;
	bool CanCraft(UPrimalItem* item);
	void OnCraftFinished(UPrimalItem* item, int previous_remaining);
	void AppendCraftInfo(UPrimalItem* item, FString* description) const;

private:
	std::shared_ptr<const ItemsConfig> GetConfigSnapshot() const;
	FString ReloadConfigInternal(bool startup);

	const ItemRule* FindRuleForBlueprint(const std::shared_ptr<const ItemsConfig>& config, const std::string& blueprint) const;
	bool IsClusterUploadsEnabled(const std::shared_ptr<const ItemsConfig>& config) const;
	void SendPlayerMessage(AShooterPlayerController* player_controller, const std::string& message) const;
	void SendRuleMessage(
		AShooterPlayerController* player_controller,
		const std::shared_ptr<const ItemsConfig>& config,
		const std::string& template_text,
		const std::string& item_name) const;
	std::string FormatMessage(
		const std::string& template_text,
		const std::unordered_map<std::string, std::string>& replacements) const;
	void MaybeActivateUploadWindow(
		const std::shared_ptr<const ItemsConfig>& config,
		AShooterPlayerController* player_controller) const;
	bool IsUploadCommandActive(
		const std::shared_ptr<const ItemsConfig>& config,
		AShooterPlayerController* player_controller) const;
	bool CanBypassBlockedItem(
		const std::shared_ptr<const ItemsConfig>& config,
		const ItemRule* rule,
		AShooterPlayerController* player_controller) const;
	bool CanBypassBlockedEngram(
		const std::shared_ptr<const ItemsConfig>& config,
		const ItemRule* rule,
		AShooterPlayerController* player_controller) const;
	bool CanBypassTributeUpload(
		const std::shared_ptr<const ItemsConfig>& config,
		const ItemRule* rule,
		AShooterPlayerController* player_controller) const;

private:
	ConfigService config_service_;
	BlueprintCraftLimitService craft_limit_service_;
	ClusterUploadStore cluster_upload_store_;

	mutable std::mutex mutex_;
	std::shared_ptr<const ItemsConfig> active_config_;
	mutable std::mutex cluster_upload_mutex_;
	mutable std::unordered_map<uint64_t, uint64_t> upload_command_expirations_;
	mutable std::unordered_map<uint64_t, uint64_t> upload_prompt_cooldowns_;

public:
	static std::string ReplaceItemToken(std::string text, const std::string& item_name);
};
} // namespace ExoItems
