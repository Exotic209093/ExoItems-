#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <API/ARK/Ark.h>

#include "Config.h"

namespace ExoItems
{
class PermissionService
{
public:
	static std::optional<uint64_t> GetSteamId(AShooterPlayerController* player_controller);
	static std::optional<uint64_t> ParseSteamId(const std::string& steam_id_text);

	static std::vector<std::string> GetGroupsForSteamId(const PermissionConfig& permissions, uint64_t steam_id);
	static bool IsSteamIdInAnyGroup(
		const PermissionConfig& permissions,
		uint64_t steam_id,
		const std::vector<std::string>& group_names);
	static bool IsPlayerInAnyGroup(
		const PermissionConfig& permissions,
		AShooterPlayerController* player_controller,
		const std::vector<std::string>& group_names);
};
} // namespace ExoItems
