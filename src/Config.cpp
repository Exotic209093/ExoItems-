#include "Config.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <unordered_set>

#include <json.hpp>

namespace
{
using json = nlohmann::json;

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

std::string ToLowerAscii(std::string value)
{
	std::transform(value.begin(), value.end(), value.begin(), [](unsigned char character)
	{
		return static_cast<char>(std::tolower(character));
	});

	return value;
}

bool StartsWithInsensitive(const std::string& value, const std::string& prefix)
{
	if (value.size() < prefix.size())
	{
		return false;
	}

	return ToLowerAscii(value.substr(0, prefix.size())) == ToLowerAscii(prefix);
}

bool EndsWithInsensitive(const std::string& value, const std::string& suffix)
{
	if (value.size() < suffix.size())
	{
		return false;
	}

	return ToLowerAscii(value.substr(value.size() - suffix.size())) == ToLowerAscii(suffix);
}

void AddError(std::vector<std::string>& errors, const std::string& message)
{
	errors.push_back(message);
}

bool ValidateObjectKeys(
	const json& object,
	const std::unordered_set<std::string>& allowed_keys,
	std::vector<std::string>& errors,
	const std::string& context)
{
	bool valid = true;

	for (const auto& [key, unused_value] : object.items())
	{
		static_cast<void>(unused_value);

		if (allowed_keys.find(key) == allowed_keys.end())
		{
			AddError(errors, context + " contains unknown field '" + key + "'");
			valid = false;
		}
	}

	return valid;
}

bool ParseNonNegativeInt(const json& value, int& out_value, std::string& error)
{
	if (!value.is_number_integer())
	{
		error = "must be an integer";
		return false;
	}

	out_value = value.get<int>();
	if (out_value < 0)
	{
		error = "must be >= 0";
		return false;
	}

	return true;
}

bool ParseWeightMultiplier(const json& value, float& out_value, std::string& error)
{
	if (!value.is_number())
	{
		error = "must be a number";
		return false;
	}

	out_value = value.get<float>();
	if (out_value <= 0.0f || out_value > 100.0f)
	{
		error = "must be > 0.0 and <= 100.0";
		return false;
	}

	return true;
}

bool ParseFutureToggle(
	const json& object,
	ExoItems::FutureFeatureToggle& out_toggle,
	std::vector<std::string>& errors,
	const std::string& context)
{
	if (!object.is_object())
	{
		AddError(errors, context + " must be an object");
		return false;
	}

	ValidateObjectKeys(object, { "enabled" }, errors, context);

	if (object.contains("enabled"))
	{
		if (!object["enabled"].is_boolean())
		{
			AddError(errors, context + " field 'enabled' must be a boolean");
			return false;
		}

		out_toggle.enabled = object["enabled"].get<bool>();
	}

	return true;
}

bool ParseQualityCraftLimits(
	const json& object,
	ExoItems::QualityCraftLimits& out_limits,
	std::vector<std::string>& errors,
	const std::string& context)
{
	if (!object.is_object())
	{
		AddError(errors, context + " must be an object");
		return false;
	}

	ValidateObjectKeys(
		object,
		{ "any", "primitive", "ramshackle", "apprentice", "journeyman", "mastercraft", "ascendant", "tek" },
		errors,
		context);

	const auto parse_optional = [&](const char* key, std::optional<int>& target)
	{
		if (!object.contains(key))
		{
			return;
		}

		int parsed_value = 0;
		std::string error;
		if (!ParseNonNegativeInt(object[key], parsed_value, error))
		{
			AddError(errors, context + " field '" + key + "' " + error);
			return;
		}

		target = parsed_value;
	};

	parse_optional("any", out_limits.any);
	parse_optional("primitive", out_limits.primitive);
	parse_optional("ramshackle", out_limits.ramshackle);
	parse_optional("apprentice", out_limits.apprentice);
	parse_optional("journeyman", out_limits.journeyman);
	parse_optional("mastercraft", out_limits.mastercraft);
	parse_optional("ascendant", out_limits.ascendant);
	parse_optional("tek", out_limits.tek);

	return true;
}

bool ParseMessages(
	const json& object,
	ExoItems::MessageConfig& out_messages,
	std::vector<std::string>& errors,
	const std::string& context)
{
	if (!object.is_object())
	{
		AddError(errors, context + " must be an object");
		return false;
	}

	ValidateObjectKeys(
		object,
		{
			"sender_name",
			"blocked_item",
			"blocked_blueprint",
			"blocked_engram",
			"blocked_use",
			"blocked_upload",
			"use_upload_command",
			"upload_command_expired",
			"uploads_disabled",
			"downloads_disabled",
			"no_uploadable_items",
			"items_uploaded",
			"items_uploaded_expire",
			"upload_failed",
			"items_downloaded",
			"items_download_none",
			"items_download_partial",
			"download_failed",
			"pending_uploads"
		},
		errors,
		context);

	const auto parse_string = [&](const char* key, std::string& target)
	{
		if (!object.contains(key))
		{
			return;
		}

		if (!object[key].is_string())
		{
			AddError(errors, context + " field '" + key + "' must be a string");
			return;
		}

		target = object[key].get<std::string>();
	};

	parse_string("sender_name", out_messages.sender_name);
	parse_string("blocked_item", out_messages.blocked_item);
	parse_string("blocked_blueprint", out_messages.blocked_blueprint);
	parse_string("blocked_engram", out_messages.blocked_engram);
	parse_string("blocked_use", out_messages.blocked_use);
	parse_string("blocked_upload", out_messages.blocked_upload);
	parse_string("use_upload_command", out_messages.use_upload_command);
	parse_string("upload_command_expired", out_messages.upload_command_expired);
	parse_string("uploads_disabled", out_messages.uploads_disabled);
	parse_string("downloads_disabled", out_messages.downloads_disabled);
	parse_string("no_uploadable_items", out_messages.no_uploadable_items);
	parse_string("items_uploaded", out_messages.items_uploaded);
	parse_string("items_uploaded_expire", out_messages.items_uploaded_expire);
	parse_string("upload_failed", out_messages.upload_failed);
	parse_string("items_downloaded", out_messages.items_downloaded);
	parse_string("items_download_none", out_messages.items_download_none);
	parse_string("items_download_partial", out_messages.items_download_partial);
	parse_string("download_failed", out_messages.download_failed);
	parse_string("pending_uploads", out_messages.pending_uploads);
	return true;
}

bool ParseMysql(
	const json& object,
	ExoItems::MySqlConnectionSettings& out_mysql,
	std::vector<std::string>& errors,
	const std::string& context)
{
	if (!object.is_object())
	{
		AddError(errors, context + " must be an object");
		return false;
	}

	ValidateObjectKeys(
		object,
		{
			"enabled",
			"driver",
			"host",
			"port",
			"database",
			"username",
			"password",
			"table_prefix",
			"connection_timeout_seconds"
		},
		errors,
		context);

	const auto parse_non_empty_string = [&](const char* key, std::string& target)
	{
		if (!object.contains(key))
		{
			return;
		}

		if (!object[key].is_string() || Trim(object[key].get<std::string>()).empty())
		{
			AddError(errors, context + " field '" + key + "' must be a non-empty string");
			return;
		}

		target = Trim(object[key].get<std::string>());
	};

	if (object.contains("enabled"))
	{
		if (!object["enabled"].is_boolean())
		{
			AddError(errors, context + " field 'enabled' must be a boolean");
		}
		else
		{
			out_mysql.enabled = object["enabled"].get<bool>();
		}
	}

	parse_non_empty_string("driver", out_mysql.driver);
	parse_non_empty_string("host", out_mysql.host);
	parse_non_empty_string("database", out_mysql.database);
	parse_non_empty_string("username", out_mysql.username);

	if (object.contains("password"))
	{
		if (!object["password"].is_string())
		{
			AddError(errors, context + " field 'password' must be a string");
		}
		else
		{
			out_mysql.password = object["password"].get<std::string>();
		}
	}

	if (object.contains("port"))
	{
		if (!object["port"].is_number_integer())
		{
			AddError(errors, context + " field 'port' must be an integer");
		}
		else
		{
			const int port = object["port"].get<int>();
			if (port <= 0 || port > 65535)
			{
				AddError(errors, context + " field 'port' must be between 1 and 65535");
			}
			else
			{
				out_mysql.port = port;
			}
		}
	}

	if (object.contains("table_prefix"))
	{
		if (!object["table_prefix"].is_string())
		{
			AddError(errors, context + " field 'table_prefix' must be a string");
		}
		else
		{
			out_mysql.table_prefix = Trim(object["table_prefix"].get<std::string>());
			if (out_mysql.table_prefix.empty())
			{
				AddError(errors, context + " field 'table_prefix' must not be empty");
			}
			else if (!std::all_of(
						 out_mysql.table_prefix.begin(),
						 out_mysql.table_prefix.end(),
						 [](unsigned char character)
						 {
							 return std::isalnum(character) != 0 || character == '_';
						 }))
			{
				AddError(errors, context + " field 'table_prefix' may contain only letters, numbers, and underscores");
			}
		}
	}

	if (object.contains("connection_timeout_seconds"))
	{
		if (!object["connection_timeout_seconds"].is_number_integer())
		{
			AddError(errors, context + " field 'connection_timeout_seconds' must be an integer");
		}
		else
		{
			const int timeout = object["connection_timeout_seconds"].get<int>();
			if (timeout <= 0)
			{
				AddError(errors, context + " field 'connection_timeout_seconds' must be greater than 0");
			}
			else
			{
				out_mysql.connection_timeout_seconds = timeout;
			}
		}
	}

	return true;
}

bool ParseClusterUploads(
	const json& object,
	ExoItems::ClusterUploadConfig& out_cluster_uploads,
	std::vector<std::string>& errors,
	const std::string& context)
{
	if (!object.is_object())
	{
		AddError(errors, context + " must be an object");
		return false;
	}

	ValidateObjectKeys(
		object,
		{
			"enabled",
			"server_id",
			"upload_command",
			"download_command",
			"command_active_seconds",
			"items_expire_after_minutes",
			"prompt_cooldown_seconds",
			"max_upload_items_per_command",
			"allow_same_server_download",
			"uploads_enabled",
			"downloads_enabled"
		},
		errors,
		context);

	const auto parse_string = [&](const char* key, std::string& target, bool allow_empty)
	{
		if (!object.contains(key))
		{
			return;
		}

		if (!object[key].is_string())
		{
			AddError(errors, context + " field '" + key + "' must be a string");
			return;
		}

		target = Trim(object[key].get<std::string>());
		if (!allow_empty && target.empty())
		{
			AddError(errors, context + " field '" + key + "' must not be empty");
		}
	};

	const auto parse_positive_int = [&](const char* key, int& target, bool allow_zero)
	{
		if (!object.contains(key))
		{
			return;
		}

		if (!object[key].is_number_integer())
		{
			AddError(errors, context + " field '" + key + "' must be an integer");
			return;
		}

		const int value = object[key].get<int>();
		if (allow_zero ? value < 0 : value <= 0)
		{
			AddError(errors, context + " field '" + key + "' has an invalid value");
			return;
		}

		target = value;
	};

	const auto parse_bool = [&](const char* key, bool& target)
	{
		if (!object.contains(key))
		{
			return;
		}

		if (!object[key].is_boolean())
		{
			AddError(errors, context + " field '" + key + "' must be a boolean");
			return;
		}

		target = object[key].get<bool>();
	};

	parse_bool("enabled", out_cluster_uploads.enabled);
	parse_string("server_id", out_cluster_uploads.server_id, true);
	parse_string("upload_command", out_cluster_uploads.upload_command, false);
	parse_string("download_command", out_cluster_uploads.download_command, false);
	parse_positive_int("command_active_seconds", out_cluster_uploads.command_active_seconds, false);
	parse_positive_int("items_expire_after_minutes", out_cluster_uploads.items_expire_after_minutes, true);
	parse_positive_int("prompt_cooldown_seconds", out_cluster_uploads.prompt_cooldown_seconds, true);
	parse_positive_int("max_upload_items_per_command", out_cluster_uploads.max_upload_items_per_command, false);
	parse_bool("allow_same_server_download", out_cluster_uploads.allow_same_server_download);
	parse_bool("uploads_enabled", out_cluster_uploads.uploads_enabled);
	parse_bool("downloads_enabled", out_cluster_uploads.downloads_enabled);

	if (out_cluster_uploads.enabled && out_cluster_uploads.server_id.empty())
	{
		AddError(errors, context + " field 'server_id' must be set when cluster uploads are enabled");
	}

	return true;
}

bool ParseSteamId(const json& value, uint64_t& out_value, std::string& error)
{
	try
	{
		if (value.is_string())
		{
			const std::string raw = Trim(value.get<std::string>());
			if (raw.empty())
			{
				error = "must not be empty";
				return false;
			}

			out_value = std::stoull(raw);
			return true;
		}

		if (value.is_number_unsigned())
		{
			out_value = value.get<uint64_t>();
			return true;
		}

		if (value.is_number_integer())
		{
			const long long signed_value = value.get<long long>();
			if (signed_value < 0)
			{
				error = "must be >= 0";
				return false;
			}

			out_value = static_cast<uint64_t>(signed_value);
			return true;
		}
	}
	catch (const std::exception&)
	{
		error = "must be a valid SteamID64";
		return false;
	}

	error = "must be a SteamID64 string or integer";
	return false;
}

std::string NormalizeGroupName(const std::string& value)
{
	return ToLowerAscii(Trim(value));
}

bool ParseGroupNameList(
	const json& value,
	std::vector<std::string>& out_groups,
	std::vector<std::string>& errors,
	const std::string& context)
{
	if (!value.is_array())
	{
		AddError(errors, context + " must be an array of group names");
		return false;
	}

	std::unordered_set<std::string> seen_groups;
	for (size_t index = 0; index < value.size(); ++index)
	{
		if (!value[index].is_string())
		{
			AddError(errors, context + " entry #" + std::to_string(index) + " must be a string");
			continue;
		}

		const std::string normalized = NormalizeGroupName(value[index].get<std::string>());
		if (normalized.empty())
		{
			AddError(errors, context + " entry #" + std::to_string(index) + " must not be empty");
			continue;
		}

		if (!seen_groups.insert(normalized).second)
		{
			AddError(errors, context + " duplicates group '" + normalized + "'");
			continue;
		}

		out_groups.push_back(normalized);
	}

	return true;
}

bool ParsePermissions(
	const json& object,
	ExoItems::PermissionConfig& out_permissions,
	std::vector<std::string>& errors,
	const std::string& context)
{
	if (!object.is_object())
	{
		AddError(errors, context + " must be an object");
		return false;
	}

	ValidateObjectKeys(
		object,
		{ "enabled", "groups", "block_bypass_groups", "engram_bypass_groups", "tribute_upload_bypass_groups" },
		errors,
		context);

	if (object.contains("enabled"))
	{
		if (!object["enabled"].is_boolean())
		{
			AddError(errors, context + " field 'enabled' must be a boolean");
		}
		else
		{
			out_permissions.enabled = object["enabled"].get<bool>();
		}
	}

	if (object.contains("groups"))
	{
		if (!object["groups"].is_object())
		{
			AddError(errors, context + " field 'groups' must be an object");
		}
		else
		{
			for (const auto& [raw_group_name, members] : object["groups"].items())
			{
				const std::string group_name = NormalizeGroupName(raw_group_name);
				if (group_name.empty())
				{
					AddError(errors, context + " field 'groups' contains an empty group name");
					continue;
				}

				if (!members.is_array())
				{
					AddError(errors, context + " group '" + group_name + "' must be an array");
					continue;
				}

				auto& target_group = out_permissions.groups[group_name];
				for (size_t index = 0; index < members.size(); ++index)
				{
					uint64_t steam_id = 0;
					std::string error;
					if (!ParseSteamId(members[index], steam_id, error))
					{
						AddError(
							errors,
							context + " group '" + group_name + "' entry #" + std::to_string(index) + " " + error);
						continue;
					}

					target_group.insert(steam_id);
				}
			}
		}
	}

	if (object.contains("block_bypass_groups"))
	{
		ParseGroupNameList(
			object["block_bypass_groups"],
			out_permissions.block_bypass_groups,
			errors,
			context + " field 'block_bypass_groups'");
	}

	if (object.contains("engram_bypass_groups"))
	{
		ParseGroupNameList(
			object["engram_bypass_groups"],
			out_permissions.engram_bypass_groups,
			errors,
			context + " field 'engram_bypass_groups'");
	}

	if (object.contains("tribute_upload_bypass_groups"))
	{
		ParseGroupNameList(
			object["tribute_upload_bypass_groups"],
			out_permissions.tribute_upload_bypass_groups,
			errors,
			context + " field 'tribute_upload_bypass_groups'");
	}

	const auto validate_group_refs = [&](const std::vector<std::string>& group_names, const char* field_name)
	{
		for (const std::string& group_name : group_names)
		{
			if (out_permissions.groups.find(group_name) == out_permissions.groups.end())
			{
				AddError(errors, context + " field '" + field_name + "' references unknown group '" + group_name + "'");
			}
		}
	};

	validate_group_refs(out_permissions.block_bypass_groups, "block_bypass_groups");
	validate_group_refs(out_permissions.engram_bypass_groups, "engram_bypass_groups");
	validate_group_refs(out_permissions.tribute_upload_bypass_groups, "tribute_upload_bypass_groups");

	return true;
}

bool ParseGeneral(
	const json& object,
	ExoItems::GeneralConfig& out_general,
	std::vector<std::string>& errors,
	const std::string& context)
{
	if (!object.is_object())
	{
		AddError(errors, context + " must be an object");
		return false;
	}

	ValidateObjectKeys(
		object,
		{ "default_weight_multiplier", "default_weight_scale", "show_block_messages", "blueprint_craft_limits" },
		errors,
		context);

	if (object.contains("default_weight_multiplier") && object.contains("default_weight_scale"))
	{
		AddError(errors, context + " cannot define both 'default_weight_multiplier' and deprecated alias 'default_weight_scale'");
	}
	else if (object.contains("default_weight_multiplier"))
	{
		std::string error;
		if (!ParseWeightMultiplier(object["default_weight_multiplier"], out_general.default_weight_multiplier, error))
		{
			AddError(errors, context + " field 'default_weight_multiplier' " + error);
		}
	}
	else if (object.contains("default_weight_scale"))
	{
		std::string error;
		if (!ParseWeightMultiplier(object["default_weight_scale"], out_general.default_weight_multiplier, error))
		{
			AddError(errors, context + " field 'default_weight_scale' " + error);
		}
	}

	if (object.contains("show_block_messages"))
	{
		if (!object["show_block_messages"].is_boolean())
		{
			AddError(errors, context + " field 'show_block_messages' must be a boolean");
		}
		else
		{
			out_general.show_block_messages = object["show_block_messages"].get<bool>();
		}
	}

	if (object.contains("blueprint_craft_limits"))
	{
		ParseQualityCraftLimits(
			object["blueprint_craft_limits"],
			out_general.blueprint_craft_limits,
			errors,
			context + " field 'blueprint_craft_limits'");
	}

	return true;
}

bool ParseTributeTransferPolicy(
	const json& value,
	ExoItems::TributeTransferPolicy& out_policy,
	std::string& error)
{
	if (!value.is_string())
	{
		error = "must be a string";
		return false;
	}

	const std::string normalized = ToLowerAscii(value.get<std::string>());
	if (normalized == "inherit" || normalized == "default")
	{
		out_policy = ExoItems::TributeTransferPolicy::Inherit;
		return true;
	}

	if (normalized == "allow")
	{
		out_policy = ExoItems::TributeTransferPolicy::Allow;
		return true;
	}

	if (normalized == "deny" || normalized == "disallow")
	{
		out_policy = ExoItems::TributeTransferPolicy::Deny;
		return true;
	}

	error = "must be one of: default, inherit, allow, deny, disallow";
	return false;
}
} // namespace

namespace ExoItems
{
size_t QualityCraftLimits::CountDefined() const
{
	size_t count = 0;

	for (const auto* value : { &any, &primitive, &ramshackle, &apprentice, &journeyman, &mastercraft, &ascendant, &tek })
	{
		if (value->has_value())
		{
			++count;
		}
	}

	return count;
}

bool ItemRule::HasBehavior() const
{
	return weight_multiplier.has_value()
		|| block_item
		|| block_blueprint
		|| block_engram
		|| tribute_upload != TributeTransferPolicy::Inherit
		|| blueprint_craft_limits.CountDefined() > 0;
}

size_t ItemRule::CountBehaviors() const
{
	size_t count = blueprint_craft_limits.CountDefined();

	if (weight_multiplier.has_value())
	{
		++count;
	}

	if (block_item)
	{
		++count;
	}

	if (block_blueprint)
	{
		++count;
	}

	if (block_engram)
	{
		++count;
	}

	if (tribute_upload != TributeTransferPolicy::Inherit)
	{
		++count;
	}

	if (!allow_block_bypass)
	{
		++count;
	}

	if (!allow_engram_bypass)
	{
		++count;
	}

	if (!allow_upload_bypass)
	{
		++count;
	}

	return count;
}

size_t ItemsConfig::CountConfiguredBehaviors() const
{
	size_t count = general.blueprint_craft_limits.CountDefined();
	if (general.default_weight_multiplier != 1.0f)
	{
		++count;
	}

	for (const auto& [unused_blueprint, rule] : rules)
	{
		static_cast<void>(unused_blueprint);
		count += rule.CountBehaviors();
	}

	return count;
}

const ItemRule* ItemsConfig::FindRule(const std::string& blueprint) const
{
	const auto iterator = rules.find(blueprint);
	return iterator != rules.end() ? &iterator->second : nullptr;
}

ConfigService::ConfigService(std::filesystem::path config_path)
	: config_path_(std::move(config_path))
{
}

ConfigLoadResult ConfigService::Load() const
{
	ConfigLoadResult result;

	std::ifstream file(config_path_);
	if (!file.is_open())
	{
		AddError(result.errors, "Config file not found: " + config_path_.string());
		return result;
	}

	json root;
	try
	{
		file >> root;
	}
	catch (const std::exception& exception)
	{
		AddError(result.errors, "Failed to parse JSON: " + std::string(exception.what()));
		return result;
	}

	if (!root.is_object())
	{
		AddError(result.errors, "Root config value must be a JSON object");
		return result;
	}

	ValidateObjectKeys(
		root,
		{ "version", "general", "messages", "permissions", "mysql", "death_recovery", "cluster_uploads", "rules" },
		result.errors,
		"Root config");

	if (!root.contains("version"))
	{
		AddError(result.errors, "Root config is missing required field 'version'");
	}
	else if (!root["version"].is_number_integer())
	{
		AddError(result.errors, "Field 'version' must be an integer");
	}
	else if (root["version"].get<int>() != 1)
	{
		AddError(result.errors, "Field 'version' must be set to 1 for this plugin version");
	}

	if (!root.contains("rules"))
	{
		AddError(result.errors, "Root config is missing required field 'rules'");
	}
	else if (!root["rules"].is_array())
	{
		AddError(result.errors, "Field 'rules' must be an array");
	}

	auto config = std::make_shared<ItemsConfig>();
	std::unordered_set<std::string> seen_blueprints;

	if (root.contains("general"))
	{
		ParseGeneral(root["general"], config->general, result.errors, "Field 'general'");
	}

	if (root.contains("messages"))
	{
		ParseMessages(root["messages"], config->messages, result.errors, "Field 'messages'");
	}

	if (root.contains("permissions"))
	{
		ParsePermissions(root["permissions"], config->permissions, result.errors, "Field 'permissions'");
	}

	if (root.contains("mysql"))
	{
		ParseMysql(root["mysql"], config->mysql, result.errors, "Field 'mysql'");
	}

	if (root.contains("death_recovery"))
	{
		ParseFutureToggle(root["death_recovery"], config->death_recovery, result.errors, "Field 'death_recovery'");
	}

	if (root.contains("cluster_uploads"))
	{
		ParseClusterUploads(root["cluster_uploads"], config->cluster_uploads, result.errors, "Field 'cluster_uploads'");
	}

	if (config->cluster_uploads.enabled && !config->mysql.enabled)
	{
		AddError(result.errors, "Field 'cluster_uploads.enabled' requires 'mysql.enabled' to also be true");
	}

	if (root.contains("rules") && root["rules"].is_array())
	{
		for (size_t index = 0; index < root["rules"].size(); ++index)
		{
			const auto& entry = root["rules"][index];
			const std::string context = "Rule entry #" + std::to_string(index);

			if (!entry.is_object())
			{
				AddError(result.errors, context + " must be a JSON object");
				continue;
			}

			ValidateObjectKeys(
				entry,
				{
					"blueprint",
					"weight_multiplier",
					"weight_scale",
					"blueprint_craft_limits",
					"block_item",
					"block_blueprint",
					"block_engram",
					"tribute_upload",
					"allow_block_bypass",
					"allow_engram_bypass",
					"allow_upload_bypass"
				},
				result.errors,
				context);

			if (!entry.contains("blueprint"))
			{
				AddError(result.errors, context + " is missing required field 'blueprint'");
				continue;
			}

			if (!entry["blueprint"].is_string())
			{
				AddError(result.errors, context + " field 'blueprint' must be a string");
				continue;
			}

			std::string normalization_error;
			std::string normalized_blueprint = NormalizeBlueprintPath(
				entry["blueprint"].get<std::string>(), &normalization_error);

			if (!normalization_error.empty())
			{
				AddError(result.errors, context + " field 'blueprint' " + normalization_error);
				continue;
			}

			if (!seen_blueprints.insert(normalized_blueprint).second)
			{
				AddError(result.errors, context + " duplicates blueprint path '" + normalized_blueprint + "'");
				continue;
			}

			ItemRule rule;
			rule.blueprint = normalized_blueprint;

			if (entry.contains("weight_multiplier") && entry.contains("weight_scale"))
			{
				AddError(result.errors, context + " cannot define both 'weight_multiplier' and deprecated alias 'weight_scale'");
			}
			else if (entry.contains("weight_multiplier"))
			{
				float parsed_scale = 1.0f;
				std::string error;
				if (!ParseWeightMultiplier(entry["weight_multiplier"], parsed_scale, error))
				{
					AddError(result.errors, context + " field 'weight_multiplier' " + error);
				}
				else
				{
					rule.weight_multiplier = parsed_scale;
				}
			}
			else if (entry.contains("weight_scale"))
			{
				float parsed_scale = 1.0f;
				std::string error;
				if (!ParseWeightMultiplier(entry["weight_scale"], parsed_scale, error))
				{
					AddError(result.errors, context + " field 'weight_scale' " + error);
				}
				else
				{
					rule.weight_multiplier = parsed_scale;
				}
			}

			if (entry.contains("blueprint_craft_limits"))
			{
				ParseQualityCraftLimits(
					entry["blueprint_craft_limits"],
					rule.blueprint_craft_limits,
					result.errors,
					context + " field 'blueprint_craft_limits'");
			}

			const auto parse_bool = [&](const char* key, bool& target)
			{
				if (!entry.contains(key))
				{
					return;
				}

				if (!entry[key].is_boolean())
				{
					AddError(result.errors, context + " field '" + key + "' must be a boolean");
					return;
				}

				target = entry[key].get<bool>();
			};

			parse_bool("block_item", rule.block_item);
			parse_bool("block_blueprint", rule.block_blueprint);
			parse_bool("block_engram", rule.block_engram);
			parse_bool("allow_block_bypass", rule.allow_block_bypass);
			parse_bool("allow_engram_bypass", rule.allow_engram_bypass);
			parse_bool("allow_upload_bypass", rule.allow_upload_bypass);

			if (entry.contains("tribute_upload"))
			{
				std::string error;
				if (!ParseTributeTransferPolicy(entry["tribute_upload"], rule.tribute_upload, error))
				{
					AddError(result.errors, context + " field 'tribute_upload' " + error);
				}
			}

			if (!rule.HasBehavior())
			{
				AddError(result.errors, context + " must define at least one behavior");
				continue;
			}

			config->rules.emplace(rule.blueprint, std::move(rule));
		}
	}

	if (!result.errors.empty())
	{
		return result;
	}

	result.success = true;
	result.config = config;
	return result;
}

const std::filesystem::path& ConfigService::GetPath() const
{
	return config_path_;
}

std::string ConfigService::NormalizeBlueprintPath(const std::string& value, std::string* error_message)
{
	auto fail = [error_message](const std::string& message) -> std::string
	{
		if (error_message != nullptr)
		{
			*error_message = message;
		}

		return {};
	};

	std::string normalized = Trim(value);
	if (normalized.empty())
	{
		return fail("cannot be empty");
	}

	std::replace(normalized.begin(), normalized.end(), '\\', '/');

	for (const std::string prefix : { "BlueprintGeneratedClass'", "Blueprint'", "Class'" })
	{
		if (StartsWithInsensitive(normalized, prefix))
		{
			normalized = normalized.substr(prefix.size());
			break;
		}
	}

	if (!normalized.empty() && normalized.front() == '\'')
	{
		normalized.erase(normalized.begin());
	}

	if (!normalized.empty() && normalized.back() == '\'')
	{
		normalized.pop_back();
	}

	const auto dot_position = normalized.rfind('.');
	if (dot_position == std::string::npos || dot_position == 0 || dot_position == normalized.size() - 1)
	{
		return fail("must use a full asset or class path like /Game/Path/Object.Object_C");
	}

	std::string package_name = normalized.substr(0, dot_position);
	std::string object_name = normalized.substr(dot_position + 1);

	if (package_name.empty() || object_name.empty())
	{
		return fail("must use a full asset or class path like /Game/Path/Object.Object_C");
	}

	if (!EndsWithInsensitive(object_name, "_c"))
	{
		object_name += "_C";
	}

	normalized = package_name + "." + object_name;
	normalized = ToLowerAscii(normalized);

	if (error_message != nullptr)
	{
		error_message->clear();
	}

	return normalized;
}
} // namespace ExoItems
