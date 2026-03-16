#pragma once

#include <optional>
#include <string>

#include <API/ARK/Ark.h>

namespace ExoItems
{
class BlueprintUtils
{
public:
	static std::string ToLowerAscii(std::string value);
	static bool IsTekBlueprint(const std::string& blueprint);

	static std::optional<std::string> GetItemBlueprint(UPrimalItem* item);
	static std::optional<std::string> GetItemClassBlueprint(TSubclassOf<UPrimalItem> item_class);

	static std::string GetItemDisplayName(UPrimalItem* item);
	static std::string GetBlueprintDisplayName(TSubclassOf<UPrimalItem> item_class);
};
} // namespace ExoItems
