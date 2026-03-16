#include "PermissionService.h"

#include <algorithm>

namespace ExoItems
{
std::optional<uint64_t> PermissionService::GetSteamId(AShooterPlayerController* player_controller)
{
	if (player_controller == nullptr)
	{
		return std::nullopt;
	}

	const uint64_t steam_id = static_cast<uint64_t>(player_controller->GetUniqueNetIdAsUINT64());
	return steam_id > 0 ? std::optional<uint64_t>(steam_id) : std::nullopt;
}

std::optional<uint64_t> PermissionService::ParseSteamId(const std::string& steam_id_text)
{
	try
	{
		const uint64_t steam_id = std::stoull(steam_id_text);
		return steam_id > 0 ? std::optional<uint64_t>(steam_id) : std::nullopt;
	}
	catch (const std::exception&)
	{
		return std::nullopt;
	}
}

std::vector<std::string> PermissionService::GetGroupsForSteamId(
	const PermissionConfig& permissions,
	const uint64_t steam_id)
{
	std::vector<std::string> groups;

	if (!permissions.enabled || steam_id == 0)
	{
		return groups;
	}

	for (const auto& [group_name, members] : permissions.groups)
	{
		if (members.find(steam_id) != members.end())
		{
			groups.push_back(group_name);
		}
	}

	std::sort(groups.begin(), groups.end());
	return groups;
}

bool PermissionService::IsSteamIdInAnyGroup(
	const PermissionConfig& permissions,
	const uint64_t steam_id,
	const std::vector<std::string>& group_names)
{
	if (!permissions.enabled || steam_id == 0 || group_names.empty())
	{
		return false;
	}

	for (const std::string& group_name : group_names)
	{
		const auto iterator = permissions.groups.find(group_name);
		if (iterator != permissions.groups.end() && iterator->second.find(steam_id) != iterator->second.end())
		{
			return true;
		}
	}

	return false;
}

bool PermissionService::IsPlayerInAnyGroup(
	const PermissionConfig& permissions,
	AShooterPlayerController* player_controller,
	const std::vector<std::string>& group_names)
{
	const std::optional<uint64_t> steam_id = GetSteamId(player_controller);
	return steam_id.has_value() && IsSteamIdInAnyGroup(permissions, *steam_id, group_names);
}
} // namespace ExoItems
