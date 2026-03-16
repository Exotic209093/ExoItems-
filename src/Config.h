#pragma once

#include <filesystem>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ExoItems
{
enum class TributeTransferPolicy
{
	Inherit,
	Allow,
	Deny
};

struct QualityCraftLimits
{
	std::optional<int> any;
	std::optional<int> primitive;
	std::optional<int> ramshackle;
	std::optional<int> apprentice;
	std::optional<int> journeyman;
	std::optional<int> mastercraft;
	std::optional<int> ascendant;
	std::optional<int> tek;

	size_t CountDefined() const;
};

struct GeneralConfig
{
	float default_weight_multiplier = 1.0f;
	bool show_block_messages = true;
	QualityCraftLimits blueprint_craft_limits;
};

struct MessageConfig
{
	std::string sender_name = "ExoItems";
	std::string blocked_item = "{item} is blocked on this server.";
	std::string blocked_blueprint = "{item} blueprint is blocked on this server.";
	std::string blocked_engram = "{item} engram is blocked on this server.";
	std::string blocked_use = "{item} cannot be used here.";
	std::string blocked_upload = "{item} cannot be uploaded to ARK Data.";
	std::string use_upload_command =
		"You are carrying item(s) that require {command} before transfer. The command is active for {seconds} seconds.";
	std::string upload_command_expired =
		"The {command} command can only be used while viewing a tribute terminal or shortly after a blocked transfer attempt.";
	std::string uploads_disabled = "Plugin uploads are disabled on this server.";
	std::string downloads_disabled = "Plugin downloads are disabled on this server.";
	std::string no_uploadable_items = "You have no plugin-uploadable items.";
	std::string items_uploaded = "Uploaded {count} item(s). Use {command} on another server to retrieve them.";
	std::string items_uploaded_expire =
		"Uploaded {count} item(s). Use {command} on another server to retrieve them. Items expire after {minutes} minute(s).";
	std::string upload_failed = "Failed to upload items: {details}";
	std::string items_downloaded = "Downloaded {count} item(s).";
	std::string items_download_none = "There were no uploaded items available to download.";
	std::string items_download_partial =
		"Downloaded {count} item(s). {remaining} item(s) remain queued because they could not be added right now.";
	std::string download_failed = "Failed to download items: {details}";
	std::string pending_uploads = "SteamID {steamid} has {count} queued upload item(s).";
};

struct PermissionConfig
{
	bool enabled = false;
	std::unordered_map<std::string, std::unordered_set<uint64_t>> groups;
	std::vector<std::string> block_bypass_groups;
	std::vector<std::string> engram_bypass_groups;
	std::vector<std::string> tribute_upload_bypass_groups;
};

struct FutureFeatureToggle
{
	bool enabled = false;
};

struct MySqlConnectionSettings
{
	bool enabled = false;
	std::string driver = "MySQL ODBC 8.0 Unicode Driver";
	std::string host = "127.0.0.1";
	int port = 3306;
	std::string database = "ark";
	std::string username = "root";
	std::string password;
	std::string table_prefix = "exoitems_";
	int connection_timeout_seconds = 5;
};

struct ClusterUploadConfig
{
	bool enabled = false;
	std::string server_id;
	std::string upload_command = "/upload";
	std::string download_command = "/download";
	int command_active_seconds = 60;
	int items_expire_after_minutes = 0;
	int prompt_cooldown_seconds = 5;
	int max_upload_items_per_command = 100;
	bool allow_same_server_download = false;
	bool uploads_enabled = true;
	bool downloads_enabled = true;
};

struct ItemRule
{
	std::string blueprint;
	std::optional<float> weight_multiplier;
	QualityCraftLimits blueprint_craft_limits;
	bool block_item = false;
	bool block_blueprint = false;
	bool block_engram = false;
	TributeTransferPolicy tribute_upload = TributeTransferPolicy::Inherit;
	bool allow_block_bypass = true;
	bool allow_engram_bypass = true;
	bool allow_upload_bypass = true;

	bool HasBehavior() const;
	size_t CountBehaviors() const;
};

struct ItemsConfig
{
	int version = 1;
	GeneralConfig general;
	MessageConfig messages;
	PermissionConfig permissions;
	MySqlConnectionSettings mysql;
	FutureFeatureToggle death_recovery;
	ClusterUploadConfig cluster_uploads;
	std::unordered_map<std::string, ItemRule> rules;

	size_t CountConfiguredBehaviors() const;
	const ItemRule* FindRule(const std::string& blueprint) const;
};

struct ConfigLoadResult
{
	bool success = false;
	std::shared_ptr<const ItemsConfig> config;
	std::vector<std::string> errors;
};

class ConfigService
{
public:
	explicit ConfigService(std::filesystem::path config_path);

	ConfigLoadResult Load() const;
	const std::filesystem::path& GetPath() const;

	static std::string NormalizeBlueprintPath(const std::string& value, std::string* error_message = nullptr);

private:
	std::filesystem::path config_path_;
};
} // namespace ExoItems
